TARGET := x86_64-freestanding

ZIG ?= zig
ZIGFLAGS := -target $(TARGET) \
	-mcpu=baseline-mmx-sse-sse2-avx-avx2+soft_float \
	-mno-red-zone -fno-stack-check -fsingle-threaded \
	-O ReleaseSafe -I kernel -I kernel/include
ZIGCFLAGS := -target $(TARGET) -I kernel -I kernel/include

OBJCOPY := x86_64-elf-objcopy

QEMU ?= qemu-system-x86_64
QEMUFLAGS ?=
OVMF ?= /opt/homebrew/share/qemu/edk2-x86_64-code.fd

CC := $(ZIG) cc -target $(TARGET)
CFLAGS := -g -ffreestanding -nostdlib -nostdinc -fno-builtin \
	-fno-stack-protector -fno-sanitize=undefined -mno-red-zone \
	-mgeneral-regs-only -fno-pic -fno-pie \
	-w -I kernel -I kernel/include

DEPFLAGS = -MMD -MP -MF $(@:.o=.d)

AS := nasm
ASFLAGS := -f elf64

LLD ?= ld.lld
LDFLAGS := -m elf_x86_64 -T kernel/link.ld

OUT := output
OBJ_DIR := $(OUT)/obj
DISK := $(OUT)/disk.img

ifeq ($(V),1)
Q :=
SILENT :=
else
Q := @
SILENT := -s
endif

FIRST := kernel/loader.s

SRC_C := $(shell find kernel -name '*.c')
SRC_ASM := $(shell find kernel \( -name '*.s' -o -name '*.asm' \))
SRC_ZIG := $(shell find kernel -name '*.zig')
SRC_ALL := $(FIRST) $(filter-out $(FIRST),$(sort $(SRC_C) $(SRC_ASM) $(SRC_ZIG)))

HEADERS := $(shell find kernel -name '*.h')

OBJS := $(SRC_ALL:%=$(OBJ_DIR)/%.o)
DEPS := $(OBJS:.o=.d)

