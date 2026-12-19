# Outils de compilation
CC = gcc
AS = nasm
LD = ld

# Options de compilation
# -m32 : Compiler en 32-bit
# -ffreestanding : Ne pas utiliser la bibliothèque standard C
# -nostdlib : Ne pas lier avec la bibliothèque standard C
# -fno-pie : Produire du code indépendant de la position
CFLAGS = -m32 -ffreestanding -nostdlib -fno-pie -Wall -Wextra -O3 -msse2 -mfpmath=sse -mstackrealign -fomit-frame-pointer -I. -Iinclude -Ikernel -DCONFIG_UTF8_VGA=1
# Lot 69: generated header deps (hand-written rules missed gfx_font_hd.h,
# os_ui_scale.h...): a header edit now rebuilds every object using it
CFLAGS += -MMD -MP
ASFLAGS = -f elf32

# Nom du fichier final de notre OS
OS_IMAGE = build/mohhdy.bin
ISO_IMAGE = build/mohhdy.iso
INITRD_IMAGE = my_initrd.tar
# Lot 47: QEMU tests boot a separate image = production + the proof and
# probe programs below; the production image (run, iso, run-gpt2) has none.
INITRD_TEST_IMAGE = my_initrd_test.tar
INITRD_TEST_DIR := build/initrd_test_root
TEST_ONLY_PROGRAMS = user_program spin ipcwait ipcpoke pcirogue devrogue ataclient atarogue netclaim netrelay netwire \
	vfsflight vfsaliasflight serviceclaim vfsclaim vfscapclaim vfsreleaseclaim vfsreadclaim vfsmutateclaim vfshistclaim \
	waitchild outflood pipeupper pipecount argecho pipeyes pipehead pipeseq pipecat ifcrogue aiclient aistat airogue ggufclient ggufpause
DISK_IMAGE ?= build/overlay.img
GGUF_DISK_IMAGE ?= build/gpt2_gguf_fat16.img
FAT32_SECONDARY_IMAGE ?= build/fat32_secondary.img
GPT2_GGUF_DEPLOY_MODEL ?= models/gpt2-Q3_K_M.gguf
DISK_SECTORS ?= 4353
FAT_BASE_LBA ?= 64
QEMU_DISK_OPTS = -drive file=$(DISK_IMAGE),format=raw,if=ide,cache=writethrough
MODEL_DIR ?= models
GPT2_MODEL ?= $(MODEL_DIR)/gpt2_124M.bin
GPT2_GGUF_MODEL ?= $(MODEL_DIR)/gpt2.gguf
# GPT-2 124M charge ses 475 Mio de poids depuis l'initrd; 1 Gio est le minimum valide.
GPT2_RAM ?= 1024M

# Variables pour la création de l'initrd
USER_SHELL := userspace/shell
INITRD_DIR := initrd_content
BIN_DEST_DIR := $(INITRD_DIR)/bin

# Liste des fichiers objets - MISE À JOUR avec tous les nouveaux fichiers
OBJECTS = build/boot.o build/idt_loader.o build/isr_stubs.o build/paging.o build/context_switch.o build/kctx.o build/userspace_switch.o \
          build/string.o build/pmm.o build/heap.o build/gdt_asm.o build/io_bitmap.o build/ata_job.o build/ata_fsop.o build/fsop_exec.o build/net_relay.o build/ai_relay.o build/net_nic_owner.o build/net_wire.o build/net_p2p.o build/gdt.o build/idt.o build/vmm.o build/vmm_share.o build/task.o \
          build/syscall.o build/elf.o build/initrd.o build/overlay.o build/ata.o build/rtc.o build/fat16.o build/fat32.o build/gpt2_model.o build/gpt2_gguf.o build/gpt2_gguf_loader.o build/gpt2_quant.o build/gpt2_gguf_infer.o build/gpt2_gguf_session.o build/gpt2_tokenizer.o build/gpt2_sample.o build/gpt2_infer.o build/gpt2_generate.o build/interrupts.o \
          build/keyboard.o build/usb_tablet.o build/timer.o build/ipc.o build/ipc_wait.o build/service_registry.o build/multiboot.o build/kernel.o build/vga_console.o build/gfx_desktop.o build/gfx_fb.o build/edid.o build/clipboard.o build/out_capture.o build/pipe.o build/exec_args.o build/user_heap.o build/gfx_term.o build/line_edit.o build/gfx_wm.o build/kbd_buffer.o build/net_ethernet_arp.o build/net_nic.o build/pci.o build/pci_service.o build/device_service.o build/usb_dma.o build/key_seal.o build/ne2k.o build/ne2k_hw.o build/net_dhcp.o build/net_ipv4_udp.o build/net_dns.o build/net_tcp.o build/net_socket.o build/net_llm_socket.o build/sha256.o build/aes_gcm.o build/x509_der.o build/bigint.o build/ecdsa_p256.o build/x25519.o build/rsa_verify.o build/net_tls_record.o build/net_tls_server.o build/net_http_tls.o build/net_llm_client.o build/net_stack_exec.o

# L'ABI partagée influence notamment la taille de task_t et des messages IPC.
# Une évolution de structure doit donc reconstruire toute l'image, pas seulement ipc.o.
# task.h decale les champs de task_t : un .o perime ecrit boot_service sur kctx_valid.
$(OBJECTS): include/os_syscalls.h kernel/task/task.h

# Cible par défaut : construire le système complet (noyau + initrd + disque overlay)
all: $(OS_IMAGE) pack-initrd disk
	@echo "=== MOHHDY v7 - Système avec GPT-2 local construit ==="
	@echo "Noyau: $(OS_IMAGE) ($(shell ls -lh $(OS_IMAGE) | awk '{print $$5}'))"
	@echo "Initrd: $(INITRD_IMAGE) ($(shell ls -lh $(INITRD_IMAGE) | awk '{print $$5}'))"
	@echo "Système prêt pour exécution avec: make run"

# Paquets hôte (Debian/Ubuntu) - même ensemble que .github/workflows/ci.yml
.PHONY: qemu-persistence qemu-platform qemu-production qemu-collab qemu-p2p deps check-build-deps
deps:
	@bash scripts/bootstrap-dev.sh

# nasm, gcc -m32 (gcc-multilib + libc6-dev-i386), qemu-system-i386
check-build-deps:
	@command -v nasm >/dev/null 2>&1 || { \
		echo "ERROR: 'nasm' introuvable. Installez les dépendances : make deps"; \
		echo "       Debian/Ubuntu: sudo apt-get install -y nasm"; \
		exit 1; \
	}
	@mkdir -p build
	@printf 'int main(void){return 0;}\n' | $(CC) -m32 -x c - -o build/.m32-check - >/dev/null 2>&1 || { \
		echo "ERROR: 'gcc -m32' indisponible (paquets gcc-multilib et libc6-dev-i386)."; \
		echo "       Debian/Ubuntu: make deps"; \
		exit 1; \
	}
	@rm -f build/.m32-check
	@command -v qemu-system-i386 >/dev/null 2>&1 || { \
		echo "ERROR: 'qemu-system-i386' introuvable (paquet qemu-system-x86)."; \
		echo "       Debian/Ubuntu: make deps"; \
		exit 1; \
	}

# Règle pour lier les fichiers objets et créer l'image finale

# Network Ring 0 fallback. Default 0 (strict): syscall.c is compiled with
# -DMOHHDY_NET_NO_RING0_FALLBACK, the kernel socket/LLM/peer/wire syscalls
# are refused to every task and the Ring 3 networker (spawned at boot, with
# or without a NE2000) is the only network path. NET_RING0_FALLBACK=1
# restores the historical degraded path in build/mohhdy.bin (make clean
# first). build/mohhdy-netlegacy.bin is always that legacy kernel, for
# comparison (same objects, only syscall.c differs).
NET_RING0_FALLBACK ?= 0
ifeq ($(NET_RING0_FALLBACK),0)
NET_SYSCALL_FLAGS = -DMOHHDY_NET_NO_RING0_FALLBACK
else
NET_SYSCALL_FLAGS =
endif
# Changing NET_RING0_FALLBACK rebuilds syscall.o (stamp file per value).
NET_FLAG_STAMP = build/.net-ring0-fallback-$(NET_RING0_FALLBACK)
$(NET_FLAG_STAMP):
	@mkdir -p build
	@rm -f build/.net-ring0-fallback-*
	@touch $@
# GGUF 109/110 Ring 0 tokenizer/session. Default 0 (strict): syscall.c is
# compiled with -DMOHHDY_GGUF_NO_RING0_FALLBACK. Without a GGUF-ready
# aiworker, or when the relayed job is aborted, 109/110 return
# OS_AI_GGUF_NO_WORKER. GGUF_RING0_FALLBACK=1 restores the Ring 0 session
# (make clean first, or rely on the stamp below). The FP32 SYS_GPT2_GENERATE
# fallback is unchanged. Prompt normalisation and the kernel session mirror
# stay Ring 0 either way.
GGUF_RING0_FALLBACK ?= 0
ifeq ($(GGUF_RING0_FALLBACK),0)
GGUF_SYSCALL_FLAGS = -DMOHHDY_GGUF_NO_RING0_FALLBACK
else
GGUF_SYSCALL_FLAGS =
endif
GGUF_FLAG_STAMP = build/.gguf-ring0-fallback-$(GGUF_RING0_FALLBACK)
$(GGUF_FLAG_STAMP):
	@mkdir -p build
	@rm -f build/.gguf-ring0-fallback-*
	@touch $@
NETLEGACY_IMAGE = build/mohhdy-netlegacy.bin
NETLEGACY_OBJECTS = $(filter-out build/syscall.o build/ne2k_hw.o,$(OBJECTS)) build/syscall-netlegacy.o build/ne2k_hw-full.o build/nic_boot_legacy.o build/boot_storage_strict.o build/boot_storage_install.o build/ata_identify_absent.o build/fat_pio_fallback_absent.o

build/syscall-netlegacy.o: kernel/syscall/syscall.c kernel/syscall/syscall.h kernel/llm/gpt2_gguf_session.h kernel/ata_job.h kernel/ata_fsop.h kernel/fs/fsop_exec.h kernel/exec_args.h kernel/net_relay.h kernel/net_wire.h include/os_syscalls.h kernel/task/task.h $(GGUF_FLAG_STAMP)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(GGUF_SYSCALL_FLAGS) -c $< -o $@

$(NETLEGACY_IMAGE): $(NETLEGACY_OBJECTS)
	@mkdir -p $(dir $@)
	$(LD) -m elf_i386 -T linker.ld -o $@ --start-group $(NETLEGACY_OBJECTS) --end-group

kernel-netlegacy: $(NETLEGACY_IMAGE)

# Strict default image without the Ring 0 network stack. The legacy image
# (above) keeps every object; the strict one drops the stack objects and
# links kernel/net_ring0_absent.c instead. Same kernel.o / syscall.o as
# mohhdy.bin (strict syscall.o). NET_RING0_FALLBACK=1 keeps the full list.
NET_STACK_OBJECTS = build/net_ethernet_arp.o build/net_dhcp.o build/net_ipv4_udp.o build/net_dns.o \
                    build/net_tcp.o build/net_socket.o build/net_llm_socket.o build/aes_gcm.o \
                    build/x509_der.o build/bigint.o build/ecdsa_p256.o build/x25519.o build/rsa_verify.o \
                    build/net_tls_record.o build/net_tls_server.o build/net_http_tls.o \
                    build/net_llm_client.o build/net_stack_exec.o build/net_wire.o build/ne2k.o build/sha256.o build/net_p2p.o
build/net_ring0_absent.o: kernel/net_ring0_absent.c kernel/net_llm_client.h kernel/net_wire.h kernel/net_stack_exec.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
# Lot 6: sha256/aes_gcm are generic crypto used by kernel key sealing.
STRICT_OBJECTS = $(filter-out $(NET_STACK_OBJECTS),$(OBJECTS)) build/sha256.o build/aes_gcm.o build/net_ring0_absent.o build/nic_boot_strict.o build/boot_storage_strict.o build/boot_storage_install.o build/ata_identify_absent.o build/fat_pio_fallback_absent.o
ifeq ($(NET_RING0_FALLBACK),0)
IMAGE_OBJECTS = $(STRICT_OBJECTS)
else
IMAGE_OBJECTS = $(OBJECTS) build/nic_boot_legacy.o build/boot_storage_strict.o build/boot_storage_install.o build/ata_identify_absent.o build/fat_pio_fallback_absent.o
endif
$(OS_IMAGE): $(IMAGE_OBJECTS)
	@mkdir -p $(dir $@)
	$(LD) -m elf_i386 -T linker.ld -o $@ --start-group $(IMAGE_OBJECTS) --end-group

# Cible pour compiler seulement le noyau (sans initrd)
kernel-only: $(OS_IMAGE)
	@echo "=== Noyau MOHHDY Compilé ==="
	@echo "Fichier: $(OS_IMAGE) ($(shell ls -lh $(OS_IMAGE) | awk '{print $$5}'))"

