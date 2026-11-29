/*
 * The MIT License (MIT)
 *
 * Copyright (c) 2021 Peter Lawrence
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
Pin assignment on the STM32F072B-DISCO (see UM1690 Table 8):

  Signal        MCU pin   Header    Notes
  SWCLK / TCK   PC6       P2-29     also red LED LD3
  SWDIO / TMS   PC7       P2-28     also blue LED LD6
  nRESET        PC8       P2-27     also orange LED LD4, open-drain
  TDI           PC10      P2-15
  nTRST         PC12      P2-13     open-drain (optional, JTAG only)
  TDO / SWO     PA15      P2-16     GPIO input for JTAG TDO, USART2_RX (AF1) for SWO UART capture
  Connected LED PC9       -         green LED LD5

TDO and SWO share PA15 just like they share a pin on the standard ARM 10/20-pin debug connectors.
*/

#ifndef __DAP_CONFIG_H__
#define __DAP_CONFIG_H__

//**************************************************************************************************
/**
\defgroup DAP_Config_Debug_gr CMSIS-DAP Debug Unit Information
\ingroup DAP_ConfigIO_gr
@{
Provides definitions about the hardware and configuration of the Debug Unit.

This information includes:
 - Definition of Cortex-M processor parameters used in CMSIS-DAP Debug Unit.
 - Debug Unit Identification strings (Vendor, Product, Serial Number).
 - Debug Unit communication packet size.
 - Debug Access Port supported modes and settings (JTAG/SWD and SWO).
 - Optional information about a connected Target Device (for Evaluation Boards).
*/

#include "cmsis_compiler.h"
#include "bsp/board_api.h"

#include <stm32f0xx_hal.h>

/// Processor Clock of the Cortex-M MCU used in the Debug Unit.
/// This value is used to calculate the SWD/JTAG clock speed.
#define CPU_CLOCK               48000000U       ///< Specifies the CPU Clock in Hz.

/// Number of processor cycles for I/O Port write operations.
#define IO_PORT_WRITE_CYCLES    2U              ///< I/O Cycles: 2=default, 1=Cortex-M0+ fast I/0.

/// Indicate that Serial Wire Debug (SWD) communication mode is available at the Debug Access Port.
#define DAP_SWD                 1               ///< SWD Mode:  1 = available, 0 = not available.

/// Indicate that JTAG communication mode is available at the Debug Port.
#define DAP_JTAG                1               ///< JTAG Mode: 1 = available, 0 = not available.

/// Configure maximum number of JTAG devices on the scan chain connected to the Debug Access Port.
#define DAP_JTAG_DEV_CNT        8U              ///< Maximum number of JTAG devices on scan chain.

/// Default communication mode on the Debug Access Port.
#define DAP_DEFAULT_PORT        1U              ///< Default JTAG/SWJ Port Mode: 1 = SWD, 2 = JTAG.

/// Default communication speed on the Debug Access Port for SWD and JTAG mode.
#define DAP_DEFAULT_SWJ_CLOCK   1000000U        ///< Default SWD/JTAG clock frequency in Hz.

/// Maximum Package Size for Command and Response data.
/// This is the CMSIS-DAP v2 (bulk) packet size. A request/response larger than the 64 byte
/// full-speed bulk endpoint is split into several USB packets, which cuts the number of USB
/// round trips (e.g. for JTAG sequences). The v1 HID interface always uses 64 byte reports and
/// reports a packet size of 64 to the host. Set to 64U for the standard full-speed behavior.
#define DAP_PACKET_SIZE         512U            ///< Specifies Packet Size in bytes.

/// Maximum Package Buffers for Command and Response data (requests the host may pipeline).
#define DAP_PACKET_COUNT        4U              ///< Specifies number of packets buffered.

/// Indicate that UART Serial Wire Output (SWO) trace is available.
#define SWO_UART                1               ///< SWO UART:  1 = available, 0 = not available.

/// USART Driver instance number for the UART SWO (Driver_USART2, see swo_usart.c).
#define SWO_UART_DRIVER         2               ///< USART Driver instance number (Driver_USART#).

/// Maximum SWO UART Baudrate: USART2 kernel clock 48 MHz with 8x oversampling.
#define SWO_UART_MAX_BAUDRATE   6000000U        ///< SWO UART Maximum Baudrate in Hz.

