/*
 * The MIT License (MIT)
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

/*
 * USB CDC <-> UART bridge (virtual COM port) on USART1:
 *
 *   TX  PB6  (P2-8)  -> target RX
 *   RX  PB7  (P2-7)  <- target TX
 *
 * PB6/PB7 (AF0) are used instead of the board's usual USART1 pins PA9/PA10, because
 * PA9/PA10 can be connected to the ST-LINK's UART through solder bridges SB11/SB12;
 * the ST-LINK TX would then drive the RX line.
 *
 * Both directions use DMA and are serviced by polling from the main loop:
 *   - RX: DMA1 Channel 3 writes into a circular buffer, cdc_task() forwards new bytes to USB
 *   - TX: data read from USB is sent with DMA1 Channel 2
 * (default USART1 DMA request mapping, SYSCFG USART1RX/TX_DMA_RMP = 0)
 *
 * The host's line coding (baud rate, data bits, parity, stop bits) is applied to USART1.
 */

#include <stm32f0xx_hal.h>
#include "tusb.h"

void cdc_uart_init(void);
void cdc_task(void);

#define UART_TX_PIN   6U   // GPIOB
#define UART_RX_PIN   7U   // GPIOB
#define UART_DMA_RX   DMA1_Channel3
#define UART_DMA_TX   DMA1_Channel2

#define RX_BUF_SIZE   1024U
#define TX_BUF_SIZE   64U

static uint8_t  rx_buf[RX_BUF_SIZE];
static uint32_t rx_tail;            // next byte of rx_buf to forward to USB

static uint8_t  tx_buf[TX_BUF_SIZE];
static bool     tx_busy;

static void uart_set_line_coding(cdc_line_coding_t const* coding)
{
  uint32_t fck = HAL_RCC_GetPCLK1Freq();
  uint32_t baud = coding->bit_rate ? coding->bit_rate : 115200U;
  uint32_t cr1 = USART_CR1_TE | USART_CR1_RE;
  uint32_t cr2 = 0;
  uint32_t brr;

  // word length includes the parity bit
  bool parity = (coding->parity == CDC_LINE_CODING_PARITY_ODD) || (coding->parity == CDC_LINE_CODING_PARITY_EVEN);
  uint32_t bits = (coding->data_bits >= 7 && coding->data_bits <= 8) ? coding->data_bits : 8U;
  bits += parity ? 1U : 0U;
  if (bits == 9U)      cr1 |= USART_CR1_M0;
  else if (bits == 7U) cr1 |= USART_CR1_M1;

  if (parity) cr1 |= USART_CR1_PCE;
  if (coding->parity == CDC_LINE_CODING_PARITY_ODD) cr1 |= USART_CR1_PS;

  switch (coding->stop_bits)
  {
    case CDC_LINE_CODING_STOP_BITS_1_5: cr2 |= USART_CR2_STOP_0 | USART_CR2_STOP_1; break;
    case CDC_LINE_CODING_STOP_BITS_2:   cr2 |= USART_CR2_STOP_1; break;
    default: break;
  }

  if (baud > (fck / 16U))
  {
    // 8x oversampling, up to fck/8
    uint32_t div = (2U * fck + baud / 2U) / baud;
    if (div < 16U) div = 16U;
    brr = (div & 0xFFF0U) | ((div & 0x000FU) >> 1);
    cr1 |= USART_CR1_OVER8;
  } else
  {
    uint32_t div = (fck + baud / 2U) / baud;
    brr = (div > 0xFFFFU) ? 0xFFFFU : div;
  }

  // wait for an ongoing transmission to finish before reconfiguring
  while (tx_busy && !(DMA1->ISR & DMA_ISR_TCIF2)) {}
  while ((USART1->CR1 & USART_CR1_UE) && !(USART1->ISR & USART_ISR_TC)) {}

  USART1->CR1 = 0;
  USART1->CR2 = cr2;
  USART1->BRR = brr;
  USART1->CR3 = USART_CR3_DMAR | USART_CR3_DMAT | USART_CR3_OVRDIS;
  USART1->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NCF | USART_ICR_PECF;
  USART1->CR1 = cr1 | USART_CR1_UE;
}

