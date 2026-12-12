TRIPLE ?= x86_64-freestanding

USERLAND_ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
STDLIB_DIR := $(USERLAND_ROOT)/libs/stdlib
STDLIB := $(STDLIB_DIR)/output/stdlib.o

SRC_DIR := src
INCLUDES := -I $(SRC_DIR) -I $(STDLIB_DIR)/src $(EXTRA_INCLUDES)

ZIG ?= zig
CC := $(ZIG) cc -target $(TRIPLE)
CFLAGS := -g $(OPT) -m64 -ffreestanding -fno-builtin -fno-pic -fno-pie \
	-fomit-frame-pointer -nostdlib -nostartfiles -nodefaultlibs -fno-stack-protector \
	-fno-sanitize=undefined -mgeneral-regs-only -w -MMD -MP $(INCLUDES) $(EXTRA_CFLAGS)

LLD ?= ld.lld
LDFLAGS := -m elf_x86_64 -z max-page-size=0x1000

ifeq ($(V),1)
Q :=
else
Q := @
endif

OUT_DIR := output
LINKER ?= $(USERLAND_ROOT)/link.ld

SRCS := $(shell find $(SRC_DIR) -name '*.c')
OBJS := $(SRCS:$(SRC_DIR)/%.c=$(OUT_DIR)/%.c.o)
DEPS := $(OBJS:.o=.d)
ELF := $(OUT_DIR)/$(TARGET).elf

.PHONY: all clean
.DELETE_ON_ERROR:

all: $(ELF)

$(ELF): $(OBJS) $(STDLIB) $(LINKER)
	@echo "  LD    $@"
	@mkdir -p $(@D)
	$(Q)$(LLD) $(LDFLAGS) -T $(LINKER) -o $@ $(OBJS) $(STDLIB) $(EXTRA_LIBS)

$(OUT_DIR)/%.c.o: $(SRC_DIR)/%.c
	@echo "  CC    $<"
	@mkdir -p $(@D)
	$(Q)$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf $(OUT_DIR)

-include $(DEPS)