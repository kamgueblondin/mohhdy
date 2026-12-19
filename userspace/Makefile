# Options de compilation pour l'espace utilisateur
CC = gcc
LD = ld
AS = as

CFLAGS = -m32 -nostdlib -nostdinc -fno-builtin -fno-stack-protector -I../kernel -I../include
CFLAGS += -MMD -MP
LDFLAGS = -nostdlib -Ttext=0x40000000
ASFLAGS = --32

# Programmes à compiler
PROGRAMS = shell fake_ai test_program ai_assistant idle spin ipcserver vfsserver vfsvirtual networker vfsflight vfsaliasflight serviceclaim vfsclaim vfscapclaim vfsreleaseclaim vfsreadclaim vfsmutateclaim vfshistclaim waitchild ok
# Lot 46: window capture proof (output larger than OS_OUTCAP_MAX)
PROGRAMS += outflood
# Lot 47: test-only probe, a non-root caller of the interface configuration
PROGRAMS += ifcrogue
# Lot 157: test-only programs that read a piped standard input
PROGRAMS += pipeupper pipecount
# Lot 157: test-only program that prints the argv the kernel gave it
PROGRAMS += argecho
# Lot 158: test-only programs for streaming kernel pipes
PROGRAMS += pipeyes pipehead pipeseq pipecat
USER_HEADERS = shell_util.h webeng.h dosemu.h cicd.h webrt.h grpcwire.h promptmessage.h ../include/os_syscalls.h ../include/os_vfs_service.h ../include/os_ipc_deferred.h mohhdy_osui_bridge.h osui_runtime.h osui_gui.h osui_panes.h osui_ide.h fsops.h shell_gzip.h shell_text.h shell_find.h shell_calc.h shell_sed.h shell_more.h shell_awk.h shell_awknum.h shell_split.h shell_sum.h shell_pipe.h shell_stream.h shell_redir.h shell_json.h shell_csv.h shell_pipeutil.h shell_diff3.h shell_cron.h shell_xargs.h shell_script.h shell_posix.h shell_lines.h shell_edit.h shell_bc.h shell_tar.h shell_zip.h wf_deflate.h osui_files.h osui_app.h osui_tools.h osui_form.h osui_gui_apps.inc p2p.h shell_p2p.h shell_grpc.h collab.h prod.h csig.h
# Tranche 4: Ring 3 ATA driver + proofs.
PROGRAMS += atadriver ataclient atarogue
# Lot 4 (US-001): Ring 3 PCI enumeration worker + rogue proof.
PROGRAMS += pcidriver pcirogue
# Lot 5 (US-001): Ring 3 PS/2 and COM1 drivers + rogue proof.
PROGRAMS += ps2driver serialdriver vgadriver usbdriver devrogue
# Tranche 5: net-driver gate proof client.
PROGRAMS += netclaim
# Tranche 5 slice 2: net IPC relay proof client.
PROGRAMS += netrelay
PROGRAMS += netwire
# Blocking IPC (SYS_IPC_RECV_WAIT) proof programs.
PROGRAMS += ipcwait ipcpoke
# Inventory item 4: Ring 3 GPT-2 worker + proof clients.
PROGRAMS += aiworker aiclient aistat airogue ggufclient ggufpause

all: $(PROGRAMS)

# Inventory item 4: the aiworker links its own copy of the llm.c FP32 engine
# (model probe, tokenizer, top-k sampler, forward pass, generation loop),
# compiled at CPL 3 with the kernel's float flags (-O3 -msse2 -mfpmath=sse)
# so both paths produce the same token ids.
AI_LLM_SRCS = gpt2_model gpt2_tokenizer gpt2_sample gpt2_infer gpt2_generate \
              gpt2_gguf gpt2_gguf_loader gpt2_quant gpt2_gguf_infer gpt2_gguf_session