# Règles de compilation pour les fichiers .c du kernel principal
build/kernel.o: kernel/kernel.c kernel/ata_job.h kernel/net_wire.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/vga_console.o: kernel/vga_console.c kernel/vga_console.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/gfx_desktop.o: kernel/gfx_desktop.c kernel/gfx_desktop.h kernel/gfx_font8.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/gfx_wm.o: kernel/gfx_wm.c kernel/gfx_wm.h
	$(CC) $(CFLAGS) -c $< -o $@

build/line_edit.o: kernel/line_edit.c kernel/line_edit.h
	$(CC) $(CFLAGS) -c $< -o $@

build/gfx_term.o: kernel/gfx_term.c kernel/gfx_term.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/user_heap.o: kernel/user_heap.c kernel/user_heap.h include/os_syscalls.h
	$(CC) $(CFLAGS) -c $< -o $@

build/clipboard.o: kernel/clipboard.c kernel/clipboard.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Lot 157: the full argv of a spawned program
build/exec_args.o: kernel/exec_args.c kernel/exec_args.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Lot 46: bounded capture of the output of programs launched from a window
build/out_capture.o: kernel/out_capture.c kernel/out_capture.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Lot 158: streaming kernel pipes between spawned Ring 3 tasks
build/pipe.o: kernel/pipe.c kernel/pipe.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Lot 69 (US-080): EDID parser (physical screen size)
build/edid.o: kernel/edid.c kernel/edid.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/gfx_fb.o: kernel/gfx_fb.c kernel/gfx_fb.h kernel/gfx_desktop.h kernel/vga_console.h kernel/gfx_term.h kernel/clipboard.h kernel/edid.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/io_bitmap.o: kernel/io_bitmap.c kernel/io_bitmap.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/ata_job.o: kernel/ata_job.c kernel/ata_job.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Tranche 4 suite: FS op slot/mirror (kernel) and the FAT/overlay op codec
# and dispatch shared with the Ring 3 atadriver.
build/ata_fsop.o: kernel/ata_fsop.c kernel/ata_fsop.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/fsop_exec.o: kernel/fs/fsop_exec.c kernel/fs/fsop_exec.h kernel/fs/fat16.h kernel/fs/fat32.h fs/overlay.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Tranche 5 suite: NE2000 ownership (kernel vs Ring 3 net-driver worker).
build/net_nic_owner.o: kernel/net_nic_owner.c kernel/net_nic_owner.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/net_relay.o: kernel/net_relay.c kernel/net_relay.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/net_p2p.o: kernel/net_p2p.c kernel/net_p2p.h kernel/net_ipv4_udp.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
build/net_wire.o: kernel/net_wire.c kernel/net_wire.h kernel/ne2k.h kernel/net_socket.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/gdt.o: kernel/gdt.c kernel/gdt.h kernel/io_bitmap.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/idt.o: kernel/idt.c kernel/idt.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
	
build/interrupts.o: kernel/interrupts.c kernel/interrupts.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/keyboard.o: kernel/keyboard.c kernel/keyboard.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/kbd_buffer.o: kernel/input/kbd_buffer.c kernel/input/kbd_buffer.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/usb_tablet.o: kernel/input/usb_tablet.c kernel/input/usb_tablet.h kernel/usb_dma.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/usb_dma.o: kernel/usb_dma.c kernel/usb_dma.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@


build/timer.o: kernel/timer.c kernel/timer.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/ipc.o: kernel/ipc.c kernel/ipc.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/ipc_wait.o: kernel/ipc_wait.c kernel/ipc_wait.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/service_registry.o: kernel/service_registry.c kernel/service_registry.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/multiboot.o: kernel/multiboot.c kernel/multiboot.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/elf.o: kernel/elf.c kernel/elf.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Règles de compilation pour les fichiers de gestion mémoire
build/pmm.o: kernel/mem/pmm.c kernel/mem/pmm.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/vmm.o: kernel/mem/vmm.c kernel/mem/vmm.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/vmm_share.o: kernel/mem/vmm_share.c kernel/mem/vmm.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/heap.o: kernel/mem/heap.c kernel/mem/heap.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/string.o: kernel/mem/string.c kernel/mem/string.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Règles de compilation pour le système de tâches (version complète)
build/task.o: kernel/task/task.c kernel/task/task.h kernel/ata_job.h kernel/out_capture.h kernel/pipe.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Règles de compilation pour les appels système
build/syscall.o: kernel/syscall/syscall.c kernel/syscall/syscall.h kernel/llm/gpt2_gguf_session.h kernel/ata_job.h kernel/ata_fsop.h kernel/fs/fsop_exec.h kernel/exec_args.h kernel/net_relay.h kernel/net_wire.h kernel/out_capture.h kernel/pipe.h include/os_syscalls.h $(NET_FLAG_STAMP) $(GGUF_FLAG_STAMP)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(NET_SYSCALL_FLAGS) $(GGUF_SYSCALL_FLAGS) -c $< -o $@

build/net_ethernet_arp.o: kernel/net_ethernet_arp.c kernel/net_ethernet_arp.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/net_nic.o: kernel/net_nic.c kernel/net_nic.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/pci.o: kernel/pci.c kernel/pci.h kernel/pci_service.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/pci_service.o: kernel/pci_service.c kernel/pci_service.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/key_seal.o: kernel/key_seal.c kernel/key_seal.h kernel/aes_gcm.h kernel/sha256.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/device_service.o: kernel/device_service.c kernel/device_service.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/ne2k.o: kernel/ne2k.c kernel/ne2k.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Tranche 5 suite: NE2000 hardware core shared with the Ring 3 networker.
# The strict image compiles ne2k_probe out. The legacy image keeps it.
build/ne2k_hw.o: kernel/ne2k_hw.c kernel/ne2k.h $(NET_FLAG_STAMP)
	@mkdir -p $(dir $@)
ifeq ($(NET_RING0_FALLBACK),0)
	$(CC) $(CFLAGS) -DMOHHDY_OMIT_NE2K_PROBE -c $< -o $@
else
	$(CC) $(CFLAGS) -c $< -o $@
endif

build/ne2k_hw-full.o: kernel/ne2k_hw.c kernel/ne2k.h $(NET_FLAG_STAMP)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/nic_boot_strict.o: kernel/nic_boot_strict.c kernel/nic_boot.h kernel/ne2k.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/nic_boot_legacy.o: kernel/nic_boot_legacy.c kernel/nic_boot.h kernel/ne2k.h kernel/net_llm_client.h kernel/syscall/syscall.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/boot_storage_strict.o: kernel/boot_storage_strict.c kernel/boot_storage.h kernel/ata.h kernel/ata_job.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/boot_storage_install.o: kernel/boot_storage_install.c kernel/boot_storage.h kernel/ata_job.h kernel/service_registry.h kernel/fs/fat16.h kernel/fs/fat32.h fs/overlay.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/ata_identify_absent.o: kernel/ata_identify_absent.c kernel/ata.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/fat_pio_fallback_absent.o: kernel/fat_pio_fallback_absent.c kernel/fat_pio_fallback.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/net_dhcp.o: kernel/net_dhcp.c kernel/net_dhcp.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/net_ipv4_udp.o: kernel/net_ipv4_udp.c kernel/net_ipv4_udp.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/net_dns.o: kernel/net_dns.c kernel/net_dns.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/net_tcp.o: kernel/net_tcp.c kernel/net_tcp.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/net_socket.o: kernel/net_socket.c kernel/net_socket.h kernel/net_tcp.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/net_stack_exec.o: kernel/net_stack_exec.c kernel/net_stack_exec.h kernel/net_wire.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/net_llm_client.o: kernel/net_llm_client.c kernel/net_llm_client.h kernel/ne2k.h kernel/tls_trust_anchor.h kernel/tls_test_trust_anchor.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/net_llm_socket.o: kernel/net_llm_socket.c kernel/net_llm_socket.h kernel/net_socket.h kernel/net_http_tls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/sha256.o: kernel/sha256.c kernel/sha256.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/aes_gcm.o: kernel/aes_gcm.c kernel/aes_gcm.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/x509_der.o: kernel/x509_der.c kernel/x509_der.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/bigint.o: kernel/bigint.c kernel/bigint.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/ecdsa_p256.o: kernel/ecdsa_p256.c kernel/ecdsa_p256.h kernel/bigint.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/x25519.o: kernel/x25519.c kernel/x25519.h kernel/bigint.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/rsa_verify.o: kernel/rsa_verify.c kernel/rsa_verify.h kernel/bigint.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/net_tls_record.o: kernel/net_tls_record.c kernel/net_tls_record.h kernel/aes_gcm.h kernel/x509_der.h kernel/rsa_verify.h kernel/x25519.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
build/net_tls_server.o: kernel/net_tls_server.c kernel/net_tls_server.h kernel/net_tls_record.h kernel/rsa_verify.h kernel/x25519.h kernel/sha256.h
	$(CC) $(CFLAGS) -c kernel/net_tls_server.c -o $@


build/net_http_tls.o: kernel/net_http_tls.c kernel/net_http_tls.h kernel/net_tcp.h kernel/net_tls_record.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@


# Règles de compilation pour le système de fichiers
build/initrd.o: fs/initrd.c fs/initrd.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/overlay.o: fs/overlay.c fs/overlay.h fs/initrd.h kernel/ata.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/ata.o: kernel/ata.c kernel/ata.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/rtc.o: kernel/rtc.c kernel/rtc.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/fat16.o: kernel/fs/fat16.c kernel/fs/fat16.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/fat32.o: kernel/fs/fat32.c kernel/fs/fat32.h kernel/fs/fat16.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Chargeur GPT-2 local : valide un checkpoint dans l'initrd sans dependance hote.
build/gpt2_model.o: kernel/llm/gpt2_model.c kernel/llm/gpt2_model.h fs/initrd.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Sonde GGUF v3 et index borné ; le loader lit un fichier FAT16 dans un buffer caller-owned.
build/gpt2_gguf.o: kernel/llm/gpt2_gguf.c kernel/llm/gpt2_gguf.h kernel/llm/gpt2_quant.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/gpt2_gguf_loader.o: kernel/llm/gpt2_gguf_loader.c kernel/llm/gpt2_gguf_loader.h kernel/llm/gpt2_gguf.h kernel/fs/fat16.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Kernels de produits Q8_0/Q3_K/Q4_K/Q6_K x FP32 pour la quantification GGUF.
build/gpt2_quant.o: kernel/llm/gpt2_quant.c kernel/llm/gpt2_quant.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Tokenizer GPT-2 local en lecture seule.
build/gpt2_tokenizer.o: kernel/llm/gpt2_tokenizer.c kernel/llm/gpt2_tokenizer.h fs/initrd.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Echantillonnage top-k GPT-2 (sans dependance heap / checkpoint).
build/gpt2_sample.o: kernel/llm/gpt2_sample.c kernel/llm/gpt2_sample.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Noyau d'inference GPT-2 CPU freestanding.
build/gpt2_gguf_session.o: kernel/llm/gpt2_gguf_session.c kernel/llm/gpt2_gguf_session.h kernel/llm/gpt2_generate.h kernel/llm/gpt2_tokenizer.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/gpt2_gguf_infer.o: kernel/llm/gpt2_gguf_infer.c kernel/llm/gpt2_gguf_infer.h kernel/llm/gpt2_gguf_loader.h kernel/llm/gpt2_sample.h kernel/fs/fat16.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/gpt2_generate.o: kernel/llm/gpt2_generate.c kernel/llm/gpt2_generate.h kernel/llm/gpt2_infer.h kernel/llm/gpt2_model.h kernel/llm/gpt2_tokenizer.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/ai_relay.o: kernel/ai_relay.c kernel/ai_relay.h include/os_syscalls.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/gpt2_infer.o: kernel/llm/gpt2_infer.c kernel/llm/gpt2_infer.h kernel/llm/gpt2_sample.h kernel/llm/gpt2_model.h kernel/mem/heap.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Règles pour compiler le code assembleur
build/boot.o: boot/boot.s
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) $< -o $@

build/gdt_asm.o: boot/gdt.s
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) $< -o $@

build/idt_loader.o: boot/idt_loader.s
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) $< -o $@

build/isr_stubs.o: boot/isr_stubs.s
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) $< -o $@

build/paging.o: boot/paging.s
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) $< -o $@

build/context_switch.o: boot/context_switch_new.s
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) $< -o $@

build/kctx.o: boot/kctx.s
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) $< -o $@

build/userspace_switch.o: boot/userspace_switch.s
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) $< -o $@

# Userspace ELFs are gitignored. Always ask the userspace Makefile (incremental).
# The tar is stamped: make qemu-production, qemu-persistence and qemu-osui-web
# each depend on pack-initrd, and a phony recipe was repacking the same
# initrd on every one of those targets inside a single CI job.
.PHONY: userspace-all pack-initrd pack-initrd-now check-initrd-stamp
userspace-all:
	$(MAKE) -C userspace all

# The model profile (MODEL_DIR and which model files it holds, with size
# and mtime) is part of the stamp: switching MODEL_DIR to a directory with
# older files must repack, the mtime test alone kept the previous models.
INITRD_MODELS_KEY = MODEL_DIR=$(MODEL_DIR) $(foreach f,$(MODEL_DIR)/gpt2_tokenizer.bin $(GPT2_MODEL) $(GPT2_GGUF_MODEL),$(f):$(shell stat -c '%s:%Y' $(f) 2>/dev/null || echo absent))

