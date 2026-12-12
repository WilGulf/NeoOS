TARGET := x86_64-freestanding

USERLAND_ROOT := ../..
STDLIB_DIR := $(USERLAND_ROOT)/libs/stdlib
LIBS := $(STDLIB_DIR)/output/stdlib.o

ZIG ?= zig

CC := $(ZIG) cc -target $(TARGET)
CFLAGS := -g -ffreestanding -falign-jumps -falign-functions -falign-labels -fno-sanitize=undefined \
	-falign-loops -fstrength-reduce -fomit-frame-pointer -finline-functions -fno-builtin \
	-nostdlib -nostartfiles -nodefaultlibs -mgeneral-regs-only -fno-pic -fno-pie -fno-stack-protector \
	-w -Iinc

LLD ?= ld.lld
LDFLAGS := -m elf_x86_64 -z max-page-size=0x1000

OUT := output
INCLUDES := -I ../../libs/stdlib/src -I ./src -Iinc

ELFS := $(OUT)/crt.elf \
	$(OUT)/rm.elf \
	$(OUT)/list.elf \
	$(OUT)/read.elf \
	$(OUT)/mkdir.elf

ifeq ($(V),1)
Q :=
else
Q := @
endif

.PHONY: all clean

all: $(ELFS)

$(OUT):
	@mkdir -p $@

$(OUT)/%.o: src/%.c | $(OUT)
	@echo "  CC    $<"
	$(Q)$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

$(OUT)/crt.elf: output/create.o $(LIBS) link.ld
	@echo "  LD    $@"
	$(Q)$(LLD) $(LDFLAGS) -T link.ld -o $@ $< $(LIBS)

$(OUT)/rm.elf: output/remove.o $(LIBS) link.ld
	@echo "  LD    $@"
	$(Q)$(LLD) $(LDFLAGS) -T link.ld -o $@ $< $(LIBS)

$(OUT)/list.elf: output/list.o $(LIBS) link.ld
	@echo "  LD    $@"
	$(Q)$(LLD) $(LDFLAGS) -T link.ld -o $@ $< $(LIBS)

$(OUT)/read.elf: output/read.o $(LIBS) link.ld
	@echo "  LD    $@"
	$(Q)$(LLD) $(LDFLAGS) -T link.ld -o $@ $< $(LIBS)

$(OUT)/mkdir.elf: output/mkdir.o $(LIBS) link.ld
	@echo "  LD    $@"
	$(Q)$(LLD) $(LDFLAGS) -T link.ld -o $@ $< $(LIBS)


clean:
	rm -rf $(OUT)