AI_LLM_OBJS = $(addprefix ai_,$(addsuffix .o,$(AI_LLM_SRCS)))
AI_CFLAGS = $(CFLAGS) -I.. -isystem $(shell $(CC) -print-file-name=include) -D_MM_MALLOC_H_INCLUDED -DMOHHDY_RING3 -ffreestanding -fno-pie -O3 -msse2 -mfpmath=sse -mstackrealign -fomit-frame-pointer
ai_%.o: ../kernel/llm/%.c ../kernel/llm/%.h $(USER_HEADERS)
	$(CC) $(AI_CFLAGS) -c -o $@ $<
ai_worker.o: ai_worker.c ai_common.h ai_fat16_shim.h ../kernel/llm/gpt2_generate.h ../kernel/llm/gpt2_gguf_infer.h ../kernel/llm/gpt2_gguf_session.h $(USER_HEADERS)
	$(CC) $(AI_CFLAGS) -c -o $@ $<
ai_fat16_shim.o: ai_fat16_shim.c ai_fat16_shim.h $(USER_HEADERS)
	$(CC) $(AI_CFLAGS) -c -o $@ $<
aiworker: ai_worker.o ai_fat16_shim.o $(AI_LLM_OBJS) net_libc.o start.o
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^
aiclient: ai_client.o start.o
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^
aistat: ai_stat.o start.o
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^
airogue: ai_rogue.o start.o
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^
ggufclient: ai_gguf_client.o start.o
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^
ggufpause: ai_gguf_pause.o start.o
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^
ai_gguf_pause.o: ai_gguf_client.c
	$(CC) $(CFLAGS) -DGGUF_PAUSE -c -o $@ $<
ai_client.o ai_stat.o ai_rogue.o ai_gguf_client.o ai_gguf_pause.o: ai_common.h $(USER_HEADERS)

shell: shell.o shell_util.o shell_gzip.o shell_text.o shell_find.o shell_calc.o shell_sed.o shell_more.o shell_awk.o shell_awknum.o shell_split.o shell_sum.o shell_pipe.o shell_stream.o shell_redir.o shell_json.o shell_csv.o shell_pipeutil.o shell_diff3.o shell_cron.o shell_xargs.o shell_script.o shell_posix.o shell_lines.o shell_edit.o shell_bc.o shell_tar.o shell_zip.o shell_arcmeta.o shell_fetch.o shell_desk.o desk_cfg.o wf_nav.o wf_tabs.o wf_autofill.o wf_regdom.o wf_idna.o wf_compat.o wf_feed.o wf_robots.o wf_sitecss.o wf_cssmath.o wf_cssvar.o wf_cssbg.o wf_cssprop.o wf_csslink.o wf_formfill.o wf_qstring.o wf_store.o wf_blocks.o wf_webimg.o wf_jsnum.o wf_jsrt.o wf_jsparse.o wf_jsrun.o wf_jslib.o wf_jslib2.o wf_jsre.o wf_jsco.o wf_jssym.o wf_jsweak.o wf_jsproxy.o wf_jsu16.o wf_jsgc.o wf_jsatom.o wf_jstyped.o wf_jstext.o wf_jsintl.o wf_jstz.o wf_jscrypto.o wf_jsblob.o wf_jssubtle.o wf_jsbn.o wf_jsec.o wf_jsed.o wf_jsrsa.o wf_jsasn1.o wf_jsstream.o wf_jsabort.o wf_jsiter.o wf_deflate.o wf_zstream.o wf_jsdom.o wf_jsmo.o wf_jsnet.o wf_jssri.o wf_jsapi.o wf_jshist.o wf_jslayout.o wf_jsweb.o shell_search.o wsearch.o wsearch_local.o wf_guest.o wf_fetch.o wf_upload.o wf_cache.o wf_cookie.o wf_inflate.o wf_http.o wf_html.o wf_read.o wf_score.o wf_searchform.o wf_article.o wf_srcset.o wf_entity.o wf_form.o wf_section.o wsearch_api.o wf_dns.o wf_tls.o wf_x509.o wf_bn.o wf_sha512.o wf_ec.o wf_p256.o wf_aead.o wf_rsa.o fsops.o ramfs.o procsim.o osui_runtime.o webrt.o grpcwire.o osui_gui.o osui_scale.o osui_panes.o osui_files.o osui_app.o osui_tools.o osui_form.o osui_parity.o net_ifcfg.o imgdec.o umalloc.o webeng.o osui_ide.o promptmessage.o shell_p2p.o shell_grpc.o shell_collab.o collab.o p2p.o p2p_bwe.o p2p_trend.o p2p_pace.o p2p_flow.o p2p_rtx.o p2p_shape.o stun.o p2p_sha256.o p2p_aes_gcm.o p2p_x25519.o p2p_bigint.o shell_prod.o prod.o cicd.o shell_persist.o csig.o shell_platform.o platform.o plat_form.o plat_energy.o osui_frame.o mobile_ui.o devsync.o dosemu.o start.o
	@echo "Linking shell..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