pack-initrd: userspace-all
	@mkdir -p build
	@# Lot 46: the hand-kept initrd files (roadmap, samples, bigfiles) count too: an
	@# edited /roadmap.txt left the old initrd in place. Lot 47: the file list is
	@# compared too (a moved file keeps its old mtime and was never repacked)
	@paths="userspace promptmessage/examples webpages dosapps $(INITRD_DIR)/roadmap.txt $(INITRD_DIR)/samples $(INITRD_DIR)/images $(INITRD_DIR)/bigfiles $(INITRD_DIR)/web $(INITRD_DIR)/etc"; \
	if [ -d "$(MODEL_DIR)" ]; then paths="$$paths $(MODEL_DIR)"; fi; \
	if [ -f build/.initrd-stamp ] && [ -f $(INITRD_IMAGE) ] && [ -f $(INITRD_TEST_IMAGE) ] && \
	    [ -f build/lot67/pki/server_rsa_chain.pem ] && \
	    [ "$$(cat build/.initrd-models 2>/dev/null)" = "$(INITRD_MODELS_KEY)" ] && \
	    [ -z "$$(find $$paths -type f -newer build/.initrd-stamp -print -quit 2>/dev/null)" ] && \
	    [ "$$(find $$paths -type f 2>/dev/null | sort | cksum)" = "$$(cat build/.initrd-list 2>/dev/null)" ]; then \
		echo "[mkinitrd] initrd unchanged"; \
	else \
		$(MAKE) --no-print-directory pack-initrd-now && \
		find $$paths -type f 2>/dev/null | sort | cksum > build/.initrd-list; \
	fi

# Repacks with another MODEL_DIR and back, then checks the stamp logic.
check-initrd-stamp:
	@sh tests/scripts/check_initrd_model_stamp.sh

.PHONY: check-initrd-web-stamp
check-initrd-web-stamp:
	@python3 tests/scripts/check_initrd_web_stamp.py

