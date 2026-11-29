cmake_minimum_required(VERSION 3.20)

# Only the STM32F072B-DISCO is supported
set(BOARD stm32f072disco CACHE STRING "Board")
set(FAMILY stm32f0 CACHE STRING "Board family")

set(LIB_DIR ${CMAKE_CURRENT_SOURCE_DIR}/lib)

include(${CMAKE_CURRENT_SOURCE_DIR}/tinyusb/hw/bsp/family_support.cmake)

# Use this project's own (latest) ST HAL, ST CMSIS device and ARM CMSIS Core submodules
# instead of the versions pinned by tinyusb's get_deps.py.
set(ST_HAL_DRIVER ${LIB_DIR}/stm32f0xx_hal_driver)
set(ST_CMSIS ${LIB_DIR}/cmsis_device_f0)
set(CMSIS_5 ${LIB_DIR}/CMSIS_6) # tinyusb's variable name; layout CMSIS/Core/Include is identical
set(STARTUP_FILE_GNU ${ST_CMSIS}/Source/Templates/gcc/startup_${MCU_VARIANT}.s)
set(STARTUP_FILE_Clang ${STARTUP_FILE_GNU})

# tinyusb's optional map-file size report needs tools/linkermap from get_deps.py; skip it when absent
if (NOT EXISTS ${LINKERMAP_PY})
  function(family_add_linkermap TARGET)
  endfunction()
endif ()

project(DapperMime C CXX ASM)
set(PROJECT ${BOARD}-DapperMime)

family_initialize_project(${PROJECT} ${CMAKE_CURRENT_LIST_DIR})

add_executable(${PROJECT})

set(DAP_DIR ${LIB_DIR}/CMSIS-DAP/Firmware)

target_sources(${PROJECT} PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/main.c
        ${CMAKE_CURRENT_SOURCE_DIR}/usb_descriptors.c
        ${DAP_DIR}/Source/DAP.c
        ${DAP_DIR}/Source/JTAG_DP.c
        ${DAP_DIR}/Source/DAP_vendor.c
        ${DAP_DIR}/Source/SWO.c
        ${DAP_DIR}/Source/SW_DP.c
        ${CMAKE_CURRENT_SOURCE_DIR}/bsp/${BOARD}/cdc_uart.c
        ${CMAKE_CURRENT_SOURCE_DIR}/bsp/${BOARD}/swo_usart.c
        ${CMAKE_CURRENT_SOURCE_DIR}/bsp/${BOARD}/jtag_fast.c
        )

target_include_directories(${PROJECT} PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/
        ${DAP_DIR}/Include/
        ${LIB_DIR}/CMSIS_6/CMSIS/Driver/Include/
        ${CMAKE_CURRENT_SOURCE_DIR}/bsp/${BOARD}/
        )

# CMSIS-DAP sources are third-party code; don't apply tinyusb's strict example warnings to them
set_source_files_properties(
        ${DAP_DIR}/Source/DAP.c
        ${DAP_DIR}/Source/JTAG_DP.c
        ${DAP_DIR}/Source/DAP_vendor.c
        ${DAP_DIR}/Source/SWO.c
        ${DAP_DIR}/Source/SW_DP.c
        PROPERTIES COMPILE_OPTIONS "-w")

# JTAG_Sequence() is replaced by the faster version in bsp/<board>/jtag_fast.c, which falls back
# to the reference implementation (renamed to JTAG_Sequence_Ref) for slow clocks
set_property(SOURCE ${DAP_DIR}/Source/JTAG_DP.c APPEND PROPERTY COMPILE_DEFINITIONS JTAG_Sequence=JTAG_Sequence_Ref)

family_configure_device_example(${PROJECT} noos)