fake_ai: fake_ai.o start.o
	@echo "Linking fake_ai..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

ai_assistant: ai_assistant.o start.o
	@echo "Linking ai_assistant..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

test_program: test_program.o start.o
	@echo "Linking test_program..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

idle: idle.o start.o
	@echo "Linking idle..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

spin: spin.o start.o
	@echo "Linking spin..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

ipcserver: ipc_server.o start.o
	@echo "Linking ipcserver..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

ipcwait: ipc_wait_server.o start.o
	@echo "Linking ipcwait..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

ipcpoke: ipc_wait_poke.o start.o
	@echo "Linking ipcpoke..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

vfsserver: vfs_server.o start.o
	@echo "Linking vfsserver..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

p2p_%.o: ../kernel/%.c $(USER_HEADERS)
	$(CC) $(CFLAGS) -I.. -DMOHHDY_RING3 -c -o $@ $<

vfsvirtual: vfs_virtual_worker.o start.o
	@echo "Linking vfsvirtual..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

# Tranche 5 suite: the worker links the NE2000 hardware core it drives at
# CPL 3 through the TSS I/O bitmap.
drv_ne2k_hw.o: ../kernel/ne2k_hw.c ../kernel/ne2k.h $(USER_HEADERS)
	$(CC) $(CFLAGS) -I.. -DMOHHDY_RING3 -c -o $@ $<
net_worker.o: net_worker.c ../kernel/ne2k.h ../kernel/net_stack_exec.h ../kernel/net_llm_client.h $(USER_HEADERS)
	$(CC) $(CFLAGS) -I.. -DMOHHDY_RING3 -c -o $@ $<

# Tranche 5 pile: the networker links its own copy of the whole network
# stack (ARP/IPv4/UDP/DHCP/DNS/TCP/socket registry/wire engine/TLS/HTTP)
# and runs every relayed network syscall at CPL 3.
NET_STACK_SRCS = ne2k net_nic net_ethernet_arp net_ipv4_udp net_dhcp net_dns net_tcp net_socket \
                 net_llm_socket net_http_tls net_tls_record net_tls_server net_wire net_stack_exec \
                 net_llm_client net_p2p sha256 aes_gcm x509_der bigint ecdsa_p256 x25519 rsa_verify rtc
NET_STACK_OBJS = $(addprefix drvnet_,$(addsuffix .o,$(NET_STACK_SRCS)))
drvnet_%.o: ../kernel/%.c $(USER_HEADERS)
	$(CC) $(CFLAGS) -I.. -DMOHHDY_RING3 -c -o $@ $<

networker: net_worker.o drv_ne2k_hw.o net_rxq.o $(NET_STACK_OBJS) net_libc.o start.o
	@echo "Linking networker..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

# Tranche 4 suite: the driver links its own copy of the FAT16/FAT32/overlay
# code (-DMOHHDY_RING3: no cli/sti at CPL 3) plus the shared op dispatch.
DRV_FS_CFLAGS = $(CFLAGS) -I.. -DMOHHDY_RING3
DRV_FS_OBJS = drv_fat16.o drv_fat32.o drv_fsop_exec.o drv_overlay.o
drv_fat16.o: ../kernel/fs/fat16.c ../kernel/fs/fat16.h $(USER_HEADERS)
	$(CC) $(DRV_FS_CFLAGS) -c -o $@ $<
