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
 * Minimal receive-only CMSIS-Driver USART (Driver_USART2) used by CMSIS-DAP SWO.c
 * for UART (NRZ) SWO capture.
 *
 *   USART2_RX on PA15 (AF1), received with DMA1 Channel 5 (default USART2_RX
 *   request mapping on STM32F07x, SYSCFG_CFGR1.USART2_DMA_RMP = 0).
 */

#include <stm32f0xx_hal.h>
#include "Driver_USART.h"

#define SWO_PIN       15U
#define SWO_DMA_CH    DMA1_Channel5

static ARM_USART_SignalEvent_t cb_event;
static volatile uint32_t rx_num;
static volatile uint8_t  rx_busy;
static volatile uint8_t  rx_overflow;
static volatile uint8_t  rx_framing_error;

static ARM_DRIVER_VERSION usart_get_version(void) {
  ARM_DRIVER_VERSION v = { ARM_USART_API_VERSION, ARM_DRIVER_VERSION_MAJOR_MINOR(1, 0) };
  return v;
}

static ARM_USART_CAPABILITIES usart_get_capabilities(void) {
  ARM_USART_CAPABILITIES cap = { 0 };
  cap.asynchronous = 1;
  return cap;
}

static int32_t usart_initialize(ARM_USART_SignalEvent_t cb) {
  cb_event = cb;
  rx_busy = 0;
  return ARM_DRIVER_OK;
}

static int32_t usart_uninitialize(void) {
  cb_event = NULL;
  return ARM_DRIVER_OK;
}

static int32_t usart_power_control(ARM_POWER_STATE state) {
  switch (state) {
    case ARM_POWER_FULL:
      __HAL_RCC_SYSCFG_CLK_ENABLE();
      __HAL_RCC_DMA1_CLK_ENABLE();
      __HAL_RCC_GPIOA_CLK_ENABLE();
      __HAL_RCC_USART2_CLK_ENABLE();
      __HAL_RCC_USART2_FORCE_RESET();
      __HAL_RCC_USART2_RELEASE_RESET();

      SYSCFG->CFGR1 &= ~SYSCFG_CFGR1_USART2_DMA_RMP; // USART2_RX -> DMA1 Channel 5

      // PA15 -> AF1 (USART2_RX), pull-up keeps the idle line high when unconnected
      GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(0xFUL << ((SWO_PIN - 8U) * 4U))) | (1UL << ((SWO_PIN - 8U) * 4U));
      GPIOA->PUPDR  = (GPIOA->PUPDR & ~(0x3UL << (SWO_PIN * 2U))) | (0x1UL << (SWO_PIN * 2U));
      GPIOA->MODER  = (GPIOA->MODER & ~(0x3UL << (SWO_PIN * 2U))) | (0x2UL << (SWO_PIN * 2U));

      SWO_DMA_CH->CCR  = 0;
      SWO_DMA_CH->CPAR = (uint32_t) &USART2->RDR;

      USART2->CR1 = 0;
      USART2->CR3 = USART_CR3_DMAR | USART_CR3_EIE;

      NVIC_ClearPendingIRQ(DMA1_Channel4_5_6_7_IRQn);
      NVIC_EnableIRQ(DMA1_Channel4_5_6_7_IRQn);
      NVIC_ClearPendingIRQ(USART2_IRQn);
      NVIC_EnableIRQ(USART2_IRQn);
      rx_busy = 0;
      return ARM_DRIVER_OK;

    case ARM_POWER_OFF:
      NVIC_DisableIRQ(USART2_IRQn);
      NVIC_DisableIRQ(DMA1_Channel4_5_6_7_IRQn);
      SWO_DMA_CH->CCR = 0;
      USART2->CR1 = 0;
      USART2->CR3 = 0;
      __HAL_RCC_USART2_CLK_DISABLE();
      // PA15 back to plain input (JTAG TDO)
      GPIOA->MODER &= ~(0x3UL << (SWO_PIN * 2U));
      rx_busy = 0;
      return ARM_DRIVER_OK;

    default:
      return ARM_DRIVER_ERROR_UNSUPPORTED;
  }
}

static int32_t usart_send(const void *data, uint32_t num) {
  (void) data; (void) num;
  return ARM_DRIVER_ERROR_UNSUPPORTED;
}

static int32_t usart_receive(void *data, uint32_t num) {
  if ((data == NULL) || (num == 0U) || (num > 0xFFFFU)) return ARM_DRIVER_ERROR_PARAMETER;
  if (rx_busy) return ARM_DRIVER_ERROR_BUSY;

  rx_overflow = 0;
  rx_framing_error = 0;

  SWO_DMA_CH->CCR   = 0;
  SWO_DMA_CH->CMAR  = (uint32_t) data;
  SWO_DMA_CH->CNDTR = num;
  rx_num  = num;
  rx_busy = 1;
  // peripheral -> memory, 8-bit, memory increment, transfer complete + error interrupts
  SWO_DMA_CH->CCR = DMA_CCR_MINC | DMA_CCR_TCIE | DMA_CCR_TEIE | DMA_CCR_EN;
  return ARM_DRIVER_OK;
}

static int32_t usart_transfer(const void *data_out, void *data_in, uint32_t num) {
  (void) data_out; (void) data_in; (void) num;
  return ARM_DRIVER_ERROR_UNSUPPORTED;
}