/// Indicate that Manchester Serial Wire Output (SWO) trace is available.
#define SWO_MANCHESTER          0               ///< SWO Manchester:  1 = available, 0 = not available.

/// SWO Trace Buffer Size.
#define SWO_BUFFER_SIZE         4096U           ///< SWO Trace Buffer Size in bytes (must be 2^n).

/// SWO Streaming Trace (needs a third bulk endpoint and the RTOS based streaming code in SWO.c).
#define SWO_STREAM              0               ///< SWO Streaming Trace: 1 = available, 0 = not available.

/// Clock frequency of the Test Domain Timer (Cortex-M0 has no DWT cycle counter).
#define TIMESTAMP_CLOCK         0U              ///< Timestamp clock in Hz (0 = timestamps not supported).

/// Indicate that UART Communication Port is available.
#define DAP_UART                0               ///< DAP UART:  1 = available, 0 = not available.

/// Indicate that UART Communication via USB COM Port is available.
#define DAP_UART_USB_COM_PORT   0               ///< USB COM Port:  1 = available, 0 = not available.

/// Debug Unit is connected to fixed Target Device.
#define TARGET_FIXED            0               ///< Target: 1 = known, 0 = unknown;

#include "DAP.h"

/** Get Vendor Name string. */
__STATIC_INLINE uint8_t DAP_GetVendorString (char *str) {
  (void)str;
  return (0U);
}

/** Get Product Name string. */
__STATIC_INLINE uint8_t DAP_GetProductString (char *str) {
  (void)str;
  return (0U);
}

/** Get Serial Number string. */
__STATIC_INLINE uint8_t DAP_GetSerNumString (char *str) {
  (void)str;
  return (0U);
}

/** Get Target Device Vendor string. */
__STATIC_INLINE uint8_t DAP_GetTargetDeviceVendorString (char *str) {
  (void)str;
  return (0U);
}

/** Get Target Device Name string. */
__STATIC_INLINE uint8_t DAP_GetTargetDeviceNameString (char *str) {
  (void)str;
  return (0U);
}

/** Get Target Board Vendor string. */
__STATIC_INLINE uint8_t DAP_GetTargetBoardVendorString (char *str) {
  (void)str;
  return (0U);
}

/** Get Target Board Name string. */
__STATIC_INLINE uint8_t DAP_GetTargetBoardNameString (char *str) {
  (void)str;
  return (0U);
}

/** Get Product Firmware Version string. */
__STATIC_INLINE uint8_t DAP_GetProductFirmwareVersionString (char *str) {
  (void)str;
  return (0U);
}

///@}

/* pin definitions */

#define CLK_PIN     6   /* GPIOC */
#define DATA_PIN    7   /* GPIOC */
#define RESET_PIN   8   /* GPIOC */
#define LED_PIN_CON 9   /* GPIOC */
#define TDI_PIN     10  /* GPIOC */
#define NTRST_PIN   12  /* GPIOC */
#define TDO_PIN     15  /* GPIOA, shared with SWO */

#define PIN_HIGH(port, pin)   { (port)->BSRR = (1UL << (pin)); }
#define PIN_LOW(port, pin)    { (port)->BSRR = (1UL << (pin)) << 16; }
#define PIN_OUTPUT(port, pin) { (port)->MODER = ((port)->MODER & ~(0x3UL << ((pin) * 2))) | (0x1UL << ((pin) * 2)); }
#define PIN_INPUT(port, pin)  { (port)->MODER = ((port)->MODER & ~(0x3UL << ((pin) * 2))); }
#define PIN_READ(port, pin)   (((port)->IDR >> (pin)) & 1UL)

//**************************************************************************************************
/**
\defgroup DAP_Config_PortIO_gr CMSIS-DAP Hardware I/O Pin Access
\ingroup DAP_ConfigIO_gr
@{
*/

