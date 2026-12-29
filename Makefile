# Top-level build dispatcher for the STM8 project.
# Examples:
#   make                         Build application and bootloader
#   make TARGET=application     Build application only
#   make TARGET=bootloader      Build bootloader only
#   make TARGET=application CONFIG=debug
#   make clean

TARGET ?= all
CONFIG ?= release

BUILD_ARGS := CONFIG=$(CONFIG)
ifneq ($(strip $(MCU)),)
BUILD_ARGS += MCU=$(MCU)
endif

.PHONY: build all application bootloader clean_app clean_boot binary_app binary_boot flash_app flash_boot help

.DEFAULT_GOAL := build

build: $(TARGET)

all: application bootloader

application:
	$(MAKE) -C application $(BUILD_ARGS) all

bootloader:
	$(MAKE) -C bootloader $(BUILD_ARGS) all

clean_app:
	$(MAKE) -C application $(BUILD_ARGS) clean

clean_boot:
	$(MAKE) -C bootloader $(BUILD_ARGS) clean

binary_app:
	$(MAKE) -C application $(BUILD_ARGS) binary

binary_boot:
	$(MAKE) -C bootloader $(BUILD_ARGS) binary

flash_app:
	$(MAKE) -C application $(BUILD_ARGS) flash

flash_boot:
	$(MAKE) -C bootloader $(BUILD_ARGS) flash

help:
	@echo "make [TARGET=all|application|bootloader] [CONFIG=release|debug] [MCU=<mcu_name>]"
	@echo "make TARGET=application"
	@echo "make TARGET=bootloader CONFIG=debug"
	@echo "make clean"