drv_fat32.o: ../kernel/fs/fat32.c ../kernel/fs/fat32.h ../kernel/fs/fat16.h $(USER_HEADERS)
	$(CC) $(DRV_FS_CFLAGS) -c -o $@ $<
drv_fsop_exec.o: ../kernel/fs/fsop_exec.c ../kernel/fs/fsop_exec.h ../fs/overlay.h $(USER_HEADERS)
	$(CC) $(DRV_FS_CFLAGS) -c -o $@ $<
drv_overlay.o: ../fs/overlay.c ../fs/overlay.h $(USER_HEADERS)
	$(CC) $(DRV_FS_CFLAGS) -c -o $@ $<
ata_driver.o: ata_driver.c ../kernel/fs/fsop_exec.h ../fs/overlay.h $(USER_HEADERS)
	$(CC) $(DRV_FS_CFLAGS) -c -o $@ $<

atadriver: ata_driver.o $(DRV_FS_OBJS) start.o
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

pcidriver: pci_driver.o start.o
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

pcirogue: pci_rogue.o start.o
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

ps2driver: ps2_driver.o ps2_decode.o start.o
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

serialdriver: serial_driver.o start.o
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

vgadriver: vga_driver.o start.o
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

usbdriver: usb_driver.o start.o
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

devrogue: dev_rogue.o start.o
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

ataclient: ata_client.o start.o
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

atarogue: ata_rogue.o start.o
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

netclaim: net_claim.o start.o
	@echo "Linking netclaim..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

netrelay: net_relay_client.o start.o
	@echo "Linking netrelay..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

netwire: net_wire_client.o start.o
	@echo "Linking netwire..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

vfsflight: vfs_flight_client.o start.o
	@echo "Linking vfsflight..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

vfsaliasflight: vfs_alias_flight_client.o start.o
	@echo "Linking vfsaliasflight..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

serviceclaim: service_claim.o start.o
	@echo "Linking serviceclaim..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

vfsclaim: vfs_claim.o start.o
	@echo "Linking vfsclaim..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

vfscapclaim: vfs_backend_claim.o start.o
	@echo "Linking vfscapclaim..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

vfsreleaseclaim: vfs_backend_release_claim.o start.o
	@echo "Linking vfsreleaseclaim..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

vfsreadclaim: vfs_read_claim.o start.o
	@echo "Linking vfsreadclaim..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

vfsmutateclaim: vfs_mutate_claim.o start.o
	@echo "Linking vfsmutateclaim..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

vfshistclaim: vfs_hist_claim.o start.o
	@echo "Linking vfshistclaim..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

waitchild: wait_child.o start.o
	@echo "Linking waitchild..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

ok: ok.o start.o
	@echo "Linking ok..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

ifcrogue: ifcrogue.o net_ifcfg.o start.o
	@echo "Linking ifcrogue..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

outflood: outflood.o start.o
	@echo "Linking outflood..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

argecho: argecho.o start.o
	@echo "Linking argecho..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

pipeupper: pipeupper.o start.o
	@echo "Linking pipeupper..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

pipeyes: pipeyes.o start.o
	@echo "Linking pipeyes..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

pipehead: pipehead.o start.o
	@echo "Linking pipehead..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

pipeseq: pipeseq.o start.o
	@echo "Linking pipeseq..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

pipecat: pipecat.o start.o
	@echo "Linking pipecat..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

pipecount: pipecount.o start.o
	@echo "Linking pipecount..."
	$(LD) -m elf_i386 $(LDFLAGS) -o $@ $^

%.o: %.c $(USER_HEADERS)
	@echo "Compiling C: $<"
	$(CC) $(CFLAGS) -c -o $@ $<

start.o: start.s
	@echo "Assembling with AS: $<"
	$(AS) $(ASFLAGS) $< -o $@

clean:
	@echo "Cleaning userspace..."
	rm -f *.o *.d $(PROGRAMS)
ipc_wait_server.o ipc_wait_poke.o pci_driver.o pci_rogue.o ps2_driver.o serial_driver.o vga_driver.o usb_driver.o dev_rogue.o: ipc_wait_common.h
ps2_driver.o ps2_decode.o: ps2_decode.h

-include $(wildcard *.d)