static uint32_t usart_get_tx_count(void) {
  return 0;
}

static uint32_t usart_get_rx_count(void) {
  if (!rx_busy) return 0;
  return rx_num - SWO_DMA_CH->CNDTR;
}

static int32_t usart_set_baudrate(uint32_t baudrate) {
  uint32_t fck = HAL_RCC_GetPCLK1Freq();
  uint32_t cr1 = USART2->CR1;
  uint32_t brr;

  if (baudrate == 0U) return ARM_USART_ERROR_BAUDRATE;

  if (baudrate > (fck / 16U)) {
    // 8x oversampling
    uint32_t div = (2U * fck + baudrate / 2U) / baudrate;
    if (div < 16U) return ARM_USART_ERROR_BAUDRATE;
    brr = (div & 0xFFF0U) | ((div & 0x000FU) >> 1);
    cr1 |= USART_CR1_OVER8;
  } else {
    uint32_t div = (fck + baudrate / 2U) / baudrate;
    if (div > 0xFFFFU) return ARM_USART_ERROR_BAUDRATE;
    brr = div;
    cr1 &= ~USART_CR1_OVER8;
  }

  USART2->CR1 = cr1 & ~USART_CR1_UE;
  USART2->BRR = brr;
  USART2->CR1 = cr1 | USART_CR1_UE;
  return ARM_DRIVER_OK;
}

static int32_t usart_control(uint32_t control, uint32_t arg) {
  switch (control & ARM_USART_CONTROL_Msk) {
    case ARM_USART_MODE_ASYNCHRONOUS:
      if ((control & ARM_USART_DATA_BITS_Msk) != ARM_USART_DATA_BITS_8) return ARM_USART_ERROR_DATA_BITS;
      if ((control & ARM_USART_PARITY_Msk) != ARM_USART_PARITY_NONE) return ARM_USART_ERROR_PARITY;
      if ((control & ARM_USART_STOP_BITS_Msk) != ARM_USART_STOP_BITS_1) return ARM_USART_ERROR_STOP_BITS;
      if ((control & ARM_USART_FLOW_CONTROL_Msk) != ARM_USART_FLOW_CONTROL_NONE) return ARM_USART_ERROR_FLOW_CONTROL;
      return usart_set_baudrate(arg);

    case ARM_USART_CONTROL_RX:
      if (arg) {
        USART2->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NCF;
        USART2->CR1 |= USART_CR1_RE;
      } else {
        USART2->CR1 &= ~USART_CR1_RE;
      }
      return ARM_DRIVER_OK;

    case ARM_USART_ABORT_RECEIVE:
      SWO_DMA_CH->CCR = 0;
      DMA1->IFCR = DMA_IFCR_CGIF5;
      rx_busy = 0;
      return ARM_DRIVER_OK;

    case ARM_USART_CONTROL_TX:
    case ARM_USART_ABORT_SEND:
      return ARM_DRIVER_OK;

    default:
      return ARM_DRIVER_ERROR_UNSUPPORTED;
  }
}

static ARM_USART_STATUS usart_get_status(void) {
  ARM_USART_STATUS st = { 0 };
  st.rx_busy          = rx_busy;
  st.rx_overflow      = rx_overflow;
  st.rx_framing_error = rx_framing_error;
  return st;
}

static int32_t usart_set_modem_control(ARM_USART_MODEM_CONTROL control) {
  (void) control;
  return ARM_DRIVER_ERROR_UNSUPPORTED;
}

static ARM_USART_MODEM_STATUS usart_get_modem_status(void) {
  ARM_USART_MODEM_STATUS st = { 0 };
  return st;
}

void DMA1_Channel4_5_6_7_IRQHandler(void);
void DMA1_Channel4_5_6_7_IRQHandler(void) {
  uint32_t isr = DMA1->ISR;

  if (isr & (DMA_ISR_TCIF5 | DMA_ISR_TEIF5)) {
    DMA1->IFCR = DMA_IFCR_CGIF5;
    SWO_DMA_CH->CCR = 0;
    rx_busy = 0;
    if ((isr & DMA_ISR_TCIF5) && cb_event) {
      cb_event(ARM_USART_EVENT_RECEIVE_COMPLETE);
    }
  }
}

void USART2_IRQHandler(void);
void USART2_IRQHandler(void) {
  uint32_t isr = USART2->ISR;
  uint32_t event = 0;

  if (isr & USART_ISR_ORE) {
    USART2->ICR = USART_ICR_ORECF;
    rx_overflow = 1;
    event |= ARM_USART_EVENT_RX_OVERFLOW;
  }
  if (isr & USART_ISR_FE) {
    USART2->ICR = USART_ICR_FECF;
    rx_framing_error = 1;
    event |= ARM_USART_EVENT_RX_FRAMING_ERROR;
  }
  if (isr & USART_ISR_NE) {
    USART2->ICR = USART_ICR_NCF;
  }

  if (event && cb_event) cb_event(event);
}

ARM_DRIVER_USART Driver_USART2 = {
  usart_get_version,
  usart_get_capabilities,
  usart_initialize,
  usart_uninitialize,
  usart_power_control,
  usart_send,
  usart_receive,
  usart_transfer,
  usart_get_tx_count,
  usart_get_rx_count,
  usart_control,
  usart_get_status,
  usart_set_modem_control,
  usart_get_modem_status
};
