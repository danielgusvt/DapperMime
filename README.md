## Dapper Mime

This unearths the name of a weekend project that I did in 2014.  Both then and now, this is a port of [ARM's CMSIS-DAP code](https://github.com/arm-software/CMSIS_5) to a platform without the need for an expensive proprietary compiler and USB drivers.

Whereas the original code used ST's STM32 USB drivers, this new iteration uses [TinyUSB](https://github.com/hathach/tinyusb), an open source cross-platform USB stack for embedded systems.

## Target board

This fork targets only the inexpensive [32F072BDISCOVERY evaluation board](https://www.st.com/en/evaluation-tools/32f072bdiscovery.html) (STM32F072RBT6). It enumerates as a composite USB device with:

- a **CMSIS-DAP v2** interface (vendor class, bulk endpoints, firmware version 2.1.2). On Windows 8.1 and later, Microsoft OS 2.0 descriptors bind WinUSB to it automatically, so no driver is needed. On Linux, the user needs access to the USB device (udev rule).
- a **CMSIS-DAP v1** (HID) interface for older tools
- a CDC interface

Both DAP interfaces support SWD, JTAG and UART SWO, and buffer up to 4 pipelined 64-byte requests.

### Pinout

| Debug signal  | MCU pin | Header | Notes                                       |
|---------------|---------|--------|---------------------------------------------|
| SWCLK / TCK   | PC6     | P2-29  | also red LED LD3                            |
| SWDIO / TMS   | PC7     | P2-28  | also blue LED LD6                           |
| nRESET        | PC8     | P2-27  | open-drain, pull-up; also orange LED LD4    |
| TDI           | PC10    | P2-15  | JTAG only                                   |
| nTRST         | PC12    | P2-13  | JTAG only, optional, open-drain, pull-up    |
| TDO / SWO     | PA15    | P2-16  | JTAG TDO, or SWO (USART2_RX, DMA) in SWD mode |
| GND           | GND     | P1/P2  |                                             |

The green LED LD5 (PC9) lights while a debugger is connected. Pin locations are from UM1690 Table 8. All signals are 3.3 V.

SWO is UART/NRZ only (Manchester is not supported), up to 6 Mbaud, buffered in a 4 KiB trace buffer and read through the `DAP_SWO_Data` command. SWO streaming over a dedicated bulk endpoint is not implemented, because CMSIS-DAP's streaming code requires an RTOS.

## Dependencies

All dependencies are git submodules of this repository:

| Path                       | Project                                                                 | Version |
|----------------------------|-------------------------------------------------------------------------|---------|
| `tinyusb`                  | [TinyUSB](https://github.com/hathach/tinyusb)                           | 0.21.0  |
| `lib/CMSIS-DAP`            | [ARM CMSIS-DAP](https://github.com/ARM-software/CMSIS-DAP)              | 2.1.2   |
| `lib/CMSIS_6`              | [ARM CMSIS 6](https://github.com/ARM-software/CMSIS_6) (Core + Driver headers) | 6.4.0 |
| `lib/stm32f0xx_hal_driver` | [STM32F0 HAL](https://github.com/STMicroelectronics/stm32f0xx_hal_driver) | 1.7.9 |
| `lib/cmsis_device_f0`      | [STM32F0 CMSIS device](https://github.com/STMicroelectronics/cmsis_device_f0) | 2.3.8 |

The build uses these copies of the HAL, the device headers and CMSIS Core instead of the ones TinyUSB's `tools/get_deps.py` would download, so running `get_deps.py` is not required.

## Building

Requirements: `arm-none-eabi-gcc`, CMake >= 3.20 and Ninja.

```
git submodule update --init
make            # or: cmake -S . -B _build -G Ninja && cmake --build _build
make flash      # flash via ST-LINK (STM32_Programmer_CLI)
```

The firmware is written to `_build/stm32f072disco-DapperMime.{elf,bin,hex}`.

## License

TinyUSB is licensed under the [MIT license](https://opensource.org/licenses/MIT).

ARM's CMSIS-DAP and CMSIS_6 code is licensed under the [Apache 2.0 license](https://opensource.org/licenses/Apache-2.0).

ST's STM32F0 HAL is licensed under the BSD-3-Clause license and ST's CMSIS device code under the Apache 2.0 license (see the LICENSE.md in each submodule).

Source code files within this project are licensed under the [MIT license](https://opensource.org/licenses/MIT) unless otherwise stated.

