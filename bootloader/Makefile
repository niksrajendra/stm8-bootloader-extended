# STM8 bootloader build

MCU        ?= stm8s003f3
FAMILY     ?= STM8S
ARCH       ?= stm8
CONFIG     ?= release
BUILD_ROOT ?= ../bin
CODE_LOC   ?=

CC         = sdcc
AS         = sdasstm8
OBJCOPY    = sdobjcopy
FLASH_TOOL = stm8flash
PROGRAMMER ?= stlinkv2

SRC_DIR ?= .

ifeq ($(OS),Windows_NT)
	ifneq ($(filter sh sh.exe,$(notdir $(SHELL))),)
		make_dir = mkdir -p "$(1)"
		remove_dir = rm -rf "$(1)"
	else
		make_dir = if not exist "$(1)" mkdir "$(1)"
		remove_dir = if exist "$(1)" rmdir /S /Q "$(1)"
	endif
else
	make_dir = mkdir -p "$(1)"
	remove_dir = rm -rf "$(1)"
endif

# Recursively discover C, assembly, and header files without external tools.
rwildcard = $(foreach d,$(wildcard $(1)/*),$(call rwildcard,$d,$2) $(filter $(subst *,%,$2),$d))

SRCS     := $(call rwildcard,$(SRC_DIR),*.c)
HDRS     := $(call rwildcard,$(SRC_DIR),*.h)
ASM_SRCS ?=

INCLUDE_DIRS := $(sort . $(patsubst ./%,%,$(dir $(HDRS))))
CPPFLAGS += -D$(FAMILY) $(addprefix -I,$(INCLUDE_DIRS))

TARGET_FLAGS := -m$(ARCH) -p$(MCU)
CFLAGS ?= --std-c11
ASFLAGS ?= -plosgff
LDFLAGS ?= -m$(ARCH) --out-fmt-ihx
LDLIBS ?= -lstm8
LINKER_FLAGS := $(if $(strip $(CODE_LOC)),--code-loc $(CODE_LOC))

ifeq ($(MCU),stm8s001j3)
CPPFLAGS += -DCHIP_STM8S001J3
else ifeq ($(MCU),stm8s003f3)
CPPFLAGS += -DCHIP_STM8S003F3
else ifeq ($(MCU),stm8s003k3)
CPPFLAGS += -DCHIP_STM8S003K3
else ifeq ($(MCU),stm8s005k6)
CPPFLAGS += -DCHIP_STM8S005K6
else ifeq ($(MCU),stm8s005C6)
CPPFLAGS += -DCHIP_STM8S005C6
else ifeq ($(MCU),stm8s007c8)
CPPFLAGS += -DCHIP_STM8S007C8
endif

ifeq ($(CONFIG),debug)
CONFIG_FLAGS := -DDEBUG --debug
BUILD_SUFFIX := _debug
else ifeq ($(CONFIG),release)
CONFIG_FLAGS :=
BUILD_SUFFIX :=
else
$(error Unsupported CONFIG '$(CONFIG)'; expected 'debug' or 'release')
endif

BUILD_DIR := $(BUILD_ROOT)/bootloader$(BUILD_SUFFIX)
EXECUTABLE := bootloader$(BUILD_SUFFIX)
HEX_FILE := $(BUILD_DIR)/$(EXECUTABLE).hex
BIN_FILE := $(BUILD_DIR)/$(EXECUTABLE).bin

OBJS := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.rel,$(SRCS))
OBJS += $(patsubst $(SRC_DIR)/%.s,$(BUILD_DIR)/%.rel,$(ASM_SRCS))

.DEFAULT_GOAL := all
.PHONY: all binary clean debug dump_read flash help release

all: $(HEX_FILE)

$(HEX_FILE): $(OBJS)
	@$(call make_dir,$(dir $@))
	$(CC) $(LDFLAGS) $(OBJS) $(LDLIBS) $(LINKER_FLAGS) -o $@
	@echo "Build complete: $(CONFIG) configuration ($@)"

$(BUILD_DIR)/%.rel: $(SRC_DIR)/%.c $(HDRS)
	@$(call make_dir,$(dir $@))
	$(CC) $(TARGET_FLAGS) $(CPPFLAGS) $(CFLAGS) $(CONFIG_FLAGS) -c $< -o $@

$(BUILD_DIR)/%.rel: $(SRC_DIR)/%.s
	@$(call make_dir,$(dir $@))
	$(AS) $(ASFLAGS) -o $@ $<

binary: $(BIN_FILE)

$(BIN_FILE): $(HEX_FILE)
	$(OBJCOPY) -I ihex $< -O binary $@

clean:
	@echo "Cleaning bootloader build outputs"
	@$(call remove_dir,$(BUILD_ROOT)/bootloader)
	@$(call remove_dir,$(BUILD_ROOT)/bootloader_debug)

debug:
	$(MAKE) CONFIG=debug all

release:
	$(MAKE) CONFIG=release all

flash: $(HEX_FILE)
	$(FLASH_TOOL) -c $(PROGRAMMER) -p$(MCU) -w $<

dump_read:
	@$(call make_dir,$(BUILD_DIR))
	$(FLASH_TOOL) -c $(PROGRAMMER) -p$(MCU) -r $(BUILD_DIR)/dump_read.hex

help:
	@echo "make [CONFIG=release|debug] [MCU=stm8s003f3] [BUILD_ROOT=../bin] [PROGRAMMER=stlinkv2] [CODE_LOC=address]"
	@echo "Targets: all, binary, clean, flash, dump_read, help"