/** Setup JTAG I/O pins: TCK, TMS, TDI, TDO, nTRST, and nRESET.
 - TCK, TMS, TDI, nTRST, nRESET to output mode and set to high level.
 - TDO to input mode.
*/
__STATIC_INLINE void PORT_JTAG_SETUP (void) {
  PIN_HIGH(GPIOC, CLK_PIN);
  PIN_HIGH(GPIOC, DATA_PIN);
  PIN_HIGH(GPIOC, TDI_PIN);
  PIN_HIGH(GPIOC, NTRST_PIN);
  PIN_HIGH(GPIOC, RESET_PIN);
  PIN_OUTPUT(GPIOC, CLK_PIN);
  PIN_OUTPUT(GPIOC, DATA_PIN);
  PIN_OUTPUT(GPIOC, TDI_PIN);
  PIN_OUTPUT(GPIOC, NTRST_PIN);
  PIN_OUTPUT(GPIOC, RESET_PIN);
  /* TDO (PA15) is left as is: it is either a GPIO input or USART2_RX; IDR reads it in both modes */
}

/** Setup SWD I/O pins: SWCLK, SWDIO, and nRESET.
 - SWCLK, SWDIO, nRESET to output mode and set to default high level.
 - TDI, nTRST to HighZ mode (pins are unused in SWD mode).
*/
__STATIC_INLINE void PORT_SWD_SETUP (void) {
  PIN_HIGH(GPIOC, CLK_PIN);
  PIN_HIGH(GPIOC, DATA_PIN);
  PIN_HIGH(GPIOC, RESET_PIN);
  PIN_OUTPUT(GPIOC, CLK_PIN);
  PIN_OUTPUT(GPIOC, DATA_PIN);
  PIN_OUTPUT(GPIOC, RESET_PIN);
  PIN_INPUT(GPIOC, TDI_PIN);
  PIN_INPUT(GPIOC, NTRST_PIN);
}

/** Disable JTAG/SWD I/O Pins.
 - TCK/SWCLK, TMS/SWDIO, TDI, TDO, nTRST, nRESET to High-Z mode.
*/
__STATIC_INLINE void PORT_OFF (void) {
  PIN_INPUT(GPIOC, CLK_PIN);
  PIN_INPUT(GPIOC, DATA_PIN);
  PIN_INPUT(GPIOC, TDI_PIN);
  PIN_INPUT(GPIOC, NTRST_PIN);
  PIN_INPUT(GPIOC, RESET_PIN);
}

// SWCLK/TCK I/O pin -------------------------------------

__STATIC_FORCEINLINE uint32_t PIN_SWCLK_TCK_IN  (void) {
  return PIN_READ(GPIOC, CLK_PIN);
}

__STATIC_FORCEINLINE void     PIN_SWCLK_TCK_SET (void) {
  PIN_HIGH(GPIOC, CLK_PIN);
}

__STATIC_FORCEINLINE void     PIN_SWCLK_TCK_CLR (void) {
  PIN_LOW(GPIOC, CLK_PIN);
}

// SWDIO/TMS Pin I/O --------------------------------------

__STATIC_FORCEINLINE uint32_t PIN_SWDIO_TMS_IN  (void) {
  return PIN_READ(GPIOC, DATA_PIN);
}

__STATIC_FORCEINLINE void     PIN_SWDIO_TMS_SET (void) {
  PIN_HIGH(GPIOC, DATA_PIN);
}

__STATIC_FORCEINLINE void     PIN_SWDIO_TMS_CLR (void) {
  PIN_LOW(GPIOC, DATA_PIN);
}

__STATIC_FORCEINLINE uint32_t PIN_SWDIO_IN      (void) {
  return PIN_READ(GPIOC, DATA_PIN);
}

__STATIC_FORCEINLINE void     PIN_SWDIO_OUT     (uint32_t bit) {
  if (bit & 1) { PIN_HIGH(GPIOC, DATA_PIN); } else { PIN_LOW(GPIOC, DATA_PIN); }
}

__STATIC_FORCEINLINE void     PIN_SWDIO_OUT_ENABLE  (void) {
  PIN_OUTPUT(GPIOC, DATA_PIN);
}

__STATIC_FORCEINLINE void     PIN_SWDIO_OUT_DISABLE (void) {
  PIN_INPUT(GPIOC, DATA_PIN);
}

// TDI Pin I/O ---------------------------------------------

__STATIC_FORCEINLINE uint32_t PIN_TDI_IN  (void) {
  return PIN_READ(GPIOC, TDI_PIN);
}

__STATIC_FORCEINLINE void     PIN_TDI_OUT (uint32_t bit) {
  if (bit & 1) { PIN_HIGH(GPIOC, TDI_PIN); } else { PIN_LOW(GPIOC, TDI_PIN); }
}

