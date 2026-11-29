# Thin wrapper around the CMake build (the only supported build system).
#   make          - configure (first time) and build into _build/
#   make flash    - flash with ST-LINK (STM32CubeProgrammer CLI)
#   make clean    - remove _build/

BUILD_DIR ?= _build
TARGET    := stm32f072disco-DapperMime

all: $(BUILD_DIR)/build.ninja
	cmake --build $(BUILD_DIR)

$(BUILD_DIR)/build.ninja:
	cmake -S . -B $(BUILD_DIR) -G Ninja

flash: all
	cmake --build $(BUILD_DIR) --target $(TARGET)-stlink

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all flash clean
