/* Developer console input on the ST-LINK virtual COM port. */
#include "board.h"
#include "embrin/port.h"
#include "port_stm32.h"

static volatile uint8_t ring[64];
static volatile uint32_t head, tail;

void port_console_init(void)
{
    USART1->CR1 |= USART_CR1_RXNEIE_RXFNEIE;
    HAL_NVIC_SetPriority(USART1_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(USART1_IRQn);
}

void USART1_IRQHandler(void)
{
    if (USART1->ISR & USART_ISR_ORE) {
        USART1->ICR = USART_ICR_ORECF;
    }
    while (USART1->ISR & USART_ISR_RXNE_RXFNE) {
        uint8_t c = (uint8_t)USART1->RDR;
        if (head - tail < sizeof ring) {
            ring[head % sizeof ring] = c;
            head++;
        }
    }
}

int port_console_getc(void)
{
    if (tail == head) {
        return -1;
    }
    int c = ring[tail % sizeof ring];
    tail++;
    return c;
}