// TDO Pin I/O ---------------------------------------------

__STATIC_FORCEINLINE uint32_t PIN_TDO_IN  (void) {
  return PIN_READ(GPIOA, TDO_PIN);
}

// nTRST Pin I/O -------------------------------------------

__STATIC_FORCEINLINE uint32_t PIN_nTRST_IN   (void) {
  return PIN_READ(GPIOC, NTRST_PIN);
}

__STATIC_FORCEINLINE void     PIN_nTRST_OUT  (uint32_t bit) {
  if (bit & 1) { PIN_HIGH(GPIOC, NTRST_PIN); } else { PIN_LOW(GPIOC, NTRST_PIN); }
}

// nRESET Pin I/O------------------------------------------

__STATIC_FORCEINLINE uint32_t PIN_nRESET_IN  (void) {
  return PIN_READ(GPIOC, RESET_PIN);
}

__STATIC_FORCEINLINE void     PIN_nRESET_OUT (uint32_t bit) {
  if (bit & 1) { PIN_HIGH(GPIOC, RESET_PIN); } else { PIN_LOW(GPIOC, RESET_PIN); }
}

///@}

//**************************************************************************************************
/**
\defgroup DAP_Config_LEDs_gr CMSIS-DAP Hardware Status LEDs
\ingroup DAP_ConfigIO_gr
@{
*/

/** Debug Unit: Set status of Connected LED (green LD5). */
__STATIC_INLINE void LED_CONNECTED_OUT (uint32_t bit) {
  if (bit & 1) { PIN_HIGH(GPIOC, LED_PIN_CON); } else { PIN_LOW(GPIOC, LED_PIN_CON); }
}

/** Debug Unit: Set status Target Running LED. */
__STATIC_INLINE void LED_RUNNING_OUT (uint32_t bit) {
  (void)bit;
}

///@}

//**************************************************************************************************
/**
\defgroup DAP_Config_Timestamp_gr CMSIS-DAP Timestamp
\ingroup DAP_ConfigIO_gr
@{
*/

/** Get timestamp of Test Domain Timer (not supported on Cortex-M0). */
__STATIC_INLINE uint32_t TIMESTAMP_GET (void) {
  return 0;
}

///@}

//**************************************************************************************************
/**
\defgroup DAP_Config_Initialization_gr CMSIS-DAP Initialization
\ingroup DAP_ConfigIO_gr
@{
*/

/** Setup of the Debug Unit I/O pins and LEDs (called when Debug Unit is initialized).
 - I/O clock system enabled.
 - all I/O pins: input buffer enabled, output pins are set to HighZ mode.
 - for nTRST, nRESET a weak pull-up is enabled, outputs are open-drain.
 - LED output pins are enabled and LEDs are turned off.
*/
__STATIC_INLINE void DAP_SETUP (void) {
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();

  PORT_OFF();

  /* high speed outputs for the clock/data lines */
  GPIOC->OSPEEDR |= (0x3UL << (CLK_PIN * 2)) | (0x3UL << (DATA_PIN * 2)) | (0x3UL << (TDI_PIN * 2));

  /* nRESET and nTRST: open-drain with pull-up */
  GPIOC->OTYPER |= (1UL << RESET_PIN) | (1UL << NTRST_PIN);
  GPIOC->PUPDR = (GPIOC->PUPDR & ~((0x3UL << (RESET_PIN * 2)) | (0x3UL << (NTRST_PIN * 2))))
               | (0x1UL << (RESET_PIN * 2)) | (0x1UL << (NTRST_PIN * 2));

  /* TDO/SWO: input with pull-up so a disconnected line reads as idle */
  PIN_INPUT(GPIOA, TDO_PIN);
  GPIOA->PUPDR = (GPIOA->PUPDR & ~(0x3UL << (TDO_PIN * 2))) | (0x1UL << (TDO_PIN * 2));

  /* Connected LED */
  PIN_LOW(GPIOC, LED_PIN_CON);
  PIN_OUTPUT(GPIOC, LED_PIN_CON);
}

/** Reset Target Device with custom specific I/O pin or command sequence.
\return 0 = no device specific reset sequence is implemented.
*/
__STATIC_INLINE uint8_t RESET_TARGET (void) {
  return (0U);
}

///@}

#endif /* __DAP_CONFIG_H__ */
