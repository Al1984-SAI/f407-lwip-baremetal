/**
 * @file    uart.c
 * @brief   USART1 console driver (register level).
 */
#include "uart.h"
#include "gpio.h"
#include "stm32f4xx.h"

#define RX_BUF_SIZE 128U   /* power of two */

static volatile uint8_t  s_rx_buf[RX_BUF_SIZE];
static volatile uint32_t s_rx_head;
static volatile uint32_t s_rx_tail;

#define TXQ_SIZE 512U       /* text queued while a binary block is being sent */

static const uint8_t    *s_bin_data;
static volatile uint32_t s_bin_left;
static char              s_txq[TXQ_SIZE];
static uint32_t          s_txq_len;

void uart_console_init(uint32_t pclk2_hz, uint32_t baud)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
    (void)RCC->APB2ENR;

    gpio_config(GPIOA, 9U,  GPIO_MODE_AF, GPIO_OT_PP, GPIO_SPEED_HIGH, GPIO_PULL_NONE, 7U);
    gpio_config(GPIOA, 10U, GPIO_MODE_AF, GPIO_OT_PP, GPIO_SPEED_HIGH, GPIO_PULL_UP,   7U);

    USART1->CR1 = 0U;
    USART1->CR2 = 0U;
    USART1->CR3 = 0U;
    /* OVER8 = 0: BRR = fck / baud (mantissa.fraction packed in one value) */
    USART1->BRR = (pclk2_hz + (baud / 2U)) / baud;

    s_rx_head = 0U;
    s_rx_tail = 0U;

    USART1->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE | USART_CR1_UE;
    NVIC_SetPriority(USART1_IRQn, 12U);
    NVIC_EnableIRQ(USART1_IRQn);
}

static void tx_raw(char c)
{
    while ((USART1->SR & USART_SR_TXE) == 0U) {
    }
    USART1->DR = (uint8_t)c;
}

bool uart_console_bin_busy(void)
{
    return s_bin_left != 0U;
}

void uart_console_poll(void)
{
    uint32_t i;

    if ((s_txq_len == 0U) || uart_console_bin_busy()) {
        return;
    }
    for (i = 0U; i < s_txq_len; i++) {
        tx_raw(s_txq[i]);
    }
    s_txq_len = 0U;
}

void uart_console_putc(char c)
{
    if (uart_console_bin_busy()) {
        if (s_txq_len < TXQ_SIZE) {
            s_txq[s_txq_len] = c;
            s_txq_len++;
        }
        return;
    }
    uart_console_poll();            /* keep the order of messages */
    tx_raw(c);
}

bool uart_console_bin_start(const uint8_t *data, uint32_t len)
{
    if (uart_console_bin_busy() || (len == 0U)) {
        return false;
    }
    uart_console_poll();
    s_bin_data = data;
    s_bin_left = len;
    USART1->CR1 |= USART_CR1_TXEIE;
    return true;
}

void uart_console_write(const char *s, size_t len)
{
    size_t i;
    for (i = 0U; i < len; i++) {
        if (s[i] == '\n') {
            uart_console_putc('\r');
        }
        uart_console_putc(s[i]);
    }
}

void uart_console_puts(const char *s)
{
    while (*s != '\0') {
        if (*s == '\n') {
            uart_console_putc('\r');
        }
        uart_console_putc(*s++);
    }
}

bool uart_console_getc(char *c)
{
    if (s_rx_tail == s_rx_head) {
        return false;
    }
    *c = (char)s_rx_buf[s_rx_tail & (RX_BUF_SIZE - 1U)];
    s_rx_tail++;
    return true;
}

void USART1_IRQHandler(void)
{
    const uint32_t sr = USART1->SR;

    if ((sr & (USART_SR_RXNE | USART_SR_ORE)) != 0U) {
        const uint8_t b = (uint8_t)USART1->DR;   /* reading DR also clears ORE */
        if ((s_rx_head - s_rx_tail) < RX_BUF_SIZE) {
            s_rx_buf[s_rx_head & (RX_BUF_SIZE - 1U)] = b;
            s_rx_head++;
        }
    }
    if (((USART1->CR1 & USART_CR1_TXEIE) != 0U) && ((sr & USART_SR_TXE) != 0U)) {
        USART1->DR = *s_bin_data;
        s_bin_data++;
        s_bin_left--;
        if (s_bin_left == 0U) {
            USART1->CR1 &= ~USART_CR1_TXEIE;
        }
    }
}
