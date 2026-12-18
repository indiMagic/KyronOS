/* lwIP settings: IPv4 over Ethernet with DHCP, ARP, ICMP (ping) and UDP, called from one task
 * (NO_SYS). All memory comes from one heap that lives in ETH_RAM, so nothing is used while the
 * ethernet driver is off. */
#ifndef LWIPOPTS_H
#define LWIPOPTS_H

#include "memmap.h"

#define NO_SYS 1
#define SYS_LIGHTWEIGHT_PROT 0 /* one task only calls lwIP */
#define LWIP_SOCKET 0
#define LWIP_NETCONN 0
#define LWIP_IPV4 1
#define LWIP_IPV6 0
#define LWIP_ARP 1
#define LWIP_ETHERNET 1
#define LWIP_ICMP 1
#define LWIP_DHCP 1
#define LWIP_UDP 1
#define LWIP_TCP 1
#define LWIP_DNS 1
#define LWIP_IGMP 0
#define LWIP_AUTOIP 0
#define LWIP_ACD 0
#define LWIP_DHCP_DOES_ACD_CHECK 0
#define LWIP_STATS 0
#define LWIP_NETIF_LINK_CALLBACK 0
#define LWIP_NETIF_STATUS_CALLBACK 0
#define LWIP_CHECKSUM_ON_COPY 0

#define MEM_ALIGNMENT 4
#define MEM_LIBC_MALLOC 0
#define MEMP_MEM_MALLOC 1
#define MEM_SIZE ETH_HEAP_SIZE
#define LWIP_RAM_HEAP_POINTER ETH_HEAP_ADDR
#define PBUF_POOL_SIZE 4
#define MEMP_NUM_PBUF 8
#define MEMP_NUM_UDP_PCB 8 /* DNS uses several, the clock one */
#define MEMP_NUM_TCP_PCB 4
#define MEMP_NUM_TCP_PCB_LISTEN 1
#define MEMP_NUM_TCP_SEG 16
#define TCP_MSS 1460
#define TCP_WND (4 * TCP_MSS)
#define TCP_SND_BUF (3 * TCP_MSS)
#define DNS_TABLE_SIZE 2
#define DNS_MAX_NAME_LENGTH 64
#define DNS_MAX_SERVERS 2
#define MEMP_NUM_SYS_TIMEOUT 8
#define MEMP_NUM_NETDB 0

#define LWIP_RAND() eth_random()
#ifndef __ASSEMBLER__
#include <stdint.h>
uint32_t eth_random(void);
#endif

#endif