# Règle pour empaqueter l'initrd automatiquement
pack-initrd-now:
	@echo "[mkinitrd] Création de l'initrd MOHHDY v7..."
	@mkdir -p $(BIN_DEST_DIR) $(INITRD_DIR)/models
	@echo "Ceci est un fichier de test depuis l'initrd !" > $(INITRD_DIR)/test.txt
	@echo "Un autre fichier de demonstration." > $(INITRD_DIR)/hello.txt
	@echo "Configuration du systeme MOHHDY v7" > $(INITRD_DIR)/config.cfg
	@mkdir -p $(INITRD_DIR)/pm && cp -f promptmessage/examples/*.pm $(INITRD_DIR)/pm/
	@mkdir -p $(INITRD_DIR)/web && cp -f webpages/*.html $(INITRD_DIR)/web/
	@python3 scripts/com_from_hex.py dosapps $(INITRD_DIR)/dos
	@echo "#!/bin/sh" > $(INITRD_DIR)/startup.sh
	@echo "echo 'Script de demarrage MOHHDY v7'" >> $(INITRD_DIR)/startup.sh
	@echo "Donnees de demonstration pour l'intelligence artificielle locale" > $(INITRD_DIR)/ai_data.txt
	@echo "Base de connaissances statique - pas de base vectorielle" > $(INITRD_DIR)/ai_knowledge.txt
	@echo "# MOHHDY bare-metal LLM manifest" > $(INITRD_DIR)/models/models.manifest
	@echo "format=llmc_v3" >> $(INITRD_DIR)/models/models.manifest
	@echo "default=gpt2_124M.bin" >> $(INITRD_DIR)/models/models.manifest
	@echo "gpt2_124M.bin|gpt2|124M|FP32|local" >> $(INITRD_DIR)/models/models.manifest
	@echo "gpt2.gguf|gpt2|optional|GGUF-v3|kquant-kernels" >> $(INITRD_DIR)/models/models.manifest
	@echo "# Provide gpt2_124M.bin and gpt2_tokenizer.bin in models/ before build." > $(INITRD_DIR)/models/README.txt
	@echo "# models/gpt2.gguf is optional: v3 structure and Q3_K/Q4_K/Q6_K kernel layouts are validated; full GGUF GPT-2 loading remains pending." >> $(INITRD_DIR)/models/README.txt
	@rm -f "$(INITRD_DIR)/models/gpt2_tokenizer.bin" "$(INITRD_DIR)/models/gpt2_124M.bin"
	@if [ -f "$(MODEL_DIR)/gpt2_tokenizer.bin" ]; then \
		echo "[mkinitrd] Inclusion du tokenizer GPT-2 local..."; \
		cp -f "$(MODEL_DIR)/gpt2_tokenizer.bin" "$(INITRD_DIR)/models/gpt2_tokenizer.bin"; \
	else \
		echo "[mkinitrd] Tokenizer GPT-2 local absent."; \
	fi
	@if [ -f "$(GPT2_MODEL)" ]; then \
		echo "[mkinitrd] Inclusion du checkpoint GPT-2 local..."; \
		cp -f "$(GPT2_MODEL)" "$(INITRD_DIR)/models/gpt2_124M.bin"; \
	else \
		echo "[mkinitrd] Checkpoint GPT-2 local absent."; \
	fi
	@rm -f "$(INITRD_DIR)/models/gpt2.gguf"
	@if [ -f "$(GPT2_GGUF_MODEL)" ]; then \
		echo "[mkinitrd] Inclusion du profil GGUF optionnel..."; \
		cp -f "$(GPT2_GGUF_MODEL)" "$(INITRD_DIR)/models/gpt2.gguf"; \
	fi
	@cp -f $(USER_SHELL) $(BIN_DEST_DIR)/shell
	@cp -f userspace/fake_ai $(BIN_DEST_DIR)/fake_ai
	@cp -f userspace/ai_assistant $(BIN_DEST_DIR)/ai_assistant
	@cp -f userspace/idle $(BIN_DEST_DIR)/idle
	@cp -f userspace/ipcserver $(BIN_DEST_DIR)/ipcserver
	@cp -f userspace/vfsserver $(BIN_DEST_DIR)/vfsserver
	@cp -f userspace/vfsvirtual $(BIN_DEST_DIR)/vfsvirtual
	@cp -f userspace/networker $(BIN_DEST_DIR)/networker
	@cp -f userspace/atadriver $(BIN_DEST_DIR)/atadriver
	@cp -f userspace/pcidriver $(BIN_DEST_DIR)/pcidriver
	@cp -f userspace/ps2driver $(BIN_DEST_DIR)/ps2driver
	@cp -f userspace/serialdriver $(BIN_DEST_DIR)/serialdriver
	@cp -f userspace/vgadriver $(BIN_DEST_DIR)/vgadriver
	@cp -f userspace/usbdriver $(BIN_DEST_DIR)/usbdriver
	@cp -f userspace/ok $(BIN_DEST_DIR)/ok
	@cp -f userspace/aiworker $(BIN_DEST_DIR)/aiworker
	@# Lot 47: proof programs never land in the production tree (old builds left them there)
	@for p in $(TEST_ONLY_PROGRAMS); do rm -f $(BIN_DEST_DIR)/$$p; done
	@rm -rf $(INITRD_TEST_DIR) && mkdir -p $(INITRD_TEST_DIR)/bin
	@cp -f userspace/test_program $(INITRD_TEST_DIR)/bin/user_program
	@cp -f userspace/spin $(INITRD_TEST_DIR)/bin/spin
	@cp -f userspace/ipcwait $(INITRD_TEST_DIR)/bin/ipcwait
	@cp -f userspace/ipcpoke $(INITRD_TEST_DIR)/bin/ipcpoke
	@cp -f userspace/pcirogue $(INITRD_TEST_DIR)/bin/pcirogue
	@cp -f userspace/devrogue $(INITRD_TEST_DIR)/bin/devrogue
	@cp -f userspace/ataclient $(INITRD_TEST_DIR)/bin/ataclient
	@cp -f userspace/atarogue $(INITRD_TEST_DIR)/bin/atarogue
	@cp -f userspace/netclaim $(INITRD_TEST_DIR)/bin/netclaim
	@cp -f userspace/netrelay $(INITRD_TEST_DIR)/bin/netrelay
	@cp -f userspace/netwire $(INITRD_TEST_DIR)/bin/netwire
	@cp -f userspace/vfsflight $(INITRD_TEST_DIR)/bin/vfsflight
	@cp -f userspace/vfsaliasflight $(INITRD_TEST_DIR)/bin/vfsaliasflight
	@cp -f userspace/serviceclaim $(INITRD_TEST_DIR)/bin/serviceclaim
	@cp -f userspace/vfsclaim $(INITRD_TEST_DIR)/bin/vfsclaim
	@cp -f userspace/vfscapclaim $(INITRD_TEST_DIR)/bin/vfscapclaim
	@cp -f userspace/vfsreleaseclaim $(INITRD_TEST_DIR)/bin/vfsreleaseclaim
	@cp -f userspace/vfsreadclaim $(INITRD_TEST_DIR)/bin/vfsreadclaim
	@cp -f userspace/vfsmutateclaim $(INITRD_TEST_DIR)/bin/vfsmutateclaim
	@cp -f userspace/vfshistclaim $(INITRD_TEST_DIR)/bin/vfshistclaim
	@cp -f userspace/waitchild $(INITRD_TEST_DIR)/bin/waitchild
	@cp -f userspace/outflood $(INITRD_TEST_DIR)/bin/outflood
	@cp -f userspace/pipeupper $(INITRD_TEST_DIR)/bin/pipeupper
	@cp -f userspace/argecho $(INITRD_TEST_DIR)/bin/argecho
	@cp -f userspace/pipecount $(INITRD_TEST_DIR)/bin/pipecount
	@cp -f userspace/pipeyes $(INITRD_TEST_DIR)/bin/pipeyes
	@cp -f userspace/pipehead $(INITRD_TEST_DIR)/bin/pipehead
	@cp -f userspace/pipeseq $(INITRD_TEST_DIR)/bin/pipeseq
	@cp -f userspace/pipecat $(INITRD_TEST_DIR)/bin/pipecat
	@cp -f userspace/ifcrogue $(INITRD_TEST_DIR)/bin/ifcrogue
	@cp -f userspace/aiclient $(INITRD_TEST_DIR)/bin/aiclient
	@cp -f userspace/aistat $(INITRD_TEST_DIR)/bin/aistat
	@cp -f userspace/airogue $(INITRD_TEST_DIR)/bin/airogue
	@cp -f userspace/ggufclient $(INITRD_TEST_DIR)/bin/ggufclient
	@cp -f userspace/ggufpause $(INITRD_TEST_DIR)/bin/ggufpause
	@tar -C $(INITRD_DIR) -cf $(INITRD_IMAGE) .
	@cp -f $(INITRD_IMAGE) $(INITRD_TEST_IMAGE)
	@tar -C $(INITRD_TEST_DIR) -rf $(INITRD_TEST_IMAGE) $(addprefix ./bin/,$(TEST_ONLY_PROGRAMS))
	@# Lot 67: the throw-away test CA of the offline HTTPS test, test image only
	@if [ ! -f build/lot67/pki/test_ca.pem ] || [ ! -f build/lot67/pki/server_rsa_chain.pem ]; then python3 scripts/lot67_gen_pki.py build/lot67/pki >/dev/null; fi
	@mkdir -p $(INITRD_TEST_DIR)/etc && cp -f build/lot67/pki/test_ca.pem $(INITRD_TEST_DIR)/etc/ca-test.pem
	@tar -C $(INITRD_TEST_DIR) -rf $(INITRD_TEST_IMAGE) ./etc/ca-test.pem
	@echo "[mkinitrd] Test image $(INITRD_TEST_IMAGE): production + $(words $(TEST_ONLY_PROGRAMS)) proof programs"
	@mkdir -p build
	@touch build/.initrd-stamp
	@echo "$(INITRD_MODELS_KEY)" > build/.initrd-models
	@echo "[mkinitrd] Packed executables into $(INITRD_IMAGE)"

# ===== ISO (GRUB) Build =====
.PHONY: iso check-iso-deps run-iso iso-clean

check-iso-deps:
	@command -v grub-mkrescue >/dev/null 2>&1 || { \
		echo "ERROR: 'grub-mkrescue' introuvable. Installez grub-pc-bin et xorriso."; \
		echo "       Debian/Ubuntu: sudo apt-get install -y grub-pc-bin xorriso"; \
		exit 1; \
	}
	@command -v xorriso >/dev/null 2>&1 || { \
		echo "ERROR: 'xorriso' introuvable. Installez-le: sudo apt-get install -y xorriso"; \
		exit 1; \
	}

# Construire une image ISO bootable (Multiboot + GRUB2)
iso: check-iso-deps $(OS_IMAGE) pack-initrd
	@echo "=== Construction ISO bootable (GRUB2) ==="
	@rm -rf build/isodir
	@mkdir -p build/isodir/boot/grub
	@cp -f $(OS_IMAGE) build/isodir/boot/mohhdy.bin
	@cp -f $(INITRD_IMAGE) build/isodir/boot/$(INITRD_IMAGE)
	@echo "set timeout=0" > build/isodir/boot/grub/grub.cfg
	@echo "set default=0" >> build/isodir/boot/grub/grub.cfg
	@echo "menuentry 'MOHHDY' {" >> build/isodir/boot/grub/grub.cfg
	@echo "  multiboot /boot/mohhdy.bin" >> build/isodir/boot/grub/grub.cfg
	@echo "  module    /boot/$(INITRD_IMAGE)" >> build/isodir/boot/grub/grub.cfg
	@echo "  boot" >> build/isodir/boot/grub/grub.cfg
	@echo "}" >> build/isodir/boot/grub/grub.cfg
	@grub-mkrescue -o $(ISO_IMAGE) build/isodir >/dev/null 2>&1 || \
		(grub-mkrescue -o $(ISO_IMAGE) build/isodir)
	@echo "ISO générée: $(ISO_IMAGE)"

# Lancer l'ISO avec QEMU (boot CD)
run-iso: iso disk
	qemu-system-i386 -cdrom $(ISO_IMAGE) -boot d -m $(GPT2_RAM) -cpu pentium3 -no-reboot -no-shutdown $(QEMU_DISK_OPTS)

iso-clean:
	@rm -rf build/isodir $(ISO_IMAGE)

# Compile tous les programmes utilisateur
user-program userspace/shell userspace/fake_ai userspace/test_program userspace/ai_assistant userspace/idle userspace/spin userspace/ipcserver userspace/ipcwait userspace/ipcpoke userspace/vfsserver userspace/vfsvirtual userspace/networker userspace/vfsflight userspace/serviceclaim userspace/vfsclaim userspace/vfscapclaim userspace/vfsreleaseclaim userspace/vfsreadclaim userspace/vfsmutateclaim userspace/vfshistclaim userspace/waitchild userspace/ok userspace/aiworker userspace/aiclient userspace/aistat userspace/airogue userspace/ggufclient userspace/ggufpause: userspace-all

# Cible pour exécuter l'OS dans QEMU avec initrd (mode console corrigé)
run: $(OS_IMAGE) pack-initrd disk
	qemu-system-i386 -kernel $(OS_IMAGE) -initrd $(INITRD_IMAGE) \
		-display curses \
		-m $(GPT2_RAM) -cpu pentium3 \
		-no-reboot -no-shutdown $(QEMU_DISK_OPTS)

# Bureau graphique QEMU : le VBE epouse la fenetre GTK (zoom-to-fit + resize COM2).
run-gui: $(OS_IMAGE) pack-initrd disk
	@echo "Mohhdy desktop QEMU VBE : fenetre graphique (pas HTML)"
	@echo "Cerveau = guest C (osui_runtime.c). chrome=qemu_fb display_surface=vbe_lfb"
	@echo "llm=stub_echo us031_complete=false python_facade=false guest_html_stage=false"
	python3 scripts/qemu_gui_fit.py

# Alias explicite (meme chose que run-gui)
run-qemu-gtk: run-gui

# Alternative nographic (si curses ne fonctionne pas)
run-nographic: $(OS_IMAGE) pack-initrd disk
	@echo "=== Mode NOGRAPHIC - Clavier peut être limité ==="
	@echo "Utilisez 'make run' pour le mode console optimal"
	qemu-system-i386 -kernel $(OS_IMAGE) -initrd $(INITRD_IMAGE) \
		-nographic \
		-chardev stdio,id=serial0 \
		-m $(GPT2_RAM) -cpu pentium3 \
		-no-reboot -no-shutdown $(QEMU_DISK_OPTS)

# Cible pour tester le clavier avec GUI et capture des logs série
run-kbd-gui-test: $(OS_IMAGE) pack-initrd
	@echo "=== Test Clavier avec Interface Graphique ==="
	@echo "1. QEMU va s'ouvrir dans une fenêtre graphique"
	@echo "2. Les logs série seront sauvés dans keyboard_test_serial.log"
	@echo "3. Testez le clavier dans la fenêtre QEMU"
	@echo "4. Fermez QEMU quand terminé, puis vérifiez les logs"
	@echo "=============================================="
	qemu-system-i386 -kernel $(OS_IMAGE) -initrd $(INITRD_TEST_IMAGE) \
		-m 256M -vga std \
		-machine type=pc,accel=tcg \
		-device i8042 \
		-serial file:keyboard_test_serial.log \
		-rtc base=utc -no-reboot &
	@echo "QEMU lancé en arrière-plan. Attendez qu'il s'ouvre..."
	@sleep 3
	@echo "Maintenant:"
	@echo "1. Cliquez dans la fenêtre QEMU pour la focus"
	@echo "2. Tapez quelques caractères"
	@echo "3. Appuyez sur Ctrl+Alt+G pour libérer la souris"
	@echo "4. Fermez QEMU avec Alt+F4 ou le bouton X"
	@echo "5. Vérifiez les résultats avec: tail -50 keyboard_test_serial.log"
		-monitor stdio \
		-machine pc \
		-no-reboot -no-shutdown

# Cible pour test interactif du clavier
run-interactive: $(OS_IMAGE) pack-initrd
	@echo "=== Test Interactif du Clavier MOHHDY ==="
	@echo "Instructions:"
	@echo "1. Le système va démarrer avec interface graphique"
	@echo "2. Tapez des caractères pour tester le clavier"
	@echo "3. Utilisez Ctrl+Alt+2 pour accéder au moniteur QEMU"
	@echo "4. Dans le moniteur, tapez 'quit' pour quitter"
	@echo ""
	qemu-system-i386 -kernel $(OS_IMAGE) -initrd $(INITRD_IMAGE) \
		-serial stdio \
		-monitor telnet:localhost:4444,server,nowait \
		-machine pc

# Cible pour tester la compilation sans exécution
test-build: $(OS_IMAGE)
	@echo "Compilation réussie ! Image générée: $(OS_IMAGE)"
	@ls -la $(OS_IMAGE)

# Cible pour afficher les informations sur l'initrd
info-initrd: pack-initrd
	@echo "Contenu de l'initrd:"
	@tar -tvf $(INITRD_IMAGE)

# Cible pour afficher les informations sur le programme utilisateur
info-user:
	@$(MAKE) -C userspace info

# Cible pour nettoyer le projet
clean:
	rm -rf build
	rm -f $(INITRD_IMAGE) $(INITRD_TEST_IMAGE)
	rm -rf initrd_content
	rm -f output.log
	@$(MAKE) -C userspace clean

# Cible pour nettoyer complètement (y compris les fichiers de sauvegarde)
distclean: clean
	rm -f *~ */*~ */*/*~
	rm -f *.bak */*.bak */*/*.bak

# Cibles pour les tests de non-régression
test-setup:
	@echo "=== Configuration des tests de non-régression ==="
	@$(MAKE) -C tests setup
	@echo "Tests configurés avec succès"

test-quick:
	@echo "=== Tests rapides (critiques seulement) ==="
	@$(MAKE) -C tests test-quick

test-kernel:
	@echo "=== Tests des modules kernel ==="
	@$(MAKE) -C tests test-kernel

test-userspace:
	@echo "=== Tests des modules userspace ==="
	@$(MAKE) -C tests test-userspace

qemu-persistence: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_persistence.py

qemu-production: $(OS_IMAGE) pack-initrd
	@python3 tests/integration/test_qemu_production.py

qemu-perf-endurance: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_perf_endurance.py

test-all:
	@echo "=== Suite complète de tests de non-régression ==="
	@$(MAKE) -C tests test
	@python3 scripts/extract_guest_commands.py --check
	@python3 scripts/check_gui_parity.py
	@python3 tests/scripts/test_python_facade_removed.py
	@python3 tests/scripts/check_shell_dispatch_returns.py
	@python3 tests/scripts/check_initrd_capacity.py
	@python3 tests/scripts/check_p2p_mesh_heal_before_crash.py
	@sh tests/scripts/test_lot67_web_host.sh

# Lot 154: the JavaScript engine's host tests rebuilt with a collection
# inside running scripts every N allocations and freed blocks poisoned
# (tests/scripts/gc_stress_js.sh). Not part of test-all (CI job
# lot154-js-gc-stress runs it).
.PHONY: test-gc-stress
test-gc-stress:
	@sh tests/scripts/gc_stress_js.sh $${GC_STRESS_N:-997}

# Host unit tests rebuilt with --coverage, then one gcov line percentage.
# Not part of test-all. CI job "coverage" runs it with COVERAGE_MIN, a floor
# below the measured value: a drop under the floor fails the job.
COVERAGE_MIN ?=
coverage:
	@$(MAKE) -C tests clean
	@$(MAKE) -C tests ENABLE_COVERAGE=1 test
	@COVERAGE_MIN="$(COVERAGE_MIN)" $(MAKE) -C tests ENABLE_COVERAGE=1 coverage-report

test-performance:
	@echo "=== Tests de performance et benchmarks ==="
	@$(MAKE) -C tests benchmark

test-valgrind:
	@echo "=== Tests avec détection de fuites mémoire ==="
	@command -v valgrind >/dev/null 2>&1 || { \
		echo "INFO: 'valgrind' non installé. Les tests mémoire sont ignorés."; \
		echo "      Pour l'installer: sudo apt-get install -y valgrind"; \
		exit 0; \
	}
	@$(MAKE) -C tests test-valgrind || true

test-clean:
	@echo "=== Nettoyage des fichiers de test ==="
	@$(MAKE) -C tests clean

# Cible pour les développeurs - tests avant commit
pre-commit-tests: check-build-deps $(OS_IMAGE) pack-initrd test-quick
	@echo "=== Vérification pré-commit terminée ==="

# Cible pour l'intégration continue
ci-tests: $(OS_IMAGE) pack-initrd
	@echo "=== Tests d'intégration continue ==="
	@$(MAKE) -C tests ci-test

# Image disque IDE brute (snapshot overlay). Recréee seulement si absente.
$(DISK_IMAGE): tests/scripts/make_fat16_image.py
	@mkdir -p $(dir $@)
	dd if=/dev/zero of=$@ bs=512 count=$(DISK_SECTORS) status=none
	python3 tests/scripts/make_fat16_image.py --image $@

.PHONY: disk fat16-fixture gguf-disk
disk: $(DISK_IMAGE)

fat16-fixture: $(DISK_IMAGE)
	@python3 tests/scripts/make_fat16_image.py --image $(DISK_IMAGE)

# Boot QEMU headless, tape ls/cat/ps/uptime (sendkey), exige l'initrd et le noyau.
qemu-smoke: $(OS_IMAGE) pack-initrd disk
	@chmod +x tests/scripts/ci_qemu_smoke.sh
	@tests/scripts/ci_qemu_smoke.sh

# Contrats d’intégration QEMU versionnés : boot, shell/overlay, préemption IRQ0
# et absence réseau OpenAI explicitement vérifiable.
.PHONY: gui-captures gui-record
gui-captures: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/gui_screendump.py

gui-record: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/gui_record_demo.py

.PHONY: integration-qemu qemu-gui-lot49 qemu-p2p-mesh qemu-p2p-phase5 qemu-promptmessage qemu-net-no-ring0 qemu-net-loss-recovery qemu-pci-driver qemu-input-drivers qemu-usb-driver qemu-net-loopback-worker qemu-net-peer-tls-worker kernel-netlegacy qemu-integration-plan qemu-irq0-preemption qemu-ai-provider qemu-ne2k-status qemu-ne2k-tls-http qemu-ne2k-tls-sse qemu-ne2k-tls-next qemu-ne2k-tls-multipair qemu-ps2-dual qemu-ne2k-shared-topology qemu-ne2k-tls-multi-guest qemu-ne2k-guest-app-traffic qemu-ne2k-guest-tls-peer qemu-ne2k-guest-tls-chat qemu-ne2k-guest-tls-server qemu-ne2k-guest-tls-metier qemu-foundation-steps qemu-ipc-foundation qemu-ata-driver qemu-net-worker qemu-net-wire qemu-vfs-service qemu-service-grant qemu-ai-worker qemu-ai-gguf
qemu-irq0-preemption: $(OS_IMAGE) pack-initrd disk
	@python3 tests/integration/test_qemu_irq0_preemption.py

qemu-ai-provider: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_ai_provider_commands.py
qemu-ne2k-status: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_ne2k_status.py

qemu-ne2k-tls-multipair: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_ne2k_tls_multipair.py

# Garde 2 gate: two simultaneous TCG guests + host-mutexed PS/2 inject.
# Not part of integration-qemu. Prerequisite for shared Ethernet topology.
qemu-ps2-dual: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_ps2_dual_inject.py

# Tranche 2: dual guests on shared 127.0.0.1 socket hub (no TAP). Hors integration-qemu / ci.
qemu-ne2k-shared-topology: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_ne2k_shared_topology.py

qemu-ne2k-tls-multi-guest: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_ne2k_tls_multi_guest.py

# Suite tranche 2: ARP croise + SYN peer.local sur hub partage (hors ci).
qemu-ne2k-guest-app-traffic: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_ne2k_guest_app_traffic.py

# Suite guest-guest : B LISTEN + SYN-ACK invite (hors ci).
qemu-ne2k-guest-tls-peer: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_ne2k_guest_tls_peer.py

# Suite guest-guest : ACK final + ClientHello TLS 1.2 (hors ci).
qemu-ne2k-guest-tls-chat: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_ne2k_guest_tls_chat.py

# Suite guest-guest : role serveur TLS B jusqu a Finished (hors ci).
qemu-ne2k-guest-tls-server: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_ne2k_guest_tls_server.py

# Lot 6 US-067: gRPC unary call over real guest TCP between two guests.
.PHONY: qemu-grpc-guests
qemu-grpc-guests: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_grpc_guests.py

# Chat metier chiffre sur la session TLS guest-guest (hors ci).
qemu-ne2k-guest-tls-metier: $(OS_IMAGE) pack-initrd
	@METIER=1 python3 tests/scripts/test_qemu_ne2k_guest_tls_server.py

qemu-foundation-steps: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_foundation_steps.py
qemu-ipc-foundation: $(OS_IMAGE) pack-initrd disk
	@python3 tests/integration/test_qemu_ipc_foundation.py

# Phase 4: PromptMessage language in the guest shell (US-046..US-057).
qemu-promptmessage: $(OS_IMAGE) pack-initrd disk
	@python3 tests/integration/test_qemu_promptmessage.py

# Tranche 4: Ring 3 ATA PIO driver with TSS IOPB port capability.
qemu-ata-driver: $(OS_IMAGE) pack-initrd disk
	@python3 tests/integration/test_qemu_ata_driver.py

qemu-vfs-service: $(OS_IMAGE) pack-initrd disk
	@python3 tests/integration/test_qemu_vfs_service.py

# Tranche 5: net-driver worker gate on NE2000/socket/peer/LLM-network syscalls.
qemu-net-worker: $(OS_IMAGE) pack-initrd disk
	@python3 tests/integration/test_qemu_net_worker.py

# Tranche 5 slice 3: wire TCP through the worker to a local echo peer
# (-netdev socket, no user-net, no public internet).
qemu-net-wire: $(OS_IMAGE) pack-initrd disk
	@python3 tests/integration/test_qemu_net_wire.py

# Inventory item 4: GPT-2 FP32 in the Ring 3 aiworker (synthetic checkpoint,
# token equality worker / Ring 0 / fallback, rogue replies refused).
qemu-ai-worker: $(OS_IMAGE) pack-initrd
	@python3 tests/integration/test_qemu_ai_worker.py

# Inventory item 4, GGUF slice: GPT-2 GGUF sampling steps (109/110) in the
# Ring 3 aiworker (synthetic K-quant GGUF on a FAT16 IDE disk, worker-only
# bulk read, token equality worker / Ring 0 / fallback).
qemu-ai-gguf: $(OS_IMAGE) pack-initrd
	@python3 tests/integration/test_qemu_ai_gguf.py
	@python3 tests/integration/test_qemu_ai_gguf_only.py

# GGUF-only initrd (tokenizer, no FP32 checkpoint): the boot aiworker must
# still be spawned and serve 109/110 from the disk GGUF (no -148).
.PHONY: qemu-ai-gguf-only
qemu-ai-gguf-only: $(OS_IMAGE) pack-initrd
	@python3 tests/integration/test_qemu_ai_gguf_only.py

qemu-service-grant: $(OS_IMAGE) pack-initrd disk
	@python3 tests/integration/test_qemu_service_grant.py

.PHONY: qemu-gui-esc qemu-gui-shell qemu-gui-term-window qemu-osui-web qemu-osui-peer qemu-osui-runtime qemu-osui-gui qemu-osui-gui-fit osui-registry-check secrets-check strict-image-check tree-clean-check
# Roadmap step 4 guardrail: no provider secret built into any image.
secrets-check: $(OS_IMAGE) pack-initrd kernel-netlegacy
	@python3 scripts/check_no_secrets.py

# Strict default image: the Ring 0 network stack must not be linked in.
strict-image-check: $(OS_IMAGE) kernel-netlegacy pack-initrd
	@# Lot 47: the production initrd carries no proof / probe program; the test image does
	@for p in $(TEST_ONLY_PROGRAMS); do \
		if tar -tf $(INITRD_IMAGE) | grep -qx "./bin/$$p"; then echo "FAIL: test program $$p in the production initrd"; exit 1; fi; \
		tar -tf $(INITRD_TEST_IMAGE) | grep -qx "./bin/$$p" || { echo "FAIL: test image lost $$p"; exit 1; }; \
	done
	@tar -tf $(INITRD_IMAGE) | grep -qx './bin/shell' || { echo "FAIL: production initrd lost the shell"; exit 1; }
	@size $(OS_IMAGE) $(NETLEGACY_IMAGE)
	@if nm $(OS_IMAGE) | grep -E ' (net_tls_record_|net_tcp_|x509_|net_dhcp_|ne2k_llm_|net_wire_demux)' >/dev/null; then \
		echo "FAIL: Ring 0 network stack linked in the strict image"; exit 1; fi
	@if nm $(OS_IMAGE) | grep -E ' (ne2k_probe|kernel_ring0_boot_fat_mount)$$' >/dev/null; then \
		echo "FAIL: Ring 0 NIC probe or FAT boot mount linked in the strict image"; exit 1; fi
	@if nm $(OS_IMAGE) | grep -E ' (kernel_ring0_ata_identify|kernel_ring0_fat_pio_fallback)$$' >/dev/null; then \
		echo "FAIL: Ring 0 ATA IDENTIFY or FAT PIO fallback linked in the strict image"; exit 1; fi
	@nm $(NETLEGACY_IMAGE) | grep -q ' net_tls_record_' || { echo "FAIL: legacy image lost its stack"; exit 1; }
	@nm $(NETLEGACY_IMAGE) | grep -q ' ne2k_probe$$' || { echo "FAIL: legacy image lost ne2k_probe"; exit 1; }
	@if nm $(NETLEGACY_IMAGE) | grep -E ' kernel_ring0_boot_fat_mount$$' >/dev/null; then \
		echo "FAIL: legacy image links the Ring 0 boot FAT mount (US-001: Ring 3 atadriver on both images)"; exit 1; fi
	@nm $(NETLEGACY_IMAGE) | grep -q ' kernel_boot_journal_deferred$$' || { echo "FAIL: legacy image reads the boot journals in Ring 0"; exit 1; }
	@nm $(OS_IMAGE) | grep -q ' kernel_boot_journal_deferred$$' || { echo "FAIL: strict image reads the boot journals in Ring 0"; exit 1; }
	@if nm $(NETLEGACY_IMAGE) | grep -E ' (kernel_ring0_ata_identify|kernel_ring0_fat_pio_fallback)$$' >/dev/null; then \
		echo "FAIL: legacy image still links Ring 0 ATA IDENTIFY or FAT PIO fallback"; exit 1; fi
	@nm $(OS_IMAGE) | grep -q ' kernel_boot_storage$$' || { echo "FAIL: strict image lost kernel_boot_storage"; exit 1; }
	@nm $(OS_IMAGE) | grep -q ' kernel_nic_boot_probe$$' || { echo "FAIL: strict image lost kernel_nic_boot_probe"; exit 1; }
	@echo "OK production initrd without the $(words $(TEST_ONLY_PROGRAMS)) test programs (they ship in $(INITRD_TEST_IMAGE))"
	@echo "OK strict image without Ring 0 network stack; legacy image keeps only the Ring 0 NIC path; both images: boot FAT mount, overlay and journals by the Ring 3 atadriver, no ATA IDENTIFY or FAT PIO fallback"

# Lot 72: the generated fonts and glyph page tables agree with
# scripts/gen_bitmap_font.py (glyph count, page tables, no '?' glyphs).
font-check:
	@python3 scripts/gen_bitmap_font.py --check kernel/gfx_font_hd.h kernel/gfx_font8.h include/os_charset_pages.h
	@python3 scripts/gen_charset_tables.py --check
	@python3 scripts/gen_gif_anim_fixtures.py --check
.PHONY: font-check

# Lot 47 (US-120): /roadmap.txt agrees with the US master phase 9 table and
# with the prod-roadmap counts the QEMU production test expects.
roadmap-check:
	@python3 scripts/check_roadmap.py
.PHONY: roadmap-check

# Fail if a build or a test rewrote a tracked file, or left an untracked
# file, outside build/. Ignored products (build/, initrd tarball, logs)
# are not listed by git status.
tree-clean-check:
	@python3 scripts/check_tree_clean.py

osui-registry-check:
	@python3 scripts/extract_guest_commands.py --check

qemu-osui-runtime: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_osui_runtime.py

qemu-osui-gui: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_osui_gui.py
	@python3 tests/scripts/test_qemu_gui_esc_text.py
	@python3 tests/scripts/test_qemu_gui_shell_same.py
	@python3 tests/scripts/test_qemu_gui_term_window.py

qemu-gui-term-window: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_gui_term_window.py

.PHONY: qemu-gui-apps
# Lot 46 (PR A): every entry of the /net /disk /services /logs /ci
# /security /devtools /notes panels runs in QEMU (arguments, confirmations)
qemu-gui-panels: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_gui_panels.py

.PHONY: qemu-gui-panels
qemu-gui-apps: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_gui_apps.py

qemu-gui-tools: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_gui_tools.py

.PHONY: qemu-gui-tools
qemu-gui-ux5: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_gui_ux5.py

.PHONY: qemu-gui-ux5
qemu-gui-parity: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_gui_parity.py

.PHONY: qemu-gui-parity

# Lot 65 (US-G21): live P2P node driven from the /mesh panel.
qemu-gui-mesh: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_gui_mesh.py

.PHONY: qemu-gui-mesh

# Lot 67: guest fetch/http-get + /browser against a local HTTP/HTTPS server
# through QEMU slirp (offline). LOT67_REAL=1 adds https://example.com (manual).
qemu-lot67-web: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot67_web.py

.PHONY: qemu-lot67-web

# Lot 46 PR B (US-G16): editor Save As of 64 KiB, v4 overlay image (LBA 0-63
# + extension 4225-4352), byte exact on disk and after a cold reboot, FAT16
# volume untouched, 64 KiB + 1 refused.
qemu-gui-bigsave: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_gui_bigsave.py

.PHONY: qemu-gui-bigsave
qemu-gui-shell: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_gui_shell_same.py

qemu-gui-text-scale: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_gui_text_scale.py

.PHONY: qemu-gui-text-scale

qemu-gui-esc: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_gui_esc_text.py

# GTK + COM2 : le bureau suit la fenetre. Hors integration-qemu (besoin DISPLAY).
qemu-osui-gui-fit: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_gui_fit.py

# Les sept contrats restent inchangés ; l’ordonnanceur les exécute dans un pool borne
# sequentiel par defaut (evite la contention PS/2). QEMU_INTEGRATION_JOBS=2 pour diagnostic local.
integration-qemu: $(OS_IMAGE) pack-initrd disk
	@python3 tests/integration/run_qemu_contracts.py

# CI shards (two parallel jobs). The union is exactly integration-qemu:
# vfs-service alone (longest, ~8.5 min), every other contract in -rest.
# A new contract lands in -rest automatically (SKIP-based selection).
QEMU_VFS_SHARD := vfs-service
.PHONY: integration-qemu-vfs integration-qemu-rest
integration-qemu-vfs: $(OS_IMAGE) pack-initrd disk
	@QEMU_INTEGRATION_ONLY=$(QEMU_VFS_SHARD) python3 tests/integration/run_qemu_contracts.py

integration-qemu-rest: $(OS_IMAGE) pack-initrd disk
	@QEMU_INTEGRATION_SKIP=$(QEMU_VFS_SHARD) python3 tests/integration/run_qemu_contracts.py

# Affiche la liste exacte des contrats et leur ordre sans demarrer QEMU.
qemu-integration-plan: $(OS_IMAGE) pack-initrd disk
	@QEMU_INTEGRATION_DRY_RUN=1 python3 tests/integration/run_qemu_contracts.py

# Tests d'intégration réels GPT-2 : les poids locaux sous models/ sont requis.
.PHONY: gpt2-recovery gpt2-benchmark gpt2-tests
gpt2-recovery: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_gpt2_shell_recovery.py

gpt2-benchmark: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/benchmark_gpt2_kv_latency.py

gpt2-tests: gpt2-recovery gpt2-benchmark
	@echo "=== Vérifications GPT-2 QEMU terminées ==="

# Gate CI local : image + tests unitaires + smoke QEMU
ci: all test-all qemu-smoke qemu-ne2k-tls-multipair
	@echo "=== CI locale OK (build + tests + smokes QEMU locaux) ==="

# OS-UI guest C. Hors integration-qemu. Python produit retire (OS-UI-3).
.PHONY: osui-smoke osui-docker
osui-smoke: osui-registry-check
	@python3 tests/scripts/test_python_facade_removed.py
	@echo "=== OS-UI smoke hote OK (registre + facade Python absente + bureau VBE) ==="

osui-docker:
	@command -v docker >/dev/null 2>&1 || { \
		echo "ERROR: 'docker' introuvable. Installez Docker pour construire l'image."; \
		echo "       La fumee guest reste : make qemu-osui-runtime"; \
		exit 1; \
	}
	docker build -t mohhdy-os .
	@echo "Image mohhdy-os prete (boot QEMU Multiboot, pas un serveur HTTP)."
	@echo "Lancer : docker run --rm -it mohhdy-os"

# Cible pour afficher l'aide
help:
	@echo "=== MOHHDY v7 - Cibles de compilation ==="
	@echo ""
	@echo "Cibles principales:"
	@echo "  deps         - Installe les paquets hôte (scripts/bootstrap-dev.sh)"
	@echo "  all          - Compile le système complet (noyau + initrd + disque overlay)"
	@echo "  kernel-only  - Compile seulement le noyau"
	@echo "  run          - Compile et exécute avec QEMU (mode texte)"
	@echo "  run-gui      - Bureau graphique QEMU GTK (VBE suit la fenetre, tapez gui)"
	@echo "  iso          - Image GRUB Multiboot (grub-pc-bin + xorriso)"
	@echo ""
	@echo "Cibles de développement:"
	@echo "  test-build   - Compile sans exécuter"
	@echo "  user-program - Compile seulement les programmes utilisateur"
	@echo "  info-initrd  - Affiche le contenu de l'initrd"
	@echo "  info-user    - Affiche les infos des programmes utilisateur"
	@echo ""
	@echo "Cibles de tests (NOUVEAU):"
	@echo "  test-setup      - Configure l'environnement de test"
	@echo "  test-quick      - Tests rapides (< 1 min, pour développement)"
	@echo "  test-kernel     - Tests des modules kernel uniquement"
	@echo "  test-userspace  - Tests des modules userspace uniquement"  
	@echo "  test-all        - Suite complète de tests (< 5 min)"
	@echo "  qemu-smoke      - Boots QEMU : overlay, extras, persist, spawn, exec"
	@echo "  integration-qemu - Sept contrats QEMU sequentiels par defaut (QEMU_INTEGRATION_JOBS=N pour diagnostic)"
	@echo "  integration-qemu-vfs / integration-qemu-rest - Les deux shards CI (union = integration-qemu)"
	@echo "  qemu-integration-plan - Affiche les sept contrats sans demarrer QEMU"
	@echo "  qemu-irq0-preemption - Prouve la reprise du shell après spawn spin"
	@echo "  qemu-ai-provider - Vérifie le stub OpenAI/réseau explicite"
	@echo "  qemu-ne2k-acquire - Exerce DHCP, DNS, ARP, SYN/SYN-ACK et ClientHello via NIC QEMU"
	@echo "  qemu-ne2k-tls-http - TLS authentifie local puis HTTP 200 JSON sur pair QEMU"
	@echo "  qemu-ne2k-tls-sse - TLS authentifie local puis flux SSE chunked sur pair QEMU"
	@echo "  qemu-ne2k-tls-close - close_notify TLS distant et réponse authentifiée sur pair QEMU"
	@echo "  qemu-ne2k-tls-next - Second tour LLM sur la meme session TLS via ai-next"
	@echo "  qemu-ne2k-tls-multipair - Deux liens NE2000/TLS locaux séquentiels, MAC et journaux séparés"
	@echo "  qemu-ps2-dual - Garde 2: deux QEMU TCG simultanés + injection PS/2 (hors integration-qemu)"
	@echo "  qemu-ne2k-shared-topology - Tranche 2: hub Ethernet 127.0.0.1 + 2 guests NE2000 (hors ci)"
	@echo "  qemu-ne2k-tls-multi-guest - Suite tranche 2: TLS_COMPLETE x2 sur hub partage (hors ci)"
	@echo "  qemu-ne2k-guest-app-traffic - Suite tranche 2: ARP croise + SYN peer.local (hors ci)"
	@echo "  qemu-ne2k-guest-tls-peer - Suite: B LISTEN + SYN-ACK guest (hors ci)"
	@echo "  qemu-ne2k-guest-tls-chat - Suite: ACK final + ClientHello TLS peer (hors ci)"
	@echo "  qemu-ne2k-guest-tls-server - Suite: role serveur TLS B + Finished (hors ci)"
	@echo "  qemu-ipc-foundation - Vérifie l’IPC entre tâches Ring 3"
	@echo "  qemu-vfs-service - Vérifie une lecture via le médiateur VFS Ring 3"
	@echo "  qemu-net-worker  - Tranche 5: gate net-driver sur syscalls NE2000/socket/peer"
	@echo "  qemu-ai-worker   - Inventaire 4: GPT-2 FP32 dans le worker Ring 3 aiworker (fixture synthetique)"
	@echo "  qemu-ai-gguf     - Inventaire 4: pas GGUF 109/110 dans le worker Ring 3 aiworker (GGUF synthetique)"
	@echo "  qemu-gpt2-sentences - Phrase lisible sur le GGUF reel Q3_K_M (hors CI, hors latence)"
	@echo "  qemu-keyboard-case  - Maj et Verr Maj dans les deux sens (hors CI)"
	@echo "  qemu-net-wire    - Tranche 5 slice 3: TCP sur le fil via le worker (pair echo local)"
	@echo "  gguf-benchmark  - Mesure répétée du premier token et de ai-continue GGUF sous QEMU"
	@echo "  gguf-benchmark-check - Vérifie le protocole de synthèse sans démarrer QEMU"
	@echo "  gguf-kvm-benchmark - Latence GGUF sous QEMU KVM Multiboot (skip si /dev/kvm absent)"
	@echo "  gguf-kvm-benchmark-check - Protocole KVM + probe /dev/kvm sans génération"
	@echo "  gui-captures    - Screendumps QEMU GTK (DISPLAY=:1, artefacts PNG)"
	@echo "  gui-record      - Video courte QEMU GTK (ffmpeg x11grab)"
	@echo "  disk            - Cree build/overlay.img (IDE, 32 Kio) si absent"
	@echo "  gpt2-recovery   - Modèle requis : réponse GPT-2 puis reprise shell (rc)"
	@echo "  gpt2-benchmark  - Modèle requis : mesure de latence QEMU SSE2"
	@echo "  gpt2-tests      - Modèle requis : recovery + benchmark GPT-2"
	@echo "  qemu-osui-runtime - Contrat QEMU OS-UI Ring 3 (chat, origin, MCP, FS, scene VGA ; hors integration-qemu)"
	@echo "  qemu-osui-gui   - Fumee QEMU : gui, screendump VBE, tablet click dock, console (hors integration-qemu)"
	@echo "  qemu-gui-apps   - Fumee QEMU : explorateur + editeur du bureau, cat dans le terminal"
	@echo "  qemu-gui-ux5    - Fumee QEMU UX5 : parite GUI (editeur dynamique, visionneuse pixels, outils)"
	@echo "  qemu-gui-parity - Fumee QEMU UX5 : panneaux GUI des familles de commandes terminal"
	@echo "  qemu-gui-tools  - Fumee QEMU : gestionnaire des taches, parametres, P2P, PM, visionneuse, chat"
	@echo "  qemu-osui-gui-fit - GTK : VBE suit la fenetre (DISPLAY, hors integration-qemu)"
	@echo "  osui-registry-check - Verifie JSON/header vs userspace/shell.c"
	@echo "  ci              - make all + test-all + smokes QEMU locaux (gate PR)"
	@echo "  osui-smoke      - Registre guest + facade Python absente + bureau VBE (hors QEMU)"
	@echo "  osui-docker     - Construit l'image Docker mohhdy-os (boot QEMU Multiboot, hors ci)"
	@echo "  test-performance - Benchmarks et tests de performance"
	@echo "  test-valgrind   - Tests avec détection fuites mémoire"
	@echo "  pre-commit-tests - Tests rapides avant commit"
	@echo "  ci-tests        - Tests pour intégration continue"
	@echo "  test-clean      - Nettoie les fichiers de test"
	@echo ""
	@echo "Cibles de maintenance:"
	@echo "  clean        - Nettoie les fichiers générés"
	@echo "  distclean    - Nettoie tout (y compris sauvegardes)"
	@echo "  help         - Affiche cette aide"
	@echo ""
	@echo "Usage recommandé pour développeurs:"
	@echo "  make deps                 # Paquets Debian/Ubuntu (CI)"
	@echo "  make check-build-deps     # nasm, gcc -m32, qemu-system-i386"
	@echo "  make clean && make all    # Compilation complète"
	@echo "  make ci                   # Gate PR : all + test-all + qemu-smoke"
	@echo "  make run                  # Session QEMU curses"
	@echo ""
	@echo "Tests de non-régression:"
	@echo "  make test-setup           # Configuration initiale (une fois)"
	@echo "  make test-quick           # Tests pendant développement"
	@echo "  make test-all             # 497 tests de non-régression avant push"

.PHONY: all kernel-only run run-gui run-qemu-gtk test-build info-initrd info-user user-program userspace-all clean distclean help pack-initrd test-setup test-quick test-kernel test-userspace test-all coverage test-performance test-valgrind test-clean pre-commit-tests ci-tests qemu-smoke qemu-ne2k-acquire qemu-ne2k-tls-http qemu-ne2k-tls-sse qemu-ne2k-tls-close qemu-ne2k-tls-next qemu-ne2k-tls-multipair gpt2-recovery gpt2-benchmark gpt2-tests qemu-gguf-smoke gguf-benchmark gguf-benchmark-check gguf-kvm-benchmark gguf-kvm-benchmark-check ci deps disk gui-captures gui-record


.PHONY: qemu-gui-windows
qemu-gui-windows: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_gui_windows.py

.PHONY: qemu-gui-term-resize
qemu-gui-term-resize: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_gui_term_resize.py

.PHONY: qemu-line-edit
qemu-line-edit: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_line_edit.py

# One command local GPT-2 chat: release assets, image, GGUF disk, QEMU GTK.
.PHONY: run-gpt2
run-gpt2:
	@scripts/run_gpt2.sh

gguf-disk:
	@python3 scripts/make_gguf_fat16_image.py --model $(GPT2_GGUF_DEPLOY_MODEL) --image $(GGUF_DISK_IMAGE)

fat32-secondary-disk:
	@python3 scripts/make_fat32_secondary_image.py --image $(FAT32_SECONDARY_IMAGE)

.PHONY: qemu-gguf-smoke qemu-gpt2-sentences qemu-keyboard-case gguf-benchmark gguf-kvm-benchmark gguf-kvm-benchmark-check
qemu-ne2k-acquire: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_ne2k_llm_acquire.py

# Roadmap step 4: OS-UI chat answered by the local QEMU peer via networker.
qemu-osui-peer: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/qemu_ne2k_tls12_server.py
	@python3 tests/scripts/test_qemu_osui_peer.py

# Roadmap step 5: OS-UI local API over HTTP via networker (host HTTP client).
qemu-collab: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_collab.py

qemu-p2p: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_p2p.py

# US-063/US-069: four guests, two-relay path, crash of a relay, reboot and rejoin.
qemu-p2p-mesh: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_p2p_mesh.py

# Lot 48 phase 5: US-070 fence on reconnect, US-068/073 adaptive window
# under delay/drop, US-075 automatic alerts, US-069 crash/reboot cycles.
qemu-p2p-phase5: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_p2p_phase5.py

# Lot 49: GUI usability fixes (explorer = shell tree, instant maximize).
qemu-gui-lot49: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_gui_lot49.py

qemu-platform: $(OS_IMAGE) pack-initrd
	@python3 tests/integration/test_qemu_platform.py

qemu-osui-web: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_osui_web.py

qemu-ne2k-tls-http: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/qemu_ne2k_tls12_server.py
	@python3 tests/scripts/test_qemu_ne2k_tls_http.py

# Tranche 5 pile: same TLS/HTTP contract, stack run by the Ring 3 networker.
qemu-net-tls-worker: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/qemu_ne2k_tls12_server.py
	@python3 tests/scripts/test_qemu_net_tls_worker.py

# Strict network build: TLS/HTTP and TCP sockets through networker only;
# without the worker every network syscall is refused (no Ring 0 fallback).
qemu-net-no-ring0: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/qemu_ne2k_tls12_server.py
	@python3 tests/scripts/test_qemu_net_no_ring0.py

# US-001: PCI enumeration by the Ring 3 pcidriver (IOPB grant, rogue #GP,
# supervised respawn after kill, IPC rescan).
qemu-pci-driver: $(OS_IMAGE) pack-initrd
	@python3 tests/integration/test_qemu_pci_driver.py

# Lot 5 (US-001): PS/2 keyboard and COM1 by Ring 3 drivers (IOPB grants,
# typing through ps2driver, log through serialdriver, rogue #GP, kill and
# supervised respawn of both).
qemu-input-drivers: $(OS_IMAGE) pack-initrd
	@python3 tests/integration/test_qemu_input_drivers.py

# Lot 8 (US-076): ARMv7-A kernel core (QEMU -M virt, cortex-a15). Needs
# gcc-arm-none-eabi and qemu-system-arm; portable kernel/ipc.c and
# kernel/sha256.c are compiled unchanged.
ARM_CC ?= arm-none-eabi-gcc
ARM_CFLAGS = -mcpu=cortex-a15 -marm -mfloat-abi=soft -ffreestanding -fno-builtin \
	-fno-tree-loop-distribute-patterns -nostdlib -O2 -Wall -Wextra -std=c99 \
	-Iarch/arm -Ikernel -Iinclude
ARM_DIR = build/arm
ARM_IMAGE = $(ARM_DIR)/mohhdy-arm.elf
ARM_OBJS = $(ARM_DIR)/boot.o $(ARM_DIR)/arm_kernel.o $(ARM_DIR)/arm_mmu.o \
	$(ARM_DIR)/ipc.o $(ARM_DIR)/sha256.o $(ARM_DIR)/user_tasks.o \
	$(ARM_DIR)/arm_portable.o $(ARM_DIR)/aes_gcm.o $(ARM_DIR)/edid.o \
	$(ARM_DIR)/p2p_flow.o $(ARM_DIR)/p2p_pace.o $(ARM_DIR)/p2p_rtx.o $(ARM_DIR)/p2p_bwe.o \
	$(ARM_DIR)/wf_aead.o $(ARM_DIR)/p2p_trend.o \
	$(ARM_DIR)/wf_regdom.o $(ARM_DIR)/wf_idna.o $(ARM_DIR)/osui_frame.o $(ARM_DIR)/plat_form.o $(ARM_DIR)/p2p_shape.o

$(ARM_DIR)/%.o: arch/arm/%.S
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -c $< -o $@
$(ARM_DIR)/%.o: arch/arm/%.c arch/arm/arm_mmu.h include/os_syscalls.h
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -c $< -o $@
$(ARM_DIR)/ipc.o: kernel/ipc.c kernel/ipc.h include/os_syscalls.h
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -c $< -o $@
$(ARM_DIR)/sha256.o: kernel/sha256.c kernel/sha256.h
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -c $< -o $@
# Lot 69 (US-076): more portable sources compiled unchanged
$(ARM_DIR)/arm_portable.o: arch/arm/arm_portable.c arch/arm/arm_portable.h kernel/aes_gcm.h kernel/edid.h userspace/p2p_flow.h userspace/p2p_rtx.h userspace/p2p_bwe.h include/os_charset.h include/os_charset_pages.h userspace/wf_aead.h userspace/p2p_trend.h userspace/wf_regdom.h userspace/osui_frame.h userspace/plat_form.h userspace/p2p_shape.h
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -Iuserspace -c $< -o $@
$(ARM_DIR)/aes_gcm.o: kernel/aes_gcm.c kernel/aes_gcm.h
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -c $< -o $@
$(ARM_DIR)/edid.o: kernel/edid.c kernel/edid.h
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -c $< -o $@
$(ARM_DIR)/p2p_flow.o: userspace/p2p_flow.c userspace/p2p_flow.h userspace/p2p_pace.h
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -Iuserspace -c $< -o $@
$(ARM_DIR)/p2p_rtx.o: userspace/p2p_rtx.c userspace/p2p_rtx.h
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -Iuserspace -c $< -o $@
# Lot 72 (US-076): the TLS AEAD ciphers, compiled unchanged
$(ARM_DIR)/wf_aead.o: userspace/wf_aead.c userspace/wf_aead.h
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -Iuserspace -c $< -o $@
$(ARM_DIR)/p2p_bwe.o: userspace/p2p_bwe.c userspace/p2p_bwe.h
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -Iuserspace -c $< -o $@
$(ARM_DIR)/p2p_pace.o: userspace/p2p_pace.c userspace/p2p_pace.h
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -Iuserspace -c $< -o $@
# Lot 87 (US-076): the delay-gradient detector, compiled unchanged
$(ARM_DIR)/p2p_trend.o: userspace/p2p_trend.c userspace/p2p_trend.h
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -Iuserspace -c $< -o $@
# Lot 88 (US-076): registrable domains, the frame pacer and the safe TV
# scale, compiled unchanged
$(ARM_DIR)/wf_regdom.o: userspace/wf_regdom.c userspace/wf_regdom.h userspace/wf_idna.h
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -Iuserspace -c $< -o $@
$(ARM_DIR)/wf_idna.o: userspace/wf_idna.c userspace/wf_idna.h
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -Iuserspace -c $< -o $@
$(ARM_DIR)/osui_frame.o: userspace/osui_frame.c userspace/osui_frame.h
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -Iuserspace -c $< -o $@
$(ARM_DIR)/plat_form.o: userspace/plat_form.c userspace/plat_form.h include/os_ui_scale.h include/os_syscalls.h
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -Iuserspace -c $< -o $@
# Lot 88 (US-068/US-073): the fair shaping queue, compiled unchanged
$(ARM_DIR)/p2p_shape.o: userspace/p2p_shape.c userspace/p2p_shape.h
	@mkdir -p $(ARM_DIR)
	$(ARM_CC) $(ARM_CFLAGS) -Iuserspace -c $< -o $@
$(ARM_IMAGE): $(ARM_OBJS) arch/arm/arm.ld
	$(ARM_CC) $(ARM_CFLAGS) -T arch/arm/arm.ld -o $@ $(ARM_OBJS) -lgcc

.PHONY: arm-kernel qemu-arm-boot
arm-kernel: $(ARM_IMAGE)

qemu-arm-boot: $(ARM_IMAGE)
	@python3 tests/integration/test_qemu_arm_boot.py

# Lot 8 (US-001): UHCI USB tablet driver in Ring 3 (claim, kernel-checked
# TDs with a refused bounds probe, QMP tablet reports, rogue refused, kill:
# controller stopped by the kernel, supervised respawn re-enumerates).
qemu-usb-driver: $(OS_IMAGE) pack-initrd
	@python3 tests/integration/test_qemu_usb_driver.py

# Guest TCP/TLS loss recovery: the controlled peer drops the first
# ClientHello and Certificate and duplicates ServerKeyExchange.
qemu-net-loss-recovery: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/qemu_ne2k_tls12_server.py
	@python3 tests/scripts/test_qemu_net_loss_recovery.py

# Strict network build without NE2000: networker serves the sockets
# loopback-only from its Ring 3 registry; LLM/peer answered from Ring 3.
qemu-net-loopback-worker: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_net_loopback_worker.py

# Guest-to-guest TLS 1.2 + encrypted METIER chat through networker on the
# default strict kernel (two QEMU guests on the shared Ethernet hub).
qemu-net-peer-tls-worker: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_net_peer_tls_worker.py

qemu-ne2k-tls-sse: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/qemu_ne2k_tls12_server.py
	@python3 tests/scripts/test_qemu_ne2k_tls_sse.py

qemu-ne2k-tls-close: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/qemu_ne2k_tls12_server.py
	@python3 tests/scripts/test_qemu_ne2k_tls_sse.py --peer-close

qemu-ne2k-tls-next: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/qemu_ne2k_tls12_server.py
	@python3 tests/scripts/test_qemu_ne2k_tls_next.py

qemu-gguf-smoke: $(OS_IMAGE) pack-initrd gguf-disk
	@OVERLAY_DISK="$(abspath $(GGUF_DISK_IMAGE))" python3 tests/scripts/ci_qemu_gguf_local_smoke.py

qemu-gpt2-sentences: $(OS_IMAGE) pack-initrd gguf-disk
	@OVERLAY_DISK="$(abspath $(GGUF_DISK_IMAGE))" python3 tests/scripts/test_gpt2_sentences.py

qemu-keyboard-case: $(OS_IMAGE) pack-initrd
	@python3 tests/scripts/test_qemu_keyboard_case.py

gguf-benchmark: $(OS_IMAGE) pack-initrd gguf-disk
	@OVERLAY_DISK="$(abspath $(GGUF_DISK_IMAGE))" python3 tests/scripts/benchmark_qemu_gguf_latency.py

gguf-benchmark-check:
	@python3 tests/scripts/test_benchmark_qemu_gguf_latency.py

gguf-kvm-benchmark:
	@# Pas de dependance dure au noyau : skip CI si /dev/kvm ou artefacts absents.
	@# Campagne complete : make all && make gguf-disk && make gguf-kvm-benchmark
	@if [ -f "$(GPT2_GGUF_DEPLOY_MODEL)" ] && [ ! -f "$(GGUF_DISK_IMAGE)" ]; then \
		$(MAKE) -s gguf-disk; \
	fi
	@OVERLAY_DISK="$(abspath $(GGUF_DISK_IMAGE))" python3 tests/scripts/benchmark_qemu_gguf_kvm_latency.py

gguf-kvm-benchmark-check:
	@python3 tests/scripts/test_benchmark_qemu_gguf_kvm_latency.py

.PHONY: qemu-gui-lot69-windows
qemu-gui-lot69-windows: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_gui_lot69_windows.py

.PHONY: qemu-lot71
qemu-lot71: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot71.py

.PHONY: qemu-lot72
qemu-lot72: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot72.py

.PHONY: qemu-lot73
qemu-lot73: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot73.py

.PHONY: qemu-lot74
qemu-lot74: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot74.py

.PHONY: qemu-lot75
qemu-lot75: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot75.py

.PHONY: qemu-lot77
qemu-lot77: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot77.py

.PHONY: qemu-lot78
qemu-lot78: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot78.py

.PHONY: qemu-lot79
qemu-lot79: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot79.py

.PHONY: qemu-lot80
qemu-lot80: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot80.py

.PHONY: qemu-lot81
qemu-lot81: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot81.py

.PHONY: qemu-lot82
qemu-lot82: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot82.py

.PHONY: qemu-lot83
qemu-lot83: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot83.py

.PHONY: qemu-lot84
qemu-lot84: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot84.py

.PHONY: qemu-lot85
qemu-lot85: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot85.py

.PHONY: qemu-lot86
qemu-lot86: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot86.py

.PHONY: qemu-lot87
qemu-lot87: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot87.py

.PHONY: qemu-lot88
qemu-lot88: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot88.py

# the two boots of qemu-lot88 alone (one CI job each, under 15 min)
.PHONY: qemu-lot88-desk qemu-lot88-tv
qemu-lot88-desk: $(OS_IMAGE) pack-initrd disk
	@LOT88_PART=desk python3 tests/scripts/test_qemu_lot88.py

qemu-lot88-tv: $(OS_IMAGE) pack-initrd disk
	@LOT88_PART=tv python3 tests/scripts/test_qemu_lot88.py

# Lot 89: autofill dates, @scope lists, calc()/var() lengths, idle paint cost
.PHONY: qemu-lot89
qemu-lot89: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot89.py

.PHONY: qemu-lot90
qemu-lot90: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot90.py

.PHONY: qemu-lot91
qemu-lot91: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot91.py

.PHONY: qemu-lot92
qemu-lot92: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot92.py

.PHONY: qemu-lot93
qemu-lot93: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot93.py

.PHONY: qemu-lot94
qemu-lot94: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot94.py

.PHONY: qemu-lot95
qemu-lot95: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot95.py

.PHONY: qemu-lot96
qemu-lot96: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot96.py

.PHONY: qemu-lot97
qemu-lot97: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot97.py

.PHONY: qemu-lot98
qemu-lot98: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot98.py

# Lot 99: hsl() painted with hue units, the generated keyframes composed,
# animation-timeline: none (tests/scripts/test_qemu_lot99.py)
.PHONY: qemu-lot99
qemu-lot99: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot99.py

# Lot 100: hwb(), color-mix(), names and alpha painted by the reader,
# colour keyframes and @starting-style transitions
# (tests/scripts/test_qemu_lot100.py)
.PHONY: qemu-lot100
qemu-lot100: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot100.py

# Lot 101: lab(), oklch() and color() painted by the reader, currentcolor
# in color-mix(), a keyframes colour on the named scroll timeline of the
# root (tests/scripts/test_qemu_lot101.py)
.PHONY: qemu-lot101
qemu-lot101: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot101.py

# Lot 102: none components carried in color-mix(), scroll() and
# animation-range, a named timeline hidden by timeline-scope, view()
# (active since Lot 104) (tests/scripts/test_qemu_lot102.py)
.PHONY: qemu-lot102
qemu-lot102: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot102.py

# Lot 103: gamut-mapped colours, color-mix() in oklch, lch and hsl with a
# hue method and missing components, a keyframes colour from a mapped
# display-p3 green (tests/scripts/test_qemu_lot103.py)
.PHONY: qemu-lot103
qemu-lot103: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot103.py

# Lot 104: view timelines fed by the layout geometry: view(), a named view
# timeline with insets, entry/exit/contain/cover ranges and px offsets
# (tests/scripts/test_qemu_lot104.py)
.PHONY: qemu-lot104
qemu-lot104: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot104.py

# Lot 105: box scrollers as scroll and view timeline sources, the GUI
# scroll position (web-css scroll gui, web-scroll, web-bscroll)
# (tests/scripts/test_qemu_lot105.py)
.PHONY: qemu-lot105
qemu-lot105: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot105.py

# Lot 106: the body as a view timeline subject (its own geometry
# record), html's view timeline inactive, keyframes colours in Oklab
# unless both are legacy (tests/scripts/test_qemu_lot106.py)
.PHONY: qemu-lot106
qemu-lot106: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot106.py

# Lot 107: relative heights and max-height on box scrollers, view()
# insets from the root's scroll-padding, the body's own style, legacy
# interpolation past the end (tests/scripts/test_qemu_lot107.py)
.PHONY: qemu-lot107
qemu-lot107: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot107.py

# Lot 108: box scrollers along x (overflow-x with width and max-width,
# the horizontal bar and web-bscroll on it), min-height, scroll timelines
# on the inline axis, relative colours (tests/scripts/test_qemu_lot108.py)
.PHONY: qemu-lot108
qemu-lot108: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot108.py

# Lot 109: box scrollers sized in ex / lh and a percentage inside clamp()
# (resolved by the engine against a box scroller parent), relative lab(),
# lch(), hwb() and color(), unclamped origins (tests/scripts/test_qemu_lot109.py)
.PHONY: qemu-lot109
qemu-lot109: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot109.py

# Lot 110: the body as a box scroller of its own (html overflow hidden),
# a body height in % of html's, read by scroll(nearest), a named timeline
# and view(); opacity animated and transitioned (tests/scripts/test_qemu_lot110.py)
.PHONY: qemu-lot110
qemu-lot110: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot110.py

# Lot 111: the Lot 110 page with html's height max(20lh, min(10%, 40px))
# (lh against html's line-height, a nested mixed min()), opacity from
# calc(), var() and revert-layer in the report, a relative colour with a
# missing origin component (tests/scripts/test_qemu_lot111.py)
.PHONY: qemu-lot111
qemu-lot111: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot111.py

# Lot 112: line-height passed to the engine (20 px lines, 2rlh), the body's
# range from it, line-height unset by var(), revert-layer, var() in opacity
# keyframes (tests/scripts/test_qemu_lot112.py)
.PHONY: qemu-lot112
qemu-lot112: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot112.py

# Lot 113 (US-031): the JavaScript subset, page script pass and js REPL
.PHONY: qemu-lot113
qemu-lot113: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot113.py

.PHONY: qemu-lot114
qemu-lot114: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot114.py

# Lot 115 (US-031): layout values of the page scripts from the renderer
.PHONY: qemu-lot115
qemu-lot115: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot115.py

# Lot 116: line-height as the engine reads it (a number inherited as a
# number, px with hundredths, past 40 px), cap and rcap, a five-argument
# max() height, var() unset on a height (tests/scripts/test_qemu_lot116.py)
.PHONY: qemu-lot116
qemu-lot116: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot116.py

# Lot 117: font-relative lengths in the engine (em of the element's font,
# rem, ex, ch, cap, ic, lh, rlh), font sizes in hundredths, the clamp's
# carried sum, read with web-inspect (tests/scripts/test_qemu_lot117.py)
.PHONY: qemu-lot117
qemu-lot117: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot117.py

# Lot 118: CSS Values 4 math in thousandths (the functions, constants,
# scientific notation), viewport units, math in numbers, angles and colors,
# hwb(), @property, read with web-inspect (tests/scripts/test_qemu_lot118.py)
.PHONY: qemu-lot118
qemu-lot118: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot118.py

# Lot 119: container queries (@container, container-type, container-name,
# container), the container units cqw/cqh/cqi/cqb/cqmin/cqmax and relative
# colors, read with web-inspect (tests/scripts/test_qemu_lot119.py)
.PHONY: qemu-lot119
qemu-lot119: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot119.py

# Lot 120: the root box and the initial containing block (percentage
# heights of html, absolute boxes, the canvas background), container style
# queries and the hue-only angles, read with web-inspect
# (tests/scripts/test_qemu_lot120.py)
.PHONY: qemu-lot120
qemu-lot120: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot120.py

# Lot 121: flex items (the flex shorthand, flex-flow, the automatic minimum
# of column items, columns on the flex algorithm) and the style sheet's
# custom properties handed to the engine, read with web-inspect
# (tests/scripts/test_qemu_lot121.py)
.PHONY: qemu-lot121
qemu-lot121: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot121.py

# Lot 122: row flex items (content bases, default shrink, automatic minimum
# of row items), read with web-inspect (tests/scripts/test_qemu_lot122.py)
.PHONY: qemu-lot122
qemu-lot122: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot122.py

# Lot 123: plain flex rows on the flex algorithm (content bases, shrink,
# default stretch), read with web-inspect (tests/scripts/test_qemu_lot123.py)
.PHONY: qemu-lot123
qemu-lot123: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot123.py

# Lot 124: align-content normal stretches flex lines, wrap-reverse items,
# place-* normal, read with web-inspect (tests/scripts/test_qemu_lot124.py)
.PHONY: qemu-lot124
qemu-lot124: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot124.py

# Lot 125: true alignment of overflowing flex items and lines, start / end
# apart from flex-start / flex-end, stretched grid rows, read with
# web-inspect (tests/scripts/test_qemu_lot125.py)
.PHONY: qemu-lot125
qemu-lot125: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot125.py

# Lot 126: safe / unsafe alignment, true alignment of flex lines and grid
# tracks, grid items stretched by default, read with web-inspect
# (tests/scripts/test_qemu_lot126.py)
.PHONY: qemu-lot126
qemu-lot126: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot126.py

# Lot 127: self-start / self-end, left / right, fit-content width of column
# flex items and grid items, read with web-inspect
# (tests/scripts/test_qemu_lot127.py)
.PHONY: qemu-lot127
qemu-lot127: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot127.py

# Lot 128: fractional flex-grow, flex-shrink and flex factors, factors
# summing below 1, read with web-inspect (tests/scripts/test_qemu_lot128.py)
.PHONY: qemu-lot128
qemu-lot128: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot128.py

# Lot 129: the CSS-wide keywords inherit, initial, unset and revert on the
# layout properties, read with web-inspect (tests/scripts/test_qemu_lot129.py)
.PHONY: qemu-lot129
qemu-lot129: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot129.py

# Lot 130: a style pass restarts from the full initial style (nested container
# queries settling), and an img with padding wider than itself, read with
# web-inspect (tests/scripts/test_qemu_lot130.py)
.PHONY: qemu-lot130
qemu-lot130: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot130.py

# Lot 139: CSS-wide keywords on typography, read with
# web-inspect (tests/scripts/test_qemu_lot139.py)
.PHONY: qemu-lot139
qemu-lot139: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot139.py

# Lot 140: CSS-wide keywords on position and z-index, read with
# web-inspect (tests/scripts/test_qemu_lot140.py)
.PHONY: qemu-lot140
qemu-lot140: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot140.py

# Lot 150: nested tables laid out after the outer table (web-inspect),
# MutationObserver, typed arrays, TextEncoder, Intl and crypto in a page
# script and in the js REPL (tests/scripts/test_qemu_lot150.py)
.PHONY: qemu-lot150
qemu-lot150: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot150.py

# Lot 151: the outer table ends at a nested table (web-inspect), streams,
# Blob.stream, Response.formData, SubtleCrypto and Intl time zones in a
# page script and in the js REPL, and the editor window chrome at 2x
# (tests/scripts/test_qemu_lot151.py)
.PHONY: qemu-lot151
qemu-lot151: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot151.py

# Lot 152: the Intl zone rule history, generic zone names and public-key
# SubtleCrypto in a page script and in the js REPL, and the editor window
# minimized and restored from the dock at 2x (tests/scripts/test_qemu_lot152.py)
.PHONY: qemu-lot152
qemu-lot152: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot152.py

# Lot 155: relay ring (3 MiB chunked upload under 60 s, 240 KiB
# download), shell and GUI additions at 2x (tests/scripts/test_qemu_lot155.py)
# Lot 156: 200 000 distinct property names in a page with a bounded
# intern table (atom collection), every window type through the shared
# chrome at 2x with minimize / dock restore (tests/scripts/test_qemu_lot156.py)
.PHONY: qemu-lot156
qemu-lot156: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot156.py

# Lot 158: streaming kernel pipes between spawned Ring 3 ELF stages,
# POSIX redirections, data/dev tools, reader fix and 1x/2x shared chrome
.PHONY: qemu-lot158
qemu-lot158: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot158.py

# Lot 157: spawned Ring 3 ELF programs in shell pipelines and awk (piped
# standard input, captured output) and the coreutils paste, fold, nl, uniq
# and tac (tests/scripts/test_qemu_lot157.py)
.PHONY: qemu-lot157
qemu-lot157: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot157.py

.PHONY: qemu-lot155
qemu-lot155: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot155.py

# Lot 153: stream bodies, CompressionStream with the server, iterator
# helpers, transfer and abort in a page script; gzip in the shell and the
# file explorer [Zip], with the shared chrome at 2x
# (tests/scripts/test_qemu_lot153.py)
# Lot 154: GC inside runs (100 000-piece concat, DecompressionStream
# chain), chunked streamed fetch uploads, archive metadata, 2x GUI
# (tests/scripts/test_qemu_lot154.py)
.PHONY: qemu-lot154
qemu-lot154: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot154.py

.PHONY: qemu-lot153
qemu-lot153: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot153.py

# Lot 149: CSS-wide keywords on text-align-last, text-justify,
# list-style-position, text-wrap and line-clamp, plus the
# list-style-type root default, read with web-inspect
# (tests/scripts/test_qemu_lot149.py)
.PHONY: qemu-lot149
qemu-lot149: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot149.py

# Lot 148: CSS-wide keywords on word-break, tab-size,
# list-style-type, font-variant and overflow-wrap, read with
# web-inspect (tests/scripts/test_qemu_lot148.py)
.PHONY: qemu-lot148
qemu-lot148: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot148.py

# Lot 147: CSS-wide keywords on logical padding/margin, per-side
# border, and @media re-eval, read with web-inspect
# (tests/scripts/test_qemu_lot147.py)
.PHONY: qemu-lot147
qemu-lot147: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot147.py

# Lot 146: CSS-wide keywords on per-side padding/margin, user-select,
# text-overflow and hyphens, read with web-inspect
# (tests/scripts/test_qemu_lot146.py)
.PHONY: qemu-lot146
qemu-lot146: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot146.py

# Lot 145: CSS-wide keywords on valign, pointer-events, overflow-x/y, read with
# web-inspect (tests/scripts/test_qemu_lot145.py)
.PHONY: qemu-lot145
qemu-lot145: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot145.py

# Lot 144: CSS-wide keywords on text-transform, read with
# web-inspect (tests/scripts/test_qemu_lot144.py)
.PHONY: qemu-lot144
qemu-lot144: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot144.py

# Lot 143: CSS-wide keywords on overflow, read with
# web-inspect (tests/scripts/test_qemu_lot143.py)
.PHONY: qemu-lot143
qemu-lot143: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot143.py

# Lot 142: CSS-wide keywords on clear, read with
# web-inspect (tests/scripts/test_qemu_lot142.py)
.PHONY: qemu-lot142
qemu-lot142: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot142.py

# Lot 141: CSS-wide keywords on word-spacing and text-indent, read with
# web-inspect (tests/scripts/test_qemu_lot141.py)
.PHONY: qemu-lot141
qemu-lot141: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot141.py

# Lot 138: CSS-wide keywords on outline, opacity and text-decoration, read with
# web-inspect (tests/scripts/test_qemu_lot138.py)
.PHONY: qemu-lot138
qemu-lot138: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot138.py

# Lot 137: CSS-wide keywords on the remaining properties, read with
# web-inspect (tests/scripts/test_qemu_lot137.py)
.PHONY: qemu-lot137
qemu-lot137: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot137.py

# Lot 136: HTML foster parenting of table strays, read with
# web-inspect (tests/scripts/test_qemu_lot136.py)
.PHONY: qemu-lot136
qemu-lot136: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot136.py

# Lot 135: CSS-wide keywords on color and margin, read with
# web-inspect (tests/scripts/test_qemu_lot135.py)
.PHONY: qemu-lot135
qemu-lot135: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot135.py

# Lot 134: revert-layer on the layout properties (CSS Cascade 5), read with
# web-inspect (tests/scripts/test_qemu_lot134.py)
.PHONY: qemu-lot134
qemu-lot134: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot134.py

# Lot 133: stray children of a plain table (anonymous rows and cells) and the
# white space just before a closing tag, read with web-inspect
# (tests/scripts/test_qemu_lot133.py)
.PHONY: qemu-lot133
qemu-lot133: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot133.py

# Lot 132: display: contents on table parts (a contents row or cell hands its
# cells or content to anonymous boxes), read with web-inspect
# (tests/scripts/test_qemu_lot132.py)
.PHONY: qemu-lot132
qemu-lot132: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot132.py

# Lot 131: display: contents (the wrapper has no box, its children belong to
# its parent), read with web-inspect (tests/scripts/test_qemu_lot131.py)
.PHONY: qemu-lot131
qemu-lot131: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot131.py

.PHONY: qemu-lot76
qemu-lot76: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_lot76.py

.PHONY: qemu-web-layout
qemu-web-layout: $(OS_IMAGE) pack-initrd disk
	@python3 tests/scripts/test_qemu_web_layout.py

# Lot 69: compiler generated header deps (kept last: not the default goal)
-include $(wildcard build/*.d build/*/*.d build/*/*/*.d)