void cdc_uart_init(void)
{
  // board_init() set up USART1 as the board debug UART with an RXNE interrupt: take it over
  NVIC_DisableIRQ(USART1_IRQn);

  __HAL_RCC_SYSCFG_CLK_ENABLE();
  __HAL_RCC_DMA1_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_USART1_CLK_ENABLE();
  __HAL_RCC_USART1_FORCE_RESET();
  __HAL_RCC_USART1_RELEASE_RESET();

  SYSCFG->CFGR1 &= ~(SYSCFG_CFGR1_USART1TX_DMA_RMP | SYSCFG_CFGR1_USART1RX_DMA_RMP);

  // release PA9/PA10 (set up as USART1 by board_init) to plain inputs, so USART1 is only on PB6/PB7
  GPIOA->MODER &= ~((0x3UL << (9U * 2U)) | (0x3UL << (10U * 2U)));
  GPIOA->PUPDR &= ~((0x3UL << (9U * 2U)) | (0x3UL << (10U * 2U)));

  // PB6 TX, PB7 RX: AF0, pull-up on RX so an unconnected line idles high
  GPIOB->AFR[0]  &= ~((0xFUL << (UART_TX_PIN * 4U)) | (0xFUL << (UART_RX_PIN * 4U)));
  GPIOB->PUPDR   = (GPIOB->PUPDR & ~((0x3UL << (UART_TX_PIN * 2U)) | (0x3UL << (UART_RX_PIN * 2U))))
                 | (0x1UL << (UART_RX_PIN * 2U));
  GPIOB->OSPEEDR |= (0x3UL << (UART_TX_PIN * 2U));
  GPIOB->MODER   = (GPIOB->MODER & ~((0x3UL << (UART_TX_PIN * 2U)) | (0x3UL << (UART_RX_PIN * 2U))))
                 | (0x2UL << (UART_TX_PIN * 2U)) | (0x2UL << (UART_RX_PIN * 2U));

  cdc_line_coding_t coding = { .bit_rate = 115200, .stop_bits = 0, .parity = 0, .data_bits = 8 };
  uart_set_line_coding(&coding);

  // RX: circular DMA, peripheral -> memory
  UART_DMA_RX->CCR   = 0;
  UART_DMA_RX->CPAR  = (uint32_t) &USART1->RDR;
  UART_DMA_RX->CMAR  = (uint32_t) rx_buf;
  UART_DMA_RX->CNDTR = RX_BUF_SIZE;
  UART_DMA_RX->CCR   = DMA_CCR_MINC | DMA_CCR_CIRC | DMA_CCR_EN;
  rx_tail = 0;

  // TX: memory -> peripheral, started per chunk
  UART_DMA_TX->CCR  = 0;
  UART_DMA_TX->CPAR = (uint32_t) &USART1->TDR;
  tx_busy = false;
}

void cdc_task(void)
{
  // UART -> USB
  uint32_t head = RX_BUF_SIZE - UART_DMA_RX->CNDTR;
  if (head == RX_BUF_SIZE) head = 0;

  while (rx_tail != head)
  {
    uint32_t len = (head > rx_tail) ? (head - rx_tail) : (RX_BUF_SIZE - rx_tail);

    if (tud_cdc_connected())
    {
      uint32_t avail = tud_cdc_write_available();
      if (avail == 0) break;
      len = tud_cdc_write(&rx_buf[rx_tail], TU_MIN(len, avail));
      if (len == 0) break;
    }
    // with no terminal open the data is dropped

    rx_tail = (rx_tail + len) % RX_BUF_SIZE;
  }
  if (tud_cdc_connected()) tud_cdc_write_flush();

  // USB -> UART
  if (tx_busy && (DMA1->ISR & DMA_ISR_TCIF2))
  {
    DMA1->IFCR = DMA_IFCR_CGIF2;
    UART_DMA_TX->CCR = 0;
    tx_busy = false;
  }

  if (!tx_busy && tud_cdc_available())
  {
    uint32_t n = tud_cdc_read(tx_buf, sizeof(tx_buf));
    if (n)
    {
      UART_DMA_TX->CMAR  = (uint32_t) tx_buf;
      UART_DMA_TX->CNDTR = n;
      UART_DMA_TX->CCR   = DMA_CCR_MINC | DMA_CCR_DIR | DMA_CCR_EN;
      tx_busy = true;
    }
  }
}

// Invoked when the host changes the line coding (baud rate, format)
void tud_cdc_line_coding_cb(uint8_t itf, cdc_line_coding_t const* p_line_coding)
{
  (void) itf;
  uart_set_line_coding(p_line_coding);
}