FONT_DIR := kernel/drivers/io/fb/psf
FONTS := $(wildcard $(FONT_DIR)/*.psfu)
FONT_OBJS := $(patsubst $(FONT_DIR)/%.psfu,$(OBJ_DIR)/fonts/%.psfu.o,$(FONTS))

ALL_OBJS := $(FONT_OBJS) $(OBJS)

NEOFS := NeoFS
MKFS := $(NEOFS)/output/mkfs.neofs
FSCOPY := $(NEOFS)/output/copy.neofs
FSMKDIR := $(NEOFS)/output/mkdir.neofs

ESP_OFFSET := 1048576
FS_OFFSET := 17825792
FS_ARGS := --disk $(DISK) --offset $(FS_OFFSET)

USERLAND_DIRS := libs/stdlib libs/curses launcher \
	execs/login \
	execs/sh \
	execs/fetch \
	execs/fileutils \
	execs/procutils \
	execs/shellutils \
	execs/fbtest

SIMPLE_EXECS := sh fetch fbtest login
FILEUTILS := read rm crt list mkdir
PROCUTILS := kill running
SHELLUTILS := echo pwd sysinfo uptime whoami

define fs_put
	$(Q)$(FSCOPY) $(FS_ARGS) --if=$(1) --trgt=$(2) --flags $(3) --priv $(4)
endef

define fs_mkdir
	$(Q)$(FSMKDIR) $(FS_ARGS) --trgt $(1) --flags $(2) --priv $(3)
endef

.PHONY: all run debug clean userland userland_clean kernel_clean boot_clean neofs_clean
.DELETE_ON_ERROR:

all: $(DISK)

debug: $(OUT)/kernel.elf

run: all
	$(QEMU) -drive if=pflash,format=raw,readonly=on,file=$(OVMF) \
		-drive file=$(DISK),format=raw -m 512M $(QEMUFLAGS)

$(OBJ_DIR)/%.c.o: %.c
	@echo "  CC    $<"
	@mkdir -p $(@D)
	$(Q)$(CC) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(OBJ_DIR)/%.s.o: %.s
	@echo "  AS    $<"
	@mkdir -p $(@D)
	$(Q)$(AS) $(ASFLAGS) $< -o $@

$(OBJ_DIR)/%.asm.o: %.asm
	@echo "  AS    $<"
	@mkdir -p $(@D)
	$(Q)$(AS) $(ASFLAGS) $< -o $@

$(OBJ_DIR)/%.zig.o: %.zig $(HEADERS)
	@echo "  ZIG   $<"
	@mkdir -p $(@D)
	$(Q)$(ZIG) build-obj $(ZIGFLAGS) -femit-bin=$@ $<

$(OBJ_DIR)/fonts/%.psfu.o: $(FONT_DIR)/%.psfu
	@echo "  FONT  $<"
	@mkdir -p $(@D)
	$(Q)cd $(FONT_DIR) && $(OBJCOPY) -I binary -O elf64-x86-64 -B i386 $(notdir $<) $(abspath $@)

-include $(DEPS)

$(OUT)/kernel.bin: $(ALL_OBJS) kernel/link.ld
	@echo "  LD    $@"
	@mkdir -p $(@D)
	$(Q)$(LLD) $(LDFLAGS) $(ALL_OBJS) -o $@

$(OUT)/link_elf.ld: kernel/link.ld
	@mkdir -p $(@D)
	$(Q)sed '/OUTPUT_FORMAT/d' $< > $@

$(OUT)/kernel.elf: $(ALL_OBJS) $(OUT)/link_elf.ld
	@echo "  LD    $@"
	$(Q)$(LLD) -m elf_x86_64 -T $(OUT)/link_elf.ld $(ALL_OBJS) -o $@

$(OUT)/BOOTX64.EFI: $(wildcard boot/src/*.c boot/src/*.h)
	@echo "  BOOT  $@"
	@mkdir -p $(@D)
	$(Q)$(MAKE) $(SILENT) -C boot all
	$(Q)cp boot/output/BOOTX64.EFI $@

$(MKFS) $(FSCOPY) $(FSMKDIR) &:
	@echo "  NEOFS"
	@mkdir -p $(OUT)
	$(Q)$(MAKE) $(SILENT) -C $(NEOFS) all

userland:
	$(Q)for d in $(USERLAND_DIRS); do \
		$(MAKE) -C userland/$$d all || exit 1; \
	done

$(DISK): $(MKFS) $(FSCOPY) $(FSMKDIR) $(OUT)/BOOTX64.EFI $(OUT)/kernel.bin userland
	@echo "  IMG   $@"
	$(Q)dd if=/dev/zero of=$@ bs=1M count=64 2>/dev/null
	$(Q)sgdisk --new=1:2048:+16M --typecode=1:EF00 --new=2:0:0 --typecode=2:8300 $@ >/dev/null
	
	$(Q)mkfs.fat -F 16 -n ESP --offset 2048 $@ 16384 >/dev/null
	$(Q)mmd -i $@@@$(ESP_OFFSET) ::/EFI ::/EFI/BOOT
	$(Q)mcopy -i $@@@$(ESP_OFFSET) $(OUT)/BOOTX64.EFI ::/EFI/BOOT/BOOTX64.EFI
	
	$(Q)$(MKFS) --disk $@ --offset $(FS_OFFSET) --block_size 4096 >/dev/null
	$(call fs_mkdir,boot,r--r--r--,000)
	$(call fs_mkdir,boot/nebulo,r--r--r--,000)
	$(call fs_mkdir,sysro,r--r--r--,000)
	$(call fs_mkdir,sys,r--r--r--,313)
	$(call fs_mkdir,sys/services,r--r--r--,311)
	$(call fs_mkdir,execs,r--r--r--,313)
	$(call fs_mkdir,users,r--r--r--,313)
	
	$(call fs_put,userland/services/login,sys/services/login,rw-rw-rw-,311)
	$(call fs_put,$(OUT)/kernel.bin,boot/kernel.bin,rwxr--r--,000)
	$(call fs_put,userland/configs/boot.cfg,sysro/boot.cfg,rw-r--r--,000)
	$(call fs_put,userland/configs/nebulo.cfg,boot/nebulo/nebulo.cfg,rw-r--r--,000)
	$(call fs_put,userland/configs/password,sys/password,rw-r--r--,311)
	$(call fs_put,userland/configs/group,sys/group,rw-r--r--,311)
	$(call fs_put,userland/launcher/output/launcher.elf,sysro/launcher,rwxr--r--,000)

	$(Q)for e in $(SIMPLE_EXECS); do \
		$(FSCOPY) $(FS_ARGS) --if=userland/execs/$$e/output/$$e.elf --trgt=execs/$$e --flags rwxr-xr-x --priv 113 || exit 1; \
	done

	$(Q)for e in $(FILEUTILS); do \
		$(FSCOPY) $(FS_ARGS) --if=userland/execs/fileutils/output/$$e.elf --trgt=execs/$$e --flags rwxr-xr-x --priv 113 || exit 1; \
	done

	$(Q)for e in $(PROCUTILS); do \
		$(FSCOPY) $(FS_ARGS) --if=userland/execs/procutils/output/$$e.elf --trgt=execs/$$e --flags rwxr-xr-x --priv 113 || exit 1; \
	done

	$(Q)for e in $(SHELLUTILS); do \
		$(FSCOPY) $(FS_ARGS) --if=userland/execs/shellutils/output/$$e.elf --trgt=execs/$$e --flags rwxr-xr-x --priv 113 || exit 1; \
	done

kernel_clean:
	rm -f $(OUT)/kernel.bin $(OUT)/kernel.elf
	rm -rf $(OUT)/obj
	find kernel -name '*.o' -delete

userland_clean:
	$(Q)for d in $(USERLAND_DIRS); do \
		$(MAKE) -C userland/$$d clean; \
	done

boot_clean:
	rm -f $(OUT)/BOOTX64.EFI
	$(MAKE) -C boot clean

neofs_clean:
	$(MAKE) -C $(NEOFS) clean

clean: kernel_clean userland_clean boot_clean neofs_clean
	rm -rf $(OUT)