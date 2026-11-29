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
 * Fast DAP_JTAG_Sequence for the STM32F072B-DISCO.
 *
 * CMSIS-DAP's JTAG_Sequence() (used by OpenOCD for all JTAG traffic) has no
 * "fast clock" variant: it always runs the delay loop and executes from flash
 * with a wait state, which limits TCK to about 1 MHz. JTAG_DP.c is compiled
 * with JTAG_Sequence renamed to JTAG_Sequence_Ref (see CMakeLists.txt) and this
 * file provides JTAG_Sequence():
 *
 *  - when the requested clock needs no delay (>= ~4.8 MHz) a tight loop running
 *    from RAM is used: TDI is set together with the falling TCK edge in a single
 *    BSRR write and TDO is sampled late in the TCK low phase
 *  - otherwise the reference implementation is used, so slow clocks keep their
 *    exact timing
 */

#include "DAP_config.h"
#include "DAP.h"

void JTAG_Sequence_Ref(uint32_t info, const uint8_t *tdi, uint8_t *tdo);

__attribute__((section(".data.ramfunc"), noinline, optimize("O2")))
static void jtag_sequence_fast(uint32_t info, const uint8_t *tdi, uint8_t *tdo)
{
  GPIO_TypeDef * const gpioc = GPIOC;
  volatile uint32_t const * const tdo_idr = &GPIOA->IDR;

  const uint32_t tck_low_tdi0 = ((1UL << CLK_PIN) | (1UL << TDI_PIN)) << 16;
  const uint32_t tck_low_tdi1 = ((1UL << CLK_PIN) << 16) | (1UL << TDI_PIN);
  const uint32_t tck_high     = (1UL << CLK_PIN);

  uint32_t n = info & JTAG_SEQUENCE_TCK;
  if (n == 0U) n = 64U;

  gpioc->BSRR = (info & JTAG_SEQUENCE_TMS) ? (1UL << DATA_PIN) : ((1UL << DATA_PIN) << 16);

  while (n)
  {
    uint32_t i_val = *tdi++;
    uint32_t o_val = 0U;
    uint32_t k = (n < 8U) ? n : 8U;
    n -= k;

    for (uint32_t b = 0; b < k; b++)
    {
      gpioc->BSRR = (i_val & 1U) ? tck_low_tdi1 : tck_low_tdi0; // TCK falling edge, new TDI
      i_val >>= 1;
      __NOP(); __NOP();                                         // let TDO settle
      uint32_t bit = (*tdo_idr >> TDO_PIN) & 1U;                 // sample TDO before the rising edge
      gpioc->BSRR = tck_high;                                   // TCK rising edge
      o_val |= bit << b;
    }

    if (info & JTAG_SEQUENCE_TDO) *tdo++ = (uint8_t) o_val;
  }
}

void JTAG_Sequence(uint32_t info, const uint8_t *tdi, uint8_t *tdo)
{
  if (DAP_Data.fast_clock || (DAP_Data.clock_delay <= 1U))
  {
    jtag_sequence_fast(info, tdi, tdo);
  } else
  {
    JTAG_Sequence_Ref(info, tdi, tdo);
  }
}
