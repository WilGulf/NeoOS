TRIPLE ?= x86_64-freestanding

SRC_DIR := src
OUT_DIR := output
ELF := $(OUT_DIR)/$(LIB).o
INCLUDES := -I $(SRC_DIR) $(EXTRA_INCLUDES)

ZIG ?= zig
CC := $(ZIG) cc -target $(TRIPLE)
CFLAGS := -g $(OPT) -ffreestanding -fno-builtin -fno-pic -fno-pie \
	-fomit-frame-pointer -nostdlib -fno-sanitize=undefined -fno-stack-protector \
	-mgeneral-regs-only -w -MMD -MP $(INCLUDES)

AS := nasm
ASFLAGS := -f elf64

LLD ?= ld.lld
LDFALGS :=

ifeq ($(V),1)
Q :=
else
Q := @
endif

SRCS := $(shell find $(SRC_DIR) \( -name '*.c' -o -name '*.s' -o -name '*.asm' \))
SRC_ALL := $(SRCS)

OBJS := $(SRC_ALL:$(SRC_DIR)/%=$(OUT_DIR)/%.o)
DEPS := $(OBJS:.o=.d)

.PHONY: all clean
.DELETE_ON_ERROR:

all: $(ELF)

$(ELF): $(OBJS)
	@echo "  LD    $@"
	@mkdir -p $(@D)
	$(Q)$(LLD) -m elf_x86_64 -r $(OBJS) -o $@

$(OUT_DIR)/%.c.o: $(SRC_DIR)/%.c
	@echo "  CC    $<"
	@mkdir -p $(@D)
	$(Q)$(CC) $(CFLAGS) -c $< -o $@

$(OUT_DIR)/%.s.o: $(SRC_DIR)/%.s
	@echo "  AS    $<"
	@mkdir -p $(@D)
	$(Q)$(AS) $(ASFLAGS) $< -o $@

$(OUT_DIR)/%.asm.o: $(SRC_DIR)/%.asm
	@echo "  AS    $<"
	@mkdir -p $(@D)
	$(Q)$(AS) $(ASFLAGS) $< -o $@

clean:
	rm -rf $(OUT_DIR) $(ELF)

-include $(DEPS)