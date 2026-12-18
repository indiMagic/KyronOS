/* Ethernet: the ETH MAC with the LAN8742 PHY over RMII, and lwIP for DHCP, ARP, ping and UDP.
 * Nothing runs until a Pod first asks for the network status; the driver is stopped when the Pod
 * ends. Everything it needs is in ETH_RAM (non-cacheable D2 SRAM), so the DMA needs no cache
 * maintenance and a stopped driver holds no RAM. The MAC address is made from the chip's unique
 * number. Only one task, started here, calls lwIP. */
#include <string.h>

#include "board.h"
#include "embrin/port.h"
#include "lan8742.h"
#include "lwip/dhcp.h"
#include "lwip/etharp.h"
#include "lwip/init.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/timeouts.h"
#include "memmap.h"
#include "netif/ethernet.h"
#include "netsock.h"
#include "os.h"
#include "port_stm32.h"

/* Added to lwIP by EmbrinOS (third_party/lwip/src/core/timeouts.c). */
void sys_timeouts_reset(void);

#define FRAME_MAX 1536U
#define RX_BUFFERS 8U
#define TASK_STACK 6144U
#define TASK_PRIORITY 2U
#define LINK_CHECK_MS 250U

typedef struct rx_buffer {
    struct rx_buffer *next;
    uint16_t length;
    uint8_t data[FRAME_MAX] __attribute__((aligned(32)));
} rx_buffer_t;

typedef struct {
    ETH_DMADescTypeDef rx_descriptors[ETH_RX_DESC_CNT] __attribute__((aligned(32)));
    ETH_DMADescTypeDef tx_descriptors[ETH_TX_DESC_CNT] __attribute__((aligned(32)));
    rx_buffer_t rx_pool[RX_BUFFERS];
    uint8_t tx_frame[FRAME_MAX] __attribute__((aligned(32)));
    uint8_t stack[TASK_STACK] __attribute__((aligned(8)));
    ETH_HandleTypeDef eth;
    ETH_TxPacketConfigTypeDef tx_config;
    lan8742_Object_t phy;
    struct netif netif;
    os_task_t task;
    netsock_memory_t net;
} eth_memory_t;

_Static_assert(sizeof(eth_memory_t) + ETH_HEAP_SIZE <= ETH_RAM_SIZE, "ethernet memory too small");

#define MEM ((eth_memory_t *)ETH_RAM_ADDR)

static rx_buffer_t *free_list;
static volatile bool running, stop_request, stopped;
static volatile port_net_t status;
static uint8_t mac_address[6];
static uint32_t seed;
static bool unmanaged; /* the PHY does not answer on MDIO: speed and link are not known */

uint32_t eth_random(void)
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

u32_t sys_now(void)
{
    return HAL_GetTick();
}

/* ---- ETH hardware: pins and clocks ---- */

void HAL_ETH_MspInit(ETH_HandleTypeDef *heth)
{
    GPIO_InitTypeDef g = {0};

    (void)heth;
    __HAL_RCC_ETH1MAC_CLK_ENABLE();
    __HAL_RCC_ETH1TX_CLK_ENABLE();
    __HAL_RCC_ETH1RX_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOG_CLK_ENABLE();
    g.Mode = GPIO_MODE_AF_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    g.Alternate = GPIO_AF11_ETH;
    g.Pin = GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_7; /* REF_CLK, MDIO, CRS_DV */
    HAL_GPIO_Init(GPIOA, &g);
    g.Pin = GPIO_PIN_1 | GPIO_PIN_4 | GPIO_PIN_5; /* MDC, RXD0, RXD1 */
    HAL_GPIO_Init(GPIOC, &g);
    g.Pin = GPIO_PIN_11 | GPIO_PIN_12 | GPIO_PIN_13; /* TX_EN, TXD1, TXD0 */
    HAL_GPIO_Init(GPIOG, &g);
}

/* ---- Receive buffers: the HAL asks for them and hands frames back as chains ---- */

void HAL_ETH_RxAllocateCallback(uint8_t **buff)
{
    rx_buffer_t *b = free_list;

    if (b == NULL) {
        *buff = NULL;
        return;
    }
    free_list = b->next;
    b->next = NULL;
    *buff = b->data;
}

void HAL_ETH_RxLinkCallback(void **start, void **end, uint8_t *buff, uint16_t length)
{
    rx_buffer_t *b = (rx_buffer_t *)(void *)(buff - offsetof(rx_buffer_t, data));

    b->length = length;
    b->next = NULL;
    if (*start == NULL) {
        *start = b;
    } else {
        ((rx_buffer_t *)*end)->next = b;
    }
    *end = b;
}

static void give_back(rx_buffer_t *b)
{
    while (b != NULL) {
        rx_buffer_t *next = b->next;
        b->next = free_list;
        free_list = b;
        b = next;
    }
}

/* Copies the frames that have arrived into pbufs and hands them to lwIP. */
static void receive(void)
{
    rx_buffer_t *chain;

    while (HAL_ETH_ReadData(&MEM->eth, (void **)&chain) == HAL_OK && chain != NULL) {
        uint32_t total = 0;
        for (rx_buffer_t *b = chain; b != NULL; b = b->next) {
            total += b->length;
        }
        struct pbuf *p = total <= 0xFFFFU ? pbuf_alloc(PBUF_RAW, (u16_t)total, PBUF_RAM) : NULL;
        if (p != NULL) {
            uint32_t at = 0;
            for (rx_buffer_t *b = chain; b != NULL; b = b->next) {
                memcpy((uint8_t *)p->payload + at, b->data, b->length);
                at += b->length;
            }
            if (MEM->netif.input(p, &MEM->netif) != ERR_OK) {
                pbuf_free(p);
            }
        }
        give_back(chain);
    }
}

/* ---- lwIP network interface ---- */

static err_t transmit(struct netif *netif, struct pbuf *p)
{
    ETH_BufferTypeDef buffer = {MEM->tx_frame, 0, NULL};

    (void)netif;
    if (p->tot_len > FRAME_MAX || !running) {
        return ERR_IF;
    }
    pbuf_copy_partial(p, MEM->tx_frame, p->tot_len, 0);
    buffer.len = p->tot_len;
    MEM->tx_config.Length = p->tot_len;
    MEM->tx_config.TxBuffer = &buffer;
    MEM->tx_config.pData = NULL;
    return HAL_ETH_Transmit(&MEM->eth, &MEM->tx_config, 20U) == HAL_OK ? ERR_OK : ERR_IF;
}

static err_t netif_start_up(struct netif *netif)
{
    netif->name[0] = 'e';
    netif->name[1] = 'n';
    netif->output = etharp_output;
    netif->linkoutput = transmit;
    netif->hwaddr_len = ETH_HWADDR_LEN;
    memcpy(netif->hwaddr, mac_address, ETH_HWADDR_LEN);
    netif->mtu = 1500;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
    return ERR_OK;
}

/* ---- The PHY over the MAC's management bus ---- */

static int32_t phy_init(void) { return 0; }
static int32_t phy_deinit(void) { return 0; }
static int32_t phy_read(uint32_t address, uint32_t reg, uint32_t *value)
{
    return HAL_ETH_ReadPHYRegister(&MEM->eth, address, reg, value) == HAL_OK ? 0 : -1;
}
static int32_t phy_write(uint32_t address, uint32_t reg, uint32_t value)
{
    return HAL_ETH_WritePHYRegister(&MEM->eth, address, reg, value) == HAL_OK ? 0 : -1;
}
static int32_t phy_tick(void) { return (int32_t)HAL_GetTick(); }

/* True for the four states that mean a working link; not down, errors or "still negotiating". */
static bool link_is_up(int32_t state)
{
    return state == LAN8742_STATUS_100MBITS_FULLDUPLEX || state == LAN8742_STATUS_100MBITS_HALFDUPLEX ||
           state == LAN8742_STATUS_10MBITS_FULLDUPLEX || state == LAN8742_STATUS_10MBITS_HALFDUPLEX;
}

/* Applies the speed and duplex the PHY negotiated and starts or stops the MAC. */
static void link_changed(int32_t state)
{
    ETH_MACConfigTypeDef mac;
    const bool up = link_is_up(state);
    uint32_t speed = 100U;
    bool full = true;

    if (up) {
        switch (state) {
        case LAN8742_STATUS_100MBITS_FULLDUPLEX: break;
        case LAN8742_STATUS_100MBITS_HALFDUPLEX: full = false; break;
        case LAN8742_STATUS_10MBITS_FULLDUPLEX: speed = 10U; break;
        default: speed = 10U; full = false; break;
        }
        HAL_ETH_GetMACConfig(&MEM->eth, &mac);
        mac.Speed = speed == 100U ? ETH_SPEED_100M : ETH_SPEED_10M;
        mac.DuplexMode = full ? ETH_FULLDUPLEX_MODE : ETH_HALFDUPLEX_MODE;
        HAL_ETH_SetMACConfig(&MEM->eth, &mac);
        HAL_ETH_Start(&MEM->eth);
        netif_set_link_up(&MEM->netif);
        board_log("Ethernet: link up, %lu Mbit/s %s duplex", (unsigned long)speed,
                  full ? "full" : "half");
    } else {
        netif_set_link_down(&MEM->netif);
        HAL_ETH_Stop(&MEM->eth);
        board_log("Ethernet: no cable");
    }
    status.speed_mbit = up ? speed : 0U;
    status.full = up && full;
    status.unmanaged = unmanaged;
}

static void publish(bool up)
{
    const ip4_addr_t *ip = netif_ip4_addr(&MEM->netif);
    const bool bound = up && !ip4_addr_isany_val(*ip);

    status.ip = bound ? ip4_addr_get_u32(ip) : 0U;
    status.mask = bound ? ip4_addr_get_u32(netif_ip4_netmask(&MEM->netif)) : 0U;
    status.gateway = bound ? ip4_addr_get_u32(netif_ip4_gw(&MEM->netif)) : 0U;
    status.state = !up ? PORT_NET_NO_LINK : bound ? PORT_NET_READY : PORT_NET_LINK;
}

static void network_task(void *arg)
{
    bool up = false, announced = false;
    uint32_t checked = 0;

    (void)arg;
    if (unmanaged) { /* the PHY negotiates by itself; assume what most switches give */
        up = true;
        link_changed(LAN8742_STATUS_100MBITS_FULLDUPLEX);
    }
    while (!stop_request) {
        const uint32_t now = os_time_ms();
        if (!unmanaged && now - checked >= LINK_CHECK_MS) {
            checked = now;
            const int32_t state = LAN8742_GetLinkState(&MEM->phy);
            if (state == LAN8742_STATUS_AUTONEGO_NOTDONE) {
                os_sleep_ms(2);
                continue; /* wait for the negotiation to finish */
            }
            const bool now_up = link_is_up(state);
            if (now_up != up) {
                up = now_up;
                announced = false;
                link_changed(state);
            }
        }
        if (up) {
            receive();
        }
        sys_check_timeouts();
        netsock_poll(&MEM->net);
        publish(up);
        if (status.state == PORT_NET_READY && !announced) {
            announced = true;
            netsock_address_ready(&MEM->net);
            const uint32_t ip = status.ip;
            board_log("Ethernet: address %u.%u.%u.%u", (unsigned)(ip & 255U),
                      (unsigned)((ip >> 8) & 255U), (unsigned)((ip >> 16) & 255U),
                      (unsigned)(ip >> 24));
        }
        os_sleep_ms(2);
    }
    stopped = true;
    for (;;) {
        os_sleep_ms(100);
    }
}

/* ---- Start and stop ---- */

static void make_mac(void)
{
    const uint32_t a = HAL_GetUIDw0(), b = HAL_GetUIDw1(), c = HAL_GetUIDw2();
    const uint32_t h = a ^ (b * 2654435761U) ^ (c * 40503U);

    mac_address[0] = 0x02; /* locally administered, one device */
    mac_address[1] = (uint8_t)(a >> 8);
    mac_address[2] = (uint8_t)(h >> 24);
    mac_address[3] = (uint8_t)(h >> 16);
    mac_address[4] = (uint8_t)(h >> 8);
    mac_address[5] = (uint8_t)h;
    seed = h | 1U;
}

bool port_net_start(void)
{
    if (running) {
        return true;
    }
    if (!port_net_enabled()) {
        return false;
    }
    make_mac();
    __HAL_RCC_D2SRAM1_CLK_ENABLE();
    __HAL_RCC_D2SRAM2_CLK_ENABLE();
    memset(MEM, 0, sizeof *MEM);
    free_list = NULL;
    for (uint32_t i = 0; i < RX_BUFFERS; i++) {
        MEM->rx_pool[i].next = free_list;
        free_list = &MEM->rx_pool[i];
    }
    stop_request = stopped = false;
    memset((void *)&status, 0, sizeof status);

    ETH_HandleTypeDef *eth = &MEM->eth;
    eth->Instance = ETH;
    eth->Init.MACAddr = mac_address;
    eth->Init.MediaInterface = HAL_ETH_RMII_MODE;
    eth->Init.TxDesc = MEM->tx_descriptors;
    eth->Init.RxDesc = MEM->rx_descriptors;
    eth->Init.RxBuffLen = FRAME_MAX;
    if (HAL_ETH_Init(eth) != HAL_OK) {
        board_log("Ethernet did not start");
        port_net_stop();
        return false;
    }
    memset(&MEM->tx_config, 0, sizeof MEM->tx_config);
    MEM->tx_config.Attributes = ETH_TX_PACKETS_FEATURES_CRCPAD;
    MEM->tx_config.ChecksumCtrl = ETH_CHECKSUM_DISABLE;
    MEM->tx_config.CRCPadCtrl = ETH_CRC_PAD_INSERT;

    lan8742_IOCtx_t io = {phy_init, phy_deinit, phy_write, phy_read, phy_tick};
    LAN8742_RegisterBusIO(&MEM->phy, &io);
    uint32_t id = 0xFFFFU;
    (void)HAL_ETH_ReadPHYRegister(eth, 0, 2, &id);
    /* The scan below finds the PHY at any address; an all-ones answer everywhere means no PHY. */
    bool found = false;
    for (uint32_t addr = 0; addr < 32U && !found; addr++) {
        id = 0xFFFFU;
        (void)HAL_ETH_ReadPHYRegister(eth, addr, 2, &id);
        found = id != 0xFFFFU && id != 0U;
    }
    unmanaged = !found;
    if (unmanaged) {
        board_log("Ethernet: the PHY does not answer on MDIO (PC1 may still go to the microphone, "
                  "close SB8 and open SB21, UM2411); running unmanaged at an assumed 100 Mbit/s full duplex");
    } else if (LAN8742_Init(&MEM->phy) != LAN8742_STATUS_OK) {
        board_log("Ethernet: the PHY does not start");
        port_net_stop();
        return false;
    }
    running = true;

    lwip_init();
    ip4_addr_t none;
    ip4_addr_set_zero(&none);
    netif_add(&MEM->netif, &none, &none, &none, NULL, netif_start_up, ethernet_input);
    netif_set_default(&MEM->netif);
    netif_set_up(&MEM->netif);
    dhcp_start(&MEM->netif);
    netsock_set(&MEM->net);
    os_task_create(&MEM->task, "net", network_task, MEM->stack, sizeof MEM->stack, TASK_PRIORITY);
    return true;
}

bool port_net_status(port_net_t *out)
{
    if (!running && !port_net_start()) {
        return false;
    }
    *out = *(const port_net_t *)&status;
    memcpy(out->mac, mac_address, sizeof out->mac);
    return true;
}

void port_net_stop(void)
{
    if (!running && !__HAL_RCC_ETH1MAC_IS_CLK_ENABLED()) {
        return;
    }
    netsock_set(NULL);
    if (running) {
        stop_request = true;
        for (uint32_t waited = 0; !stopped && waited < 200U; waited++) {
            os_sleep_ms(1);
        }
        os_task_delete(&MEM->task);
        dhcp_stop(&MEM->netif);
        netif_remove(&MEM->netif);
        sys_timeouts_reset(); /* its timers lived in the heap, which is wiped at the next start */
    }
    running = false;
    (void)HAL_ETH_Stop(&MEM->eth);
    (void)HAL_ETH_DeInit(&MEM->eth);
    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_7);
    HAL_GPIO_DeInit(GPIOC, GPIO_PIN_1 | GPIO_PIN_4 | GPIO_PIN_5);
    HAL_GPIO_DeInit(GPIOG, GPIO_PIN_11 | GPIO_PIN_12 | GPIO_PIN_13);
    __HAL_RCC_ETH1MAC_CLK_DISABLE();
    __HAL_RCC_ETH1TX_CLK_DISABLE();
    __HAL_RCC_ETH1RX_CLK_DISABLE();
    memset((void *)&status, 0, sizeof status);
}
