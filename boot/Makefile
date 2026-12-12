ZIG ?= zig

CC := $(ZIG) cc -target x86_64-freestanding
CFLAGS := -g -fshort-wchar -ffreestanding -mno-red-zone -fpic \
	-fno-stack-protector -fno-sanitize=undefined -w \
	-DEFI_FUNCTION_WRAPPER -MMD -MP \
	-I ./gnu-efi/inc -I ./gnu-efi/inc/x86_64

CROSS ?= x86_64-elf-

LLD ?= ld.lld
LD := $(LLD)
LDFLAGS := -nostdlib -shared -Bsymbolic -znocombreloc \
	-T ./gnu-efi/gnuefi/elf_x86_64_efi.lds \
	-L ./gnu-efi/x86_64/gnuefi \
	-L ./gnu-efi/x86_64/lib

OBJCOPY := $(CROSS)objcopy

LIBS := -lefi -lgnuefi
CRT0 := ./gnu-efi/x86_64/gnuefi/crt0-efi-x86_64.o

SRC := src
OUT := output
GNUEFI := ./gnu-efi

SRCS := $(shell find $(SRC) -name '*.c')
OBJS := $(SRCS:$(SRC)/%=$(OUT)/%.o)
DEPS := $(OBJS:.o=.d)

ifeq ($(V),1)
Q :=
SILENT :=
HUSH :=
else
Q := @
SILENT := -s
HUSH = := >/dev/null 2>&1
endif

.PHONY: all clean
.DELETE_ON_ERROR:

all: $(OUT)/BOOTX64.EFI

$(CRT0):
	@echo "  GNUEFI"
	@mkdir -p $(OUT)
	$(Q)$(MAKE) $(SILENT) -C $(GNUEFI) all ARCH=x86_64 CROSS_COMPILE=$(CROSS) prefix= $(HUSH)

$(OUT)/%.c.o: $(SRC)/%.c
	@echo "  CC    $<"
	@mkdir -p $(@D)
	$(Q)$(CC) $(CFLAGS) -c $< -o $@

$(OUT)/boot.so: $(OBJS) $(CRT0)
	@echo "  LD    $@"
	$(Q)$(LD) $(LDFLAGS) $(CRT0) $(OBJS) $(LIBS) -o $@

$(OUT)/BOOTX64.EFI: $(OUT)/boot.so
	@echo "  EFI   $@"
	$(Q)$(OBJCOPY) \
		-j .text -j .sdata -j .data -j .rodata -j .dynamic -j .dynsym -j .rel -j .rela -j .reloc \
		-I elf64-x86-64 -O efi-app-x86_64 \
		$< $@

clean:
	rm -rf $(OUT)

-include $(DEPS)