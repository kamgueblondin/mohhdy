#!/bin/bash

# run_all_tests.sh - Script principal pour exécuter tous les tests MOHHDY
# Ce script exécute la suite complète de tests de non-régression

set -e  # Exit on any error

# Configuration
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BASE_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
TEST_DIR="$BASE_DIR/tests"
BUILD_DIR="$BASE_DIR/build"
LOG_DIR="$BASE_DIR/test_logs"
RESULTS_FILE="$LOG_DIR/test_results_$(date +%Y%m%d_%H%M%S).log"

# Couleurs pour l'affichage
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[0;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# Compteurs de résultats
TOTAL_TESTS=0
PASSED_TESTS=0
FAILED_TESTS=0
SKIPPED_TESTS=0

# Créer les répertoires nécessaires avant toute opération
mkdir -p "$LOG_DIR"
mkdir -p "$BUILD_DIR"

# Parallel workers. Default: one per CPU. TEST_JOBS=1 runs one test at a time.
TEST_JOBS="${TEST_JOBS:-$(nproc 2>/dev/null || echo 1)}"
case "$TEST_JOBS" in ''|*[!0-9]*) TEST_JOBS=1 ;; esac
[ "$TEST_JOBS" -ge 1 ] || TEST_JOBS=1
PAR_DIR="$BUILD_DIR/.test_parts"
rm -rf "$PAR_DIR"
mkdir -p "$PAR_DIR"

echo -e "${BLUE}=================================${NC}"
echo -e "${BLUE} MOHHDY Test Suite Runner v1.0   ${NC}"
echo -e "${BLUE}=================================${NC}"
echo ""

# Fonction d'affichage des résultats
print_header() {
    echo -e "${BLUE}--- $1 ---${NC}"
}

print_success() {
    echo -e "${GREEN}✓ $1${NC}"
}

print_error() {
    echo -e "${RED}✗ $1${NC}"
}

print_warning() {
    echo -e "${YELLOW}⚠ $1${NC}"
}

add_unity_counts() {
    local output=$1
    local fallback=$2
    local run_n pass_n fail_n
    run_n=$(printf '%s\n' "$output" | awk '/^Tests Run:/ {print $3; exit}')
    pass_n=$(printf '%s\n' "$output" | awk '/^Tests Passed:/ {print $3; exit}')
    fail_n=$(printf '%s\n' "$output" | awk '/^Tests Failed:/ {print $3; exit}')
    if [ -n "$run_n" ]; then
        TOTAL_TESTS=$((TOTAL_TESTS + run_n))
        PASSED_TESTS=$((PASSED_TESTS + ${pass_n:-0}))
        FAILED_TESTS=$((FAILED_TESTS + ${fail_n:-0}))
    else
        TOTAL_TESTS=$((TOTAL_TESTS + 1))
        if [ "$fallback" = "pass" ]; then
            PASSED_TESTS=$((PASSED_TESTS + 1))
        else
            FAILED_TESTS=$((FAILED_TESTS + 1))
        fi
    fi
}

# Compile and run one test. Runs in a worker subshell: RESULTS_FILE is the
# test's own log part, the test output goes to "$RESULTS_FILE.out" and the
# return code is 0 pass, 1 fail, 2 compilation error. Nothing is printed and
# no counter is touched here; collect_test does both, in discovery order.
run_test_body() {
    local test_file=$1
    local test_name=$2
    local test_type=$3

    echo "DEBUG: run_test $test_name" >> "$RESULTS_FILE"

    # Compiler le test
    local test_binary="$BUILD_DIR/$(basename $test_file .c)"
    
    # Flags de compilation spécialisés selon le type de test
    local cflags="-I$TEST_DIR -I$BASE_DIR -I$BASE_DIR/kernel -I$BASE_DIR/include -Wall -Wextra -std=c99 -DKERNEL_TEST=1"
    local extra_src="$BASE_DIR/fs/overlay.c"
    local extra_libs=""
    # make coverage exports ENABLE_COVERAGE=1. These are the binaries this
    # runner actually executes (it recompiles; the Makefile copies are not).
    if [ "${ENABLE_COVERAGE:-0}" = "1" ]; then
        cflags="$cflags --coverage"
    fi
    
    if [ "$test_type" == "kernel" ] || [ "$(basename "$test_file")" = "test_fat16.c" ] || [ "$(basename "$test_file")" = "test_gpt2_gguf.c" ] || [ "$(basename "$test_file")" = "test_gpt2_gguf_infer.c" ] || [ "$(basename "$test_file")" = "test_gpt2_quant.c" ]; then
        cflags="$cflags -m32 -fno-pie -msse2 -mfpmath=sse"
        if [ "$test_type" == "kernel" ] && [ "$(basename "$test_file")" != "test_net_wire.c" ] && [ "$(basename "$test_file")" != "test_net_stack_exec.c" ]; then
            cflags="$cflags -ffreestanding -nostdlib"
        fi
    else
        cflags="$cflags -m32"
    fi

    if [ "$(basename "$test_file")" = "test_ramfs.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/ramfs.c $BASE_DIR/userspace/procsim.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_net_p2p.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/net_p2p.c $BASE_DIR/kernel/net_ipv4_udp.c"
    fi
    if [ "$(basename "$test_file")" = "test_collab.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/collab.c $BASE_DIR/userspace/csig.c $BASE_DIR/kernel/bigint.c $BASE_DIR/kernel/sha256.c $BASE_DIR/kernel/aes_gcm.c"
    fi
    if [ "$(basename "$test_file")" = "test_grpcwire.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/grpcwire.c"
    fi
    if [ "$(basename "$test_file")" = "test_cicd.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/cicd.c $BASE_DIR/userspace/promptmessage.c"
    fi
    if [ "$(basename "$test_file")" = "test_dosemu.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/dosemu.c"
    fi
    if [ "$(basename "$test_file")" = "test_webeng.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/webeng.c $BASE_DIR/userspace/imgdec.c"
    fi
    if [ "$(basename "$test_file")" = "test_key_seal.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/key_seal.c $BASE_DIR/kernel/aes_gcm.c $BASE_DIR/kernel/sha256.c"
    fi
    if [ "$(basename "$test_file")" = "test_shell_util.c" ] || [ "$(basename "$test_file")" = "test_lot156_quote.c" ] || [ "$(basename "$test_file")" = "test_lot157_shellq.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_util.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_webrt.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/webrt.c"
    fi
    if [ "$(basename "$test_file")" = "test_ui_scale.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/osui_scale.c"
    fi
    if [ "$(basename "$test_file")" = "test_ps2_decode.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/ps2_decode.c"
    fi
    if [ "$(basename "$test_file")" = "test_stun.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/stun.c"
    fi
    if [ "$(basename "$test_file")" = "test_p2p.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/p2p.c $BASE_DIR/userspace/p2p_bwe.c $BASE_DIR/userspace/p2p_trend.c $BASE_DIR/userspace/p2p_pace.c $BASE_DIR/userspace/p2p_flow.c $BASE_DIR/userspace/p2p_rtx.c $BASE_DIR/userspace/p2p_shape.c $BASE_DIR/userspace/stun.c $BASE_DIR/kernel/sha256.c $BASE_DIR/kernel/aes_gcm.c $BASE_DIR/kernel/x25519.c $BASE_DIR/kernel/bigint.c"
    fi
    if [ "$(basename "$test_file")" = "test_mobile_ui.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/mobile_ui.c $BASE_DIR/userspace/platform.c"
    fi
    if [ "$(basename "$test_file")" = "test_devsync.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/devsync.c"
    fi
    if [ "$(basename "$test_file")" = "test_lot89_idna.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/wf_idna.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot88_shape.c" ] || [ "$(basename "$test_file")" = "test_lot90_shape.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/p2p_shape.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot88_frame.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/osui_frame.c $BASE_DIR/userspace/plat_energy.c $BASE_DIR/userspace/platform.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot89_framecost.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/osui_frame.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot87_display.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/plat_form.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_plat_form_energy.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/plat_form.c $BASE_DIR/userspace/plat_energy.c $BASE_DIR/userspace/platform.c"
    fi
    if [ "$(basename "$test_file")" = "test_platform.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/platform.c"
    fi
    if [ "$(basename "$test_file")" = "test_promptmessage.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/promptmessage.c"
    fi
    if [ "$(basename "$test_file")" = "test_prod.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/prod.c"
    fi
    if [ "$(basename "$test_file")" = "test_osui_form.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/osui_form.c $BASE_DIR/userspace/fsops.c $BASE_DIR/userspace/osui_app.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_osui_p2p_prod_perf.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/osui_runtime.c $BASE_DIR/userspace/webrt.c $BASE_DIR/userspace/osui_gui.c $BASE_DIR/userspace/wsearch.c $BASE_DIR/userspace/osui_scale.c $BASE_DIR/userspace/osui_tools.c $BASE_DIR/userspace/imgdec.c $BASE_DIR/userspace/osui_form.c $BASE_DIR/userspace/osui_parity.c $BASE_DIR/userspace/osui_panes.c $BASE_DIR/userspace/osui_files.c $BASE_DIR/userspace/shell_gzip.c $BASE_DIR/userspace/shell_arcmeta.c $BASE_DIR/userspace/shell_tar.c $BASE_DIR/userspace/shell_zip.c $BASE_DIR/userspace/osui_app.c $BASE_DIR/userspace/fsops.c $BASE_DIR/userspace/webeng.c $BASE_DIR/userspace/osui_ide.c $BASE_DIR/userspace/promptmessage.c $BASE_DIR/userspace/p2p.c $BASE_DIR/userspace/p2p_bwe.c $BASE_DIR/userspace/p2p_trend.c $BASE_DIR/userspace/p2p_pace.c $BASE_DIR/userspace/p2p_flow.c $BASE_DIR/userspace/p2p_rtx.c $BASE_DIR/userspace/p2p_shape.c $BASE_DIR/userspace/stun.c $BASE_DIR/userspace/prod.c $BASE_DIR/userspace/platform.c $BASE_DIR/userspace/csig.c $BASE_DIR/kernel/sha256.c $BASE_DIR/kernel/aes_gcm.c $BASE_DIR/kernel/x25519.c $BASE_DIR/kernel/bigint.c $BASE_DIR/userspace/wf_jsnum.c $BASE_DIR/userspace/wf_jsrt.c $BASE_DIR/userspace/wf_jsparse.c $BASE_DIR/userspace/wf_jsrun.c $BASE_DIR/userspace/wf_jslib.c $BASE_DIR/userspace/wf_jslib2.c $BASE_DIR/userspace/wf_jsre.c $BASE_DIR/userspace/wf_jsco.c $BASE_DIR/userspace/wf_jssym.c $BASE_DIR/userspace/wf_jsweak.c $BASE_DIR/userspace/wf_jsproxy.c $BASE_DIR/userspace/wf_jsu16.c $BASE_DIR/userspace/wf_jsgc.c $BASE_DIR/userspace/wf_jsatom.c $BASE_DIR/userspace/wf_jstyped.c $BASE_DIR/userspace/wf_jstext.c $BASE_DIR/userspace/wf_jsintl.c $BASE_DIR/userspace/wf_jstz.c $BASE_DIR/userspace/wf_jscrypto.c $BASE_DIR/userspace/wf_jsblob.c $BASE_DIR/userspace/wf_jssubtle.c $BASE_DIR/userspace/wf_jsbn.c $BASE_DIR/userspace/wf_jsec.c $BASE_DIR/userspace/wf_jsed.c $BASE_DIR/userspace/wf_jsrsa.c $BASE_DIR/userspace/wf_jsasn1.c $BASE_DIR/userspace/wf_jsstream.c $BASE_DIR/userspace/wf_jsabort.c $BASE_DIR/userspace/wf_jsiter.c $BASE_DIR/userspace/wf_deflate.c $BASE_DIR/userspace/wf_zstream.c $BASE_DIR/userspace/wf_inflate.c $BASE_DIR/userspace/wf_jsdom.c $BASE_DIR/userspace/wf_jsmo.c $BASE_DIR/userspace/wf_entity.c $BASE_DIR/userspace/wf_jsnet.c $BASE_DIR/userspace/wf_jssri.c $BASE_DIR/userspace/wf_jsapi.c $BASE_DIR/userspace/wf_jshist.c $BASE_DIR/userspace/wf_http.c $BASE_DIR/userspace/wf_jsweb.c $BASE_DIR/userspace/umalloc.c"
        cflags="$cflags -I$BASE_DIR/userspace -I$BASE_DIR/include -DMOHHDY_OSUI_HOST_TEST=1"
    fi
    if [ "$(basename "$test_file")" = "test_osui_runtime.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/osui_runtime.c $BASE_DIR/userspace/webrt.c $BASE_DIR/userspace/promptmessage.c $BASE_DIR/userspace/platform.c $BASE_DIR/userspace/csig.c $BASE_DIR/kernel/bigint.c $BASE_DIR/kernel/sha256.c"
        cflags="$cflags -I$BASE_DIR/userspace -DMOHHDY_OSUI_HOST_TEST=1"
    fi
    if [ "$(basename "$test_file")" = "test_osui_gui.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/osui_gui.c $BASE_DIR/userspace/wsearch.c $BASE_DIR/userspace/osui_scale.c $BASE_DIR/userspace/osui_tools.c $BASE_DIR/userspace/imgdec.c $BASE_DIR/userspace/osui_form.c $BASE_DIR/userspace/osui_parity.c $BASE_DIR/userspace/umalloc.c $BASE_DIR/userspace/osui_panes.c $BASE_DIR/userspace/osui_files.c $BASE_DIR/userspace/shell_gzip.c $BASE_DIR/userspace/shell_arcmeta.c $BASE_DIR/userspace/shell_tar.c $BASE_DIR/userspace/shell_zip.c $BASE_DIR/userspace/osui_app.c $BASE_DIR/userspace/fsops.c $BASE_DIR/userspace/webeng.c $BASE_DIR/userspace/osui_ide.c $BASE_DIR/userspace/osui_runtime.c $BASE_DIR/userspace/webrt.c $BASE_DIR/userspace/promptmessage.c $BASE_DIR/userspace/platform.c $BASE_DIR/userspace/csig.c $BASE_DIR/kernel/bigint.c $BASE_DIR/kernel/sha256.c $BASE_DIR/userspace/wf_jsnum.c $BASE_DIR/userspace/wf_jsrt.c $BASE_DIR/userspace/wf_jsparse.c $BASE_DIR/userspace/wf_jsrun.c $BASE_DIR/userspace/wf_jslib.c $BASE_DIR/userspace/wf_jslib2.c $BASE_DIR/userspace/wf_jsre.c $BASE_DIR/userspace/wf_jsco.c $BASE_DIR/userspace/wf_jssym.c $BASE_DIR/userspace/wf_jsweak.c $BASE_DIR/userspace/wf_jsproxy.c $BASE_DIR/userspace/wf_jsu16.c $BASE_DIR/userspace/wf_jsgc.c $BASE_DIR/userspace/wf_jsatom.c $BASE_DIR/userspace/wf_jstyped.c $BASE_DIR/userspace/wf_jstext.c $BASE_DIR/userspace/wf_jsintl.c $BASE_DIR/userspace/wf_jstz.c $BASE_DIR/userspace/wf_jscrypto.c $BASE_DIR/userspace/wf_jsblob.c $BASE_DIR/userspace/wf_jssubtle.c $BASE_DIR/userspace/wf_jsbn.c $BASE_DIR/userspace/wf_jsec.c $BASE_DIR/userspace/wf_jsed.c $BASE_DIR/userspace/wf_jsrsa.c $BASE_DIR/userspace/wf_jsasn1.c $BASE_DIR/userspace/wf_jsstream.c $BASE_DIR/userspace/wf_jsabort.c $BASE_DIR/userspace/wf_jsiter.c $BASE_DIR/userspace/wf_deflate.c $BASE_DIR/userspace/wf_zstream.c $BASE_DIR/userspace/wf_inflate.c $BASE_DIR/userspace/wf_jsdom.c $BASE_DIR/userspace/wf_jsmo.c $BASE_DIR/userspace/wf_entity.c $BASE_DIR/userspace/wf_jsnet.c $BASE_DIR/userspace/wf_jssri.c $BASE_DIR/userspace/wf_jsapi.c $BASE_DIR/userspace/wf_jshist.c $BASE_DIR/userspace/wf_http.c $BASE_DIR/userspace/wf_jsweb.c"
        cflags="$cflags -I$BASE_DIR/userspace -DMOHHDY_OSUI_HOST_TEST=1"
    fi
    if [ "$(basename "$test_file")" = "test_osui_files.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/osui_files.c $BASE_DIR/userspace/osui_app.c $BASE_DIR/userspace/fsops.c $BASE_DIR/userspace/shell_gzip.c $BASE_DIR/userspace/shell_arcmeta.c $BASE_DIR/userspace/shell_tar.c $BASE_DIR/userspace/shell_zip.c $BASE_DIR/userspace/wf_deflate.c $BASE_DIR/userspace/wf_zstream.c $BASE_DIR/userspace/wf_inflate.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_imgdec.c" ] || [ "$(basename "$test_file")" = "test_imgdec_anim.c" ] || [ "$(basename "$test_file")" = "test_imgdec_webp.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/imgdec.c"
        cflags="$cflags -I$BASE_DIR/userspace -I$TEST_DIR/unit/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_osui_tools.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/osui_tools.c $BASE_DIR/userspace/imgdec.c $BASE_DIR/userspace/osui_form.c $BASE_DIR/userspace/osui_parity.c $BASE_DIR/userspace/osui_panes.c $BASE_DIR/userspace/osui_app.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_osui_parity.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/osui_tools.c $BASE_DIR/userspace/imgdec.c $BASE_DIR/userspace/osui_form.c $BASE_DIR/userspace/osui_parity.c $BASE_DIR/userspace/osui_panes.c $BASE_DIR/userspace/osui_app.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot153_ziparc.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_zip.c $BASE_DIR/userspace/shell_tar.c $BASE_DIR/userspace/shell_gzip.c $BASE_DIR/userspace/shell_arcmeta.c $BASE_DIR/userspace/fsops.c $BASE_DIR/userspace/wf_deflate.c $BASE_DIR/userspace/wf_zstream.c $BASE_DIR/userspace/wf_inflate.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot153_tar.c" ] || [ "$(basename "$test_file")" = "test_lot154_arc.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_tar.c $BASE_DIR/userspace/shell_zip.c $BASE_DIR/userspace/shell_gzip.c $BASE_DIR/userspace/shell_arcmeta.c $BASE_DIR/userspace/fsops.c $BASE_DIR/userspace/wf_deflate.c $BASE_DIR/userspace/wf_zstream.c $BASE_DIR/userspace/wf_inflate.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot155_split.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_split.c $BASE_DIR/userspace/fsops.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot156_bc.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_bc.c $BASE_DIR/userspace/fsops.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot157_script.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_script.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot157_posix.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_posix.c $BASE_DIR/userspace/fsops.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot157_wall.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/wf_compat.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot157_section.c" ] || [ "$(basename "$test_file")" = "test_lot158_reader.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/wf_x509.c $BASE_DIR/userspace/wf_http.c $BASE_DIR/userspace/wf_inflate.c $BASE_DIR/userspace/wf_dns.c $BASE_DIR/userspace/wf_tls.c $BASE_DIR/userspace/wf_fetch.c $BASE_DIR/userspace/wf_cache.c $BASE_DIR/userspace/wf_cookie.c $BASE_DIR/userspace/wf_html.c $BASE_DIR/userspace/wf_sitecss.c $BASE_DIR/userspace/wf_cssmath.c $BASE_DIR/userspace/wf_cssvar.c $BASE_DIR/userspace/wf_cssbg.c $BASE_DIR/userspace/wf_cssprop.c $BASE_DIR/userspace/wf_read.c $BASE_DIR/userspace/wf_score.c $BASE_DIR/userspace/wf_searchform.c $BASE_DIR/userspace/wf_article.c $BASE_DIR/userspace/wf_srcset.c $BASE_DIR/userspace/wf_entity.c $BASE_DIR/userspace/wf_form.c $BASE_DIR/userspace/wf_section.c $BASE_DIR/userspace/wf_bn.c $BASE_DIR/userspace/wf_sha512.c $BASE_DIR/userspace/wf_ec.c $BASE_DIR/userspace/wf_p256.c $BASE_DIR/userspace/wf_aead.c $BASE_DIR/userspace/wf_rsa.c $BASE_DIR/userspace/wf_webimg.c $BASE_DIR/userspace/webeng.c $BASE_DIR/userspace/imgdec.c $BASE_DIR/kernel/aes_gcm.c $BASE_DIR/kernel/x25519.c $BASE_DIR/kernel/sha256.c"
        cflags="$cflags -I$BASE_DIR/userspace -I$BASE_DIR/kernel -msse2 -mfpmath=sse"
    fi
    if [ "$(basename "$test_file")" = "test_lot157_edit.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_edit.c $BASE_DIR/userspace/shell_sed.c $BASE_DIR/userspace/fsops.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot157_lines.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_lines.c $BASE_DIR/userspace/shell_sed.c $BASE_DIR/userspace/fsops.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot158_cron.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_cron.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot158_diff3.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_diff3.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot158_pipeutil.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_pipeutil.c $BASE_DIR/userspace/shell_json.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot158_csv.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_csv.c $BASE_DIR/userspace/shell_json.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot158_json.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_json.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot158_redir.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_redir.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot158_stream.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_stream.c $BASE_DIR/kernel/pipe.c"
        cflags="$cflags -I$BASE_DIR/kernel -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot157_xargs.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_xargs.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot156_pipe.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_pipe.c $BASE_DIR/userspace/shell_util.c $BASE_DIR/userspace/fsops.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot156_sum.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_sum.c $BASE_DIR/userspace/wf_sha512.c $BASE_DIR/kernel/sha256.c $BASE_DIR/userspace/fsops.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot156_awknum.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_awknum.c $BASE_DIR/userspace/wf_jsnum.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot156_awk.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_awk.c $BASE_DIR/userspace/shell_awknum.c $BASE_DIR/userspace/wf_jsnum.c $BASE_DIR/userspace/shell_sed.c $BASE_DIR/userspace/shell_more.c $BASE_DIR/userspace/fsops.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot155_awk.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_awk.c $BASE_DIR/userspace/shell_awknum.c $BASE_DIR/userspace/wf_jsnum.c $BASE_DIR/userspace/shell_sed.c $BASE_DIR/userspace/shell_more.c $BASE_DIR/userspace/fsops.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot155_more.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_more.c $BASE_DIR/userspace/shell_awknum.c $BASE_DIR/userspace/wf_jsnum.c $BASE_DIR/userspace/fsops.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot155_sed.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_sed.c $BASE_DIR/userspace/fsops.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot155_calc.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_calc.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot155_find.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_find.c $BASE_DIR/userspace/fsops.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot155_text.c" ] || [ "$(basename "$test_file")" = "test_lot156_text.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_text.c $BASE_DIR/userspace/fsops.c $BASE_DIR/userspace/wf_deflate.c $BASE_DIR/userspace/wf_zstream.c $BASE_DIR/userspace/wf_inflate.c $BASE_DIR/kernel/sha256.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_lot153_gzip.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/shell_gzip.c $BASE_DIR/userspace/shell_arcmeta.c $BASE_DIR/userspace/fsops.c $BASE_DIR/userspace/wf_deflate.c $BASE_DIR/userspace/wf_zstream.c $BASE_DIR/userspace/wf_inflate.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_fsops.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/fsops.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_osui_panes.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/osui_panes.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_osui_editor.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/osui_ide.c $BASE_DIR/userspace/umalloc.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_net_ifcfg.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/net_ifcfg.c $BASE_DIR/kernel/net_dhcp.c"
        cflags="$cflags -I$BASE_DIR/userspace -I$BASE_DIR/include"
    fi
    if [ "$(basename "$test_file")" = "test_osui_ide.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/osui_ide.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    # Lot 73: constant-time AES S-box shared by kernel AES-GCM and wf_aead
    if [ "$(basename "$test_file")" = "test_aes_ct.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/wf_aead.c $BASE_DIR/kernel/aes_gcm.c"
        cflags="$cflags -I$BASE_DIR/userspace -I$BASE_DIR/include"
    fi
    # Lot 67: Ring 3 web stack (wf_*), shares kernel SHA-256 / AES-GCM / X25519
    case "$(basename "$test_file")" in
        test_wf_crypto.c|test_lot89_httpsync.c|test_wf_x509.c|test_wf_http.c|test_lot154_upload.c|test_wf_text.c|test_wf_form.c|test_wf_section.c|test_wf_lot75.c|test_wf_lot76.c|test_wf_lot85.c|test_wf_lot85_sites.c|test_wf_article.c|test_wf_p256.c|test_wf_aead.c|test_wf_webimg.c|test_wf_webimg_anim.c|test_wf_srcset.c|test_wf_cache.c)
            extra_src="$extra_src $BASE_DIR/userspace/wf_bn.c $BASE_DIR/userspace/wf_sha512.c $BASE_DIR/userspace/wf_ec.c $BASE_DIR/userspace/wf_p256.c $BASE_DIR/userspace/wf_aead.c $BASE_DIR/userspace/wf_rsa.c $BASE_DIR/kernel/sha256.c"
            cflags="$cflags -I$BASE_DIR/userspace -DMOHHDY_OSUI_HOST_TEST=1 -DWF_ROOTS_PEM=\"$BASE_DIR/initrd_content/etc/ca-roots.pem\""
            ;;
    esac
    # Lot 113 (US-031): the JavaScript subset, the page script pass and the
    # js/web-js commands. The number test compares bit for bit with the
    # host's SSE2 doubles and uses libm for the series references.
    case "$(basename "$test_file")" in
        test_lot113_num.c)
            extra_src="$extra_src $BASE_DIR/userspace/wf_jsnum.c"
            cflags="$cflags -I$BASE_DIR/userspace -msse2 -mfpmath=sse"
            extra_libs="$extra_libs -lm"
            ;;
        test_lot113_js.c)
            extra_src="$extra_src $BASE_DIR/userspace/wf_jsnum.c $BASE_DIR/userspace/wf_jsrt.c $BASE_DIR/userspace/wf_jsparse.c $BASE_DIR/userspace/wf_jsrun.c $BASE_DIR/userspace/wf_jslib.c $BASE_DIR/userspace/wf_jslib2.c $BASE_DIR/userspace/wf_jsre.c $BASE_DIR/userspace/wf_jsco.c $BASE_DIR/userspace/wf_jssym.c $BASE_DIR/userspace/wf_jsweak.c $BASE_DIR/userspace/wf_jsproxy.c $BASE_DIR/userspace/wf_jsu16.c $BASE_DIR/userspace/wf_jsgc.c $BASE_DIR/userspace/wf_jsatom.c $BASE_DIR/userspace/wf_jstyped.c $BASE_DIR/userspace/wf_jstext.c $BASE_DIR/userspace/wf_jsintl.c $BASE_DIR/userspace/wf_jstz.c $BASE_DIR/userspace/wf_jscrypto.c $BASE_DIR/userspace/wf_jsblob.c $BASE_DIR/userspace/wf_jssubtle.c $BASE_DIR/userspace/wf_jsbn.c $BASE_DIR/userspace/wf_jsec.c $BASE_DIR/userspace/wf_jsed.c $BASE_DIR/userspace/wf_jsrsa.c $BASE_DIR/userspace/wf_jsasn1.c $BASE_DIR/userspace/wf_jsstream.c $BASE_DIR/userspace/wf_jsabort.c $BASE_DIR/userspace/wf_jsiter.c $BASE_DIR/userspace/wf_deflate.c $BASE_DIR/userspace/wf_zstream.c $BASE_DIR/userspace/wf_inflate.c"
            cflags="$cflags -I$BASE_DIR/userspace"
            ;;
        test_lot114_async.c|test_lot154_gc.c|test_lot156_atoms.c|test_lot154_sb.c|test_lot154_zjs.c|test_lot153_iter.c|test_lot153_abort.c|test_lot153_transfer.c|test_lot153_stream.c|test_lot153_zip.c|test_lot115_lang.c|test_lot115_gc.c|test_lot115_weak.c|test_lot115_proxy.c|test_lot115_agen.c|test_lot150_typed.c|test_lot150_text.c|test_lot150_intl.c|test_lot150_crypto.c|test_lot150_blob.c|test_lot151_subtle.c|test_lot151_stream.c|test_lot151_intl.c|test_lot151_intl_it.c|test_lot151_intl_pt.c|test_lot152_tz.c|test_lot152_pk.c|test_lot152_stream.c)
            extra_src="$extra_src $BASE_DIR/userspace/wf_jsnum.c $BASE_DIR/userspace/wf_jsrt.c $BASE_DIR/userspace/wf_jsparse.c $BASE_DIR/userspace/wf_jsrun.c $BASE_DIR/userspace/wf_jslib.c $BASE_DIR/userspace/wf_jslib2.c $BASE_DIR/userspace/wf_jsre.c $BASE_DIR/userspace/wf_jsco.c $BASE_DIR/userspace/wf_jssym.c $BASE_DIR/userspace/wf_jsweak.c $BASE_DIR/userspace/wf_jsproxy.c $BASE_DIR/userspace/wf_jsu16.c $BASE_DIR/userspace/wf_jsgc.c $BASE_DIR/userspace/wf_jsatom.c $BASE_DIR/userspace/wf_jstyped.c $BASE_DIR/userspace/wf_jstext.c $BASE_DIR/userspace/wf_jsintl.c $BASE_DIR/userspace/wf_jstz.c $BASE_DIR/userspace/wf_jscrypto.c $BASE_DIR/userspace/wf_jsblob.c $BASE_DIR/userspace/wf_jssubtle.c $BASE_DIR/userspace/wf_jsbn.c $BASE_DIR/userspace/wf_jsec.c $BASE_DIR/userspace/wf_jsed.c $BASE_DIR/userspace/wf_jsrsa.c $BASE_DIR/userspace/wf_jsasn1.c $BASE_DIR/userspace/wf_jsstream.c $BASE_DIR/userspace/wf_jsabort.c $BASE_DIR/userspace/wf_jsiter.c $BASE_DIR/userspace/wf_deflate.c $BASE_DIR/userspace/wf_zstream.c $BASE_DIR/userspace/wf_inflate.c"
            cflags="$cflags -I$BASE_DIR/userspace"
            ;;
        test_lot113_dom.c|test_lot156_sri.c)
            extra_src="$extra_src $BASE_DIR/userspace/wf_jsnum.c $BASE_DIR/userspace/wf_jsrt.c $BASE_DIR/userspace/wf_jsparse.c $BASE_DIR/userspace/wf_jsrun.c $BASE_DIR/userspace/wf_jslib.c $BASE_DIR/userspace/wf_jslib2.c $BASE_DIR/userspace/wf_jsre.c $BASE_DIR/userspace/wf_jsco.c $BASE_DIR/userspace/wf_jssym.c $BASE_DIR/userspace/wf_jsweak.c $BASE_DIR/userspace/wf_jsproxy.c $BASE_DIR/userspace/wf_jsu16.c $BASE_DIR/userspace/wf_jsgc.c $BASE_DIR/userspace/wf_jsatom.c $BASE_DIR/userspace/wf_jstyped.c $BASE_DIR/userspace/wf_jstext.c $BASE_DIR/userspace/wf_jsintl.c $BASE_DIR/userspace/wf_jstz.c $BASE_DIR/userspace/wf_jscrypto.c $BASE_DIR/userspace/wf_jsblob.c $BASE_DIR/userspace/wf_jssubtle.c $BASE_DIR/userspace/wf_jsbn.c $BASE_DIR/userspace/wf_jsec.c $BASE_DIR/userspace/wf_jsed.c $BASE_DIR/userspace/wf_jsrsa.c $BASE_DIR/userspace/wf_jsasn1.c $BASE_DIR/userspace/wf_jsstream.c $BASE_DIR/userspace/wf_jsabort.c $BASE_DIR/userspace/wf_jsiter.c $BASE_DIR/userspace/wf_deflate.c $BASE_DIR/userspace/wf_zstream.c $BASE_DIR/userspace/wf_inflate.c $BASE_DIR/userspace/wf_jsdom.c $BASE_DIR/userspace/wf_jsmo.c $BASE_DIR/userspace/wf_entity.c $BASE_DIR/userspace/wf_jsnet.c $BASE_DIR/userspace/wf_jssri.c $BASE_DIR/userspace/wf_jsapi.c $BASE_DIR/userspace/wf_jshist.c $BASE_DIR/userspace/wf_http.c $BASE_DIR/userspace/wf_jsweb.c $BASE_DIR/userspace/umalloc.c"
            cflags="$cflags -I$BASE_DIR/userspace"
            ;;
        test_lot114_page.c|test_lot153_page.c|test_lot154_page.c|test_lot114_api.c|test_lot114_hist.c|test_lot115_compat.c|test_lot150_mo.c|test_lot151_page.c|test_lot152_page.c|test_lot156_redir.c)
            extra_src="$extra_src $BASE_DIR/userspace/wf_jsnum.c $BASE_DIR/userspace/wf_jsrt.c $BASE_DIR/userspace/wf_jsparse.c $BASE_DIR/userspace/wf_jsrun.c $BASE_DIR/userspace/wf_jslib.c $BASE_DIR/userspace/wf_jslib2.c $BASE_DIR/userspace/wf_jsre.c $BASE_DIR/userspace/wf_jsco.c $BASE_DIR/userspace/wf_jssym.c $BASE_DIR/userspace/wf_jsweak.c $BASE_DIR/userspace/wf_jsproxy.c $BASE_DIR/userspace/wf_jsu16.c $BASE_DIR/userspace/wf_jsgc.c $BASE_DIR/userspace/wf_jsatom.c $BASE_DIR/userspace/wf_jstyped.c $BASE_DIR/userspace/wf_jstext.c $BASE_DIR/userspace/wf_jsintl.c $BASE_DIR/userspace/wf_jstz.c $BASE_DIR/userspace/wf_jscrypto.c $BASE_DIR/userspace/wf_jsblob.c $BASE_DIR/userspace/wf_jssubtle.c $BASE_DIR/userspace/wf_jsbn.c $BASE_DIR/userspace/wf_jsec.c $BASE_DIR/userspace/wf_jsed.c $BASE_DIR/userspace/wf_jsrsa.c $BASE_DIR/userspace/wf_jsasn1.c $BASE_DIR/userspace/wf_jsstream.c $BASE_DIR/userspace/wf_jsabort.c $BASE_DIR/userspace/wf_jsiter.c $BASE_DIR/userspace/wf_deflate.c $BASE_DIR/userspace/wf_zstream.c $BASE_DIR/userspace/wf_inflate.c $BASE_DIR/userspace/wf_jsdom.c $BASE_DIR/userspace/wf_jsmo.c $BASE_DIR/userspace/wf_entity.c $BASE_DIR/userspace/wf_jsnet.c $BASE_DIR/userspace/wf_jssri.c $BASE_DIR/userspace/wf_jsapi.c $BASE_DIR/userspace/wf_jshist.c $BASE_DIR/userspace/wf_http.c $BASE_DIR/userspace/wf_jsweb.c $BASE_DIR/userspace/umalloc.c"
            cflags="$cflags -I$BASE_DIR/userspace"
            ;;
        test_lot115_layout.c)
            extra_src="$extra_src $BASE_DIR/userspace/wf_jsnum.c $BASE_DIR/userspace/wf_jsrt.c $BASE_DIR/userspace/wf_jsparse.c $BASE_DIR/userspace/wf_jsrun.c $BASE_DIR/userspace/wf_jslib.c $BASE_DIR/userspace/wf_jslib2.c $BASE_DIR/userspace/wf_jsre.c $BASE_DIR/userspace/wf_jsco.c $BASE_DIR/userspace/wf_jssym.c $BASE_DIR/userspace/wf_jsweak.c $BASE_DIR/userspace/wf_jsproxy.c $BASE_DIR/userspace/wf_jsu16.c $BASE_DIR/userspace/wf_jsgc.c $BASE_DIR/userspace/wf_jsatom.c $BASE_DIR/userspace/wf_jstyped.c $BASE_DIR/userspace/wf_jstext.c $BASE_DIR/userspace/wf_jsintl.c $BASE_DIR/userspace/wf_jstz.c $BASE_DIR/userspace/wf_jscrypto.c $BASE_DIR/userspace/wf_jsblob.c $BASE_DIR/userspace/wf_jssubtle.c $BASE_DIR/userspace/wf_jsbn.c $BASE_DIR/userspace/wf_jsec.c $BASE_DIR/userspace/wf_jsed.c $BASE_DIR/userspace/wf_jsrsa.c $BASE_DIR/userspace/wf_jsasn1.c $BASE_DIR/userspace/wf_jsstream.c $BASE_DIR/userspace/wf_jsabort.c $BASE_DIR/userspace/wf_jsiter.c $BASE_DIR/userspace/wf_deflate.c $BASE_DIR/userspace/wf_zstream.c $BASE_DIR/userspace/wf_inflate.c $BASE_DIR/userspace/wf_jsdom.c $BASE_DIR/userspace/wf_jsmo.c $BASE_DIR/userspace/wf_entity.c $BASE_DIR/userspace/wf_jsnet.c $BASE_DIR/userspace/wf_jssri.c $BASE_DIR/userspace/wf_jsapi.c $BASE_DIR/userspace/wf_jshist.c $BASE_DIR/userspace/wf_http.c $BASE_DIR/userspace/wf_jsweb.c $BASE_DIR/userspace/umalloc.c $BASE_DIR/userspace/wf_jslayout.c $BASE_DIR/userspace/webeng.c $BASE_DIR/userspace/imgdec.c"
            cflags="$cflags -I$BASE_DIR/userspace -I$BASE_DIR/include -I$BASE_DIR/kernel"
            ;;
    esac
    case "$(basename "$test_file")" in
        test_wf_x509.c) extra_src="$extra_src $BASE_DIR/userspace/wf_x509.c" ;;
        test_p2p_pace.c) extra_src="$extra_src $BASE_DIR/userspace/p2p_pace.c"; cflags="$cflags -I$BASE_DIR/userspace" ;;
        test_wf_cookie.c) extra_src="$extra_src $BASE_DIR/userspace/wf_cookie.c" ;;
        test_p2p_rtx.c) extra_src="$extra_src $BASE_DIR/userspace/p2p_rtx.c"; cflags="$cflags -I$BASE_DIR/userspace" ;;
        test_p2p_flow.c) extra_src="$extra_src $BASE_DIR/userspace/p2p_flow.c $BASE_DIR/userspace/p2p_pace.c"; cflags="$cflags -I$BASE_DIR/userspace" ;;
        test_p2p_bwe.c) extra_src="$extra_src $BASE_DIR/userspace/p2p_bwe.c $BASE_DIR/userspace/p2p_pace.c"; cflags="$cflags -I$BASE_DIR/userspace" ;;
        test_lot89_httpsync.c|test_wf_text.c|test_wf_form.c|test_wf_section.c|test_wf_lot75.c|test_wf_lot76.c|test_wf_lot85.c|test_wf_lot85_sites.c) extra_src="$extra_src $BASE_DIR/userspace/wf_x509.c $BASE_DIR/userspace/wf_http.c $BASE_DIR/userspace/wf_inflate.c $BASE_DIR/userspace/wf_dns.c $BASE_DIR/userspace/wf_tls.c $BASE_DIR/userspace/wf_fetch.c $BASE_DIR/userspace/wf_cache.c $BASE_DIR/userspace/wf_cookie.c $BASE_DIR/userspace/wf_html.c $BASE_DIR/userspace/wf_sitecss.c $BASE_DIR/userspace/wf_cssmath.c $BASE_DIR/userspace/wf_cssvar.c $BASE_DIR/userspace/wf_cssbg.c $BASE_DIR/userspace/wf_cssprop.c $BASE_DIR/userspace/wf_read.c $BASE_DIR/userspace/wf_score.c $BASE_DIR/userspace/wf_searchform.c $BASE_DIR/userspace/wf_article.c $BASE_DIR/userspace/wf_srcset.c $BASE_DIR/userspace/wf_entity.c $BASE_DIR/userspace/wf_form.c $BASE_DIR/userspace/wf_section.c $BASE_DIR/kernel/aes_gcm.c $BASE_DIR/kernel/x25519.c" ;;
        # Lot 72: the images test was only in tests/Makefile, test-all never compiled it
        test_wf_webimg.c|test_wf_webimg_anim.c|test_wf_srcset.c|test_wf_cache.c) extra_src="$extra_src $BASE_DIR/userspace/wf_x509.c $BASE_DIR/userspace/wf_http.c $BASE_DIR/userspace/wf_inflate.c $BASE_DIR/userspace/wf_dns.c $BASE_DIR/userspace/wf_tls.c $BASE_DIR/userspace/wf_fetch.c $BASE_DIR/userspace/wf_cache.c $BASE_DIR/userspace/wf_cookie.c $BASE_DIR/userspace/wf_html.c $BASE_DIR/userspace/wf_sitecss.c $BASE_DIR/userspace/wf_cssmath.c $BASE_DIR/userspace/wf_cssvar.c $BASE_DIR/userspace/wf_cssbg.c $BASE_DIR/userspace/wf_cssprop.c $BASE_DIR/userspace/wf_read.c $BASE_DIR/userspace/wf_score.c $BASE_DIR/userspace/wf_searchform.c $BASE_DIR/userspace/wf_article.c $BASE_DIR/userspace/wf_srcset.c $BASE_DIR/userspace/wf_entity.c $BASE_DIR/userspace/wf_form.c $BASE_DIR/kernel/aes_gcm.c $BASE_DIR/kernel/x25519.c $BASE_DIR/userspace/wf_webimg.c $BASE_DIR/userspace/webeng.c $BASE_DIR/userspace/imgdec.c"; cflags="$cflags -I$BASE_DIR/include -I$TEST_DIR/unit/userspace" ;;
        test_wsearch_api.c) extra_src="$extra_src $BASE_DIR/userspace/wsearch_api.c $BASE_DIR/userspace/wsearch.c $BASE_DIR/userspace/wsearch_local.c $BASE_DIR/userspace/wf_entity.c"; cflags="$cflags -I$BASE_DIR/userspace" ;;
        test_lot153_deflate.c|test_lot154_zstream.c) extra_src="$extra_src $BASE_DIR/userspace/wf_deflate.c $BASE_DIR/userspace/wf_zstream.c $BASE_DIR/userspace/wf_inflate.c"; cflags="$cflags -I$BASE_DIR/userspace" ;;
        test_wf_http.c|test_lot154_upload.c) extra_src="$extra_src $BASE_DIR/userspace/wf_upload.c $BASE_DIR/userspace/wf_deflate.c $BASE_DIR/userspace/wf_x509.c $BASE_DIR/userspace/wf_http.c $BASE_DIR/userspace/wf_inflate.c $BASE_DIR/userspace/wf_dns.c $BASE_DIR/userspace/wf_tls.c $BASE_DIR/userspace/wf_fetch.c $BASE_DIR/userspace/wf_cache.c $BASE_DIR/userspace/wf_cookie.c $BASE_DIR/userspace/wf_html.c $BASE_DIR/userspace/wf_sitecss.c $BASE_DIR/userspace/wf_cssmath.c $BASE_DIR/userspace/wf_cssvar.c $BASE_DIR/userspace/wf_cssbg.c $BASE_DIR/userspace/wf_cssprop.c $BASE_DIR/userspace/wf_read.c $BASE_DIR/userspace/wf_score.c $BASE_DIR/userspace/wf_searchform.c $BASE_DIR/userspace/wf_article.c $BASE_DIR/userspace/wf_srcset.c $BASE_DIR/userspace/wf_entity.c $BASE_DIR/userspace/wf_form.c $BASE_DIR/kernel/aes_gcm.c $BASE_DIR/kernel/x25519.c" ;;
        test_wf_article.c) extra_src="$extra_src $BASE_DIR/userspace/wf_article.c $BASE_DIR/userspace/wf_entity.c" ;;
        test_lot86.c)
            extra_src="$extra_src $BASE_DIR/userspace/wf_nav.c $BASE_DIR/userspace/desk_cfg.c $BASE_DIR/userspace/wf_store.c $BASE_DIR/userspace/wf_blocks.c $BASE_DIR/userspace/wf_cookie.c $BASE_DIR/userspace/wf_cache.c $BASE_DIR/userspace/wf_fetch.c $BASE_DIR/userspace/wf_http.c $BASE_DIR/userspace/wf_dns.c $BASE_DIR/userspace/wf_tls.c $BASE_DIR/userspace/wf_inflate.c $BASE_DIR/userspace/wf_x509.c $BASE_DIR/userspace/wf_bn.c $BASE_DIR/userspace/wf_sha512.c $BASE_DIR/userspace/wf_ec.c $BASE_DIR/userspace/wf_p256.c $BASE_DIR/userspace/wf_aead.c $BASE_DIR/userspace/wf_rsa.c $BASE_DIR/userspace/wf_html.c $BASE_DIR/userspace/wf_sitecss.c $BASE_DIR/userspace/wf_cssmath.c $BASE_DIR/userspace/wf_cssvar.c $BASE_DIR/userspace/wf_cssbg.c $BASE_DIR/userspace/wf_cssprop.c $BASE_DIR/userspace/wf_read.c $BASE_DIR/userspace/wf_score.c $BASE_DIR/userspace/wf_searchform.c $BASE_DIR/userspace/wf_article.c $BASE_DIR/userspace/wf_srcset.c $BASE_DIR/userspace/wf_entity.c $BASE_DIR/userspace/wf_form.c $BASE_DIR/kernel/aes_gcm.c $BASE_DIR/kernel/x25519.c $BASE_DIR/kernel/sha256.c"
            cflags="$cflags -I$BASE_DIR/userspace -I$BASE_DIR/include"
            ;;
        test_lot86b.c)
            extra_src="$extra_src $BASE_DIR/userspace/wf_tabs.c $BASE_DIR/userspace/wf_autofill.c $BASE_DIR/userspace/wf_regdom.c $BASE_DIR/userspace/wf_idna.c $BASE_DIR/userspace/wf_compat.c $BASE_DIR/userspace/wf_feed.c $BASE_DIR/userspace/wf_robots.c"
            cflags="$cflags -I$BASE_DIR/userspace -I$BASE_DIR/include"
            ;;
        test_p2p_trend.c)
            extra_src="$extra_src $BASE_DIR/userspace/p2p_trend.c"
            cflags="$cflags -I$BASE_DIR/userspace"
            ;;
        test_lot87_web.c)
            extra_src="$extra_src $BASE_DIR/userspace/wf_compat.c"
            cflags="$cflags -I$BASE_DIR/userspace"
            ;;
        test_lot87_link.c|test_lot87_layer.c|test_lot87_revert.c)
            extra_src="$extra_src $BASE_DIR/userspace/wf_csslink.c $BASE_DIR/userspace/wf_sitecss.c $BASE_DIR/userspace/wf_cssmath.c $BASE_DIR/userspace/wf_cssvar.c $BASE_DIR/userspace/wf_cssbg.c $BASE_DIR/userspace/wf_cssprop.c $BASE_DIR/userspace/wf_http.c"
            cflags="$cflags -I$BASE_DIR/userspace"
            ;;
        test_lot87_fill.c|test_lot88_site.c|test_lot89_fillage.c|test_lot90_fill.c|test_lot90_fillgen.c|test_lot90_psl.c|test_lot91_fill.c|test_lot91_dst.c|test_lot91_dststore.c)
            extra_src="$extra_src $BASE_DIR/userspace/wf_autofill.c $BASE_DIR/userspace/wf_regdom.c $BASE_DIR/userspace/wf_idna.c $BASE_DIR/userspace/wf_formfill.c $BASE_DIR/userspace/wf_form.c $BASE_DIR/userspace/wf_http.c $BASE_DIR/userspace/wf_qstring.c $BASE_DIR/userspace/wf_entity.c"
            cflags="$cflags -I$BASE_DIR/userspace"
            ;;
        test_lot87_css.c|test_lot88_scope.c|test_lot89_scope2.c|test_lot88_props.c|test_lot89_cssmath.c|test_lot89_cssvar.c|test_lot89_elemvar.c|test_lot90_bgval.c|test_lot90_bgsheet.c|test_lot90_fontpx.c|test_lot90_reader.c|test_lot90_props.c|test_lot90_vars.c|test_lot90_scopegen.c|test_lot91_bgradial.c|test_lot91_bgbox.c|test_lot91_propsyn.c|test_lot91_calc.c|test_lot91_propmatch.c|test_lot91_proprule.c|test_lot91_reader.c|test_lot91_props.c|test_lot92_mathtype.c|test_lot92_matheval.c|test_lot92_compute.c|test_lot92_propsheet.c|test_lot92_props.c|test_lot92_bgrad.c|test_lot92_bgsheet.c|test_lot93_math.c|test_lot93_trig.c|test_lot93_powlog.c|test_lot93_mtype.c|test_lot93_nested.c|test_lot93_compute.c|test_lot93_propsheet.c|test_lot94_bgval.c|test_lot95_syntax.c|test_lot95_match.c|test_lot95_compute.c|test_lot95_sheet.c|test_lot95_props.c|test_lot96_bgval.c|test_lot96_reader.c|test_lot97_ease.c|test_lot97_interp.c|test_lot97_timing.c|test_lot97_sheet.c|test_lot97_reader.c|test_lot98_hsl.c|test_lot98_add.c|test_lot98_longs.c|test_lot98_sheet.c|test_lot98_reader.c|test_lot99_color.c|test_lot99_accum.c|test_lot99_timeline.c|test_lot99_sheet.c|test_lot99_reader.c|test_lot100_color.c|test_lot100_mix.c|test_lot100_paint.c|test_lot100_anim.c|test_lot100_reader.c|test_lot101_color.c|test_lot101_mix.c|test_lot101_tl.c|test_lot101_paint.c|test_lot101_scroll.c|test_lot101_reader.c|test_lot102_none.c|test_lot102_range.c|test_lot102_scope.c|test_lot102_sheet.c|test_lot102_reader.c|test_lot103_gamut.c|test_lot103_mix.c|test_lot103_hue.c|test_lot103_sheet.c|test_lot103_reader.c|test_lot104_view.c|test_lot104_parse.c|test_lot104_sheet.c|test_lot104_reader.c|test_lot105_overflow.c|test_lot105_sheet.c|test_lot105_reader.c|test_lot106_interp.c|test_lot106_sheet.c|test_lot106_reader.c|test_lot107_height.c|test_lot107_pad.c|test_lot107_interp.c|test_lot107_reader.c|test_lot108_width.c|test_lot108_xclock.c|test_lot108_rel.c|test_lot108_reader.c|test_lot109_math.c|test_lot109_box.c|test_lot109_pad.c|test_lot109_rel.c|test_lot109_ucol.c|test_lot109_reader.c|test_lot110_body.c|test_lot110_blen.c|test_lot110_op.c|test_lot110_reader.c|test_lot111_rel.c|test_lot111_op.c|test_lot111_lh.c|test_lot111_blen.c|test_lot111_pad.c|test_lot111_mix.c|test_lot111_reader.c|test_lot112_lh.c|test_lot112_dom.c|test_lot112_opk.c|test_lot112_ckf.c|test_lot112_font.c|test_lot112_unset.c|test_lot112_rkf.c|test_lot112_reader.c|test_lot116_mixbig.c|test_lot116_bodyw.c|test_lot116_unset.c|test_lot116_units.c|test_lot116_reader.c)
            extra_src="$extra_src $BASE_DIR/userspace/wf_sitecss.c $BASE_DIR/userspace/wf_cssmath.c $BASE_DIR/userspace/wf_cssvar.c $BASE_DIR/userspace/wf_cssbg.c $BASE_DIR/userspace/wf_cssprop.c"
            cflags="$cflags -I$BASE_DIR/userspace"
            ;;
        test_lot86c.c|test_lot91_engine.c|test_lot92_engine.c|test_lot93_engine.c|test_lot94_cells.c|test_lot94_sheet.c|test_lot94_accept.c|test_lot94_engine.c|test_lot96_cells.c|test_lot96_sheet.c|test_lot96_accept.c|test_lot96_engine.c|test_lot97_cells.c|test_lot97_engine.c|test_lot104_geom.c|test_lot104_engine.c|test_lot105_geom.c|test_lot105_engine.c|test_lot106_geom.c|test_lot106_engine.c|test_lot107_engine.c|test_lot107_flow.c|test_lot108_xflow.c|test_lot108_engine.c|test_lot109_flow.c|test_lot109_tall.c|test_lot110_geom.c|test_lot110_engine.c|test_lot109_engine.c|test_lot111_mflow.c|test_lot111_engine.c|test_lot112_lflow.c|test_lot112_engine.c|test_lot116_elh.c|test_lot116_emath.c|test_lot116_bflow.c|test_lot116_engine.c|test_lot117_units.c|test_lot117_fsize.c|test_lot117_umath.c|test_lot117_ulh.c|test_lot117_clamp.c|test_lot117_props.c|test_lot117_box.c|test_lot117_engine.c|test_lot118_engine.c|test_lot118_math.c|test_lot119_engine.c|test_lot120_engine.c|test_lot121_engine.c|test_lot122_engine.c|test_lot123_engine.c|test_lot124_engine.c|test_lot125_engine.c|test_lot126_engine.c|test_lot127_engine.c|test_lot128_engine.c|test_lot129_engine.c|test_lot130_engine.c|test_lot131_engine.c|test_lot132_engine.c|test_lot133_engine.c|test_lot134_engine.c|test_lot135_engine.c|test_lot136_engine.c|test_lot137_engine.c|test_lot138_engine.c|test_lot139_engine.c|test_lot140_engine.c|test_lot141_engine.c|test_lot142_engine.c|test_lot143_engine.c|test_lot144_engine.c|test_lot145_engine.c|test_lot146_engine.c|test_lot147_engine.c|test_lot148_engine.c|test_lot149_engine.c|test_lot150_engine.c|test_lot151_engine.c)
            extra_src="$extra_src $BASE_DIR/userspace/wf_sitecss.c $BASE_DIR/userspace/wf_cssmath.c $BASE_DIR/userspace/wf_cssvar.c $BASE_DIR/userspace/wf_cssbg.c $BASE_DIR/userspace/wf_cssprop.c $BASE_DIR/userspace/wf_formfill.c $BASE_DIR/userspace/wf_qstring.c $BASE_DIR/userspace/wf_autofill.c $BASE_DIR/userspace/wf_regdom.c $BASE_DIR/userspace/wf_idna.c $BASE_DIR/userspace/wf_form.c $BASE_DIR/userspace/wf_html.c $BASE_DIR/userspace/wf_entity.c $BASE_DIR/userspace/wf_http.c $BASE_DIR/userspace/wf_read.c $BASE_DIR/userspace/wf_score.c $BASE_DIR/userspace/wf_searchform.c $BASE_DIR/userspace/wf_article.c $BASE_DIR/userspace/wf_srcset.c $BASE_DIR/userspace/wf_fetch.c $BASE_DIR/userspace/wf_cache.c $BASE_DIR/userspace/wf_cookie.c $BASE_DIR/userspace/wf_dns.c $BASE_DIR/userspace/wf_tls.c $BASE_DIR/userspace/wf_inflate.c $BASE_DIR/userspace/wf_x509.c $BASE_DIR/userspace/wf_bn.c $BASE_DIR/userspace/wf_sha512.c $BASE_DIR/userspace/wf_ec.c $BASE_DIR/userspace/wf_p256.c $BASE_DIR/userspace/wf_aead.c $BASE_DIR/userspace/wf_rsa.c $BASE_DIR/kernel/aes_gcm.c $BASE_DIR/kernel/x25519.c $BASE_DIR/kernel/sha256.c $BASE_DIR/userspace/webeng.c $BASE_DIR/userspace/imgdec.c"
            cflags="$cflags -I$BASE_DIR/userspace -I$BASE_DIR/include"
            ;;
    esac
    if [ "$(basename "$test_file")" = "test_tokenizer.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/llm/gpt2_tokenizer.c"
    fi
    if [ "$(basename "$test_file")" = "test_gpt2_sample.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/llm/gpt2_sample.c"
    fi
    if [ "$(basename "$test_file")" = "test_gpt2_infer.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/llm/gpt2_infer.c $BASE_DIR/kernel/llm/gpt2_sample.c"
    fi
    if [ "$(basename "$test_file")" = "test_gpt2_generate.c" ]; then
        # FP32 generation core shared by the Ring 0 fallback and aiworker.
        extra_src="$extra_src $BASE_DIR/kernel/llm/gpt2_generate.c $BASE_DIR/kernel/llm/gpt2_infer.c $BASE_DIR/kernel/llm/gpt2_sample.c $BASE_DIR/kernel/llm/gpt2_tokenizer.c $BASE_DIR/kernel/llm/gpt2_model.c"
        cflags="$cflags -DMOHHDY_RING3"
    fi
    if [ "$(basename "$test_file")" = "test_gpt2_gguf_session.c" ]; then
        # GGUF 109/110 session shared by the Ring 0 fallback and aiworker.
        extra_src="$extra_src $BASE_DIR/kernel/llm/gpt2_gguf_session.c $BASE_DIR/kernel/llm/gpt2_generate.c $BASE_DIR/kernel/llm/gpt2_infer.c $BASE_DIR/kernel/llm/gpt2_sample.c $BASE_DIR/kernel/llm/gpt2_tokenizer.c $BASE_DIR/kernel/llm/gpt2_model.c"
        cflags="$cflags -DMOHHDY_RING3"
    fi
    if [ "$(basename "$test_file")" = "test_gpt2_gguf.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/fs/fat16.c $BASE_DIR/kernel/fs/fat32.c $BASE_DIR/kernel/llm/gpt2_gguf.c $BASE_DIR/kernel/llm/gpt2_gguf_loader.c $BASE_DIR/kernel/llm/gpt2_quant.c $BASE_DIR/kernel/llm/gpt2_sample.c"
    fi
    if [ "$(basename "$test_file")" = "test_gpt2_gguf_infer.c" ]; then
        # Host binary: the null-volume checks do not allocate the kernel snapshot.
        extra_src="$extra_src $BASE_DIR/kernel/fs/fat16.c $BASE_DIR/kernel/fs/fat32.c $BASE_DIR/kernel/llm/gpt2_gguf.c $BASE_DIR/kernel/llm/gpt2_gguf_loader.c $BASE_DIR/kernel/llm/gpt2_quant.c $BASE_DIR/kernel/llm/gpt2_gguf_infer.c $BASE_DIR/kernel/llm/gpt2_sample.c"
        cflags="$cflags -DMOHHDY_RING3"
    fi
    if [ "$(basename "$test_file")" = "test_gpt2_quant.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/llm/gpt2_quant.c"
    fi
    if [ "$(basename "$test_file")" = "test_fat16.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/fs/fat16.c $BASE_DIR/kernel/fs/fat32.c $BASE_DIR/kernel/llm/gpt2_gguf.c $BASE_DIR/kernel/llm/gpt2_gguf_loader.c $BASE_DIR/kernel/llm/gpt2_quant.c $BASE_DIR/kernel/llm/gpt2_sample.c"
    fi
    if [ "$(basename "$test_file")" = "test_gfx_wm.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/gfx_wm.c"
    fi
    if [ "$(basename "$test_file")" = "test_line_edit.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/line_edit.c"
    fi
    if [ "$(basename "$test_file")" = "test_gfx_term.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/gfx_term.c $BASE_DIR/kernel/gfx_wm.c"
    fi
    if [ "$(basename "$test_file")" = "test_vga_console.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/vga_console.c"
    fi
    if [ "$(basename "$test_file")" = "test_umalloc.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/umalloc.c"
        cflags="$cflags -I$BASE_DIR/userspace"
    fi
    if [ "$(basename "$test_file")" = "test_user_heap.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/user_heap.c"
    fi
    if [ "$(basename "$test_file")" = "test_wsearch.c" ]; then
        extra_src="$extra_src $BASE_DIR/userspace/wsearch.c"
    fi
    if [ "$(basename "$test_file")" = "test_arm_portable.c" ]; then
        extra_src="$extra_src $BASE_DIR/arch/arm/arm_portable.c $BASE_DIR/kernel/aes_gcm.c $BASE_DIR/kernel/edid.c $BASE_DIR/userspace/p2p_flow.c $BASE_DIR/userspace/p2p_pace.c $BASE_DIR/userspace/p2p_rtx.c $BASE_DIR/userspace/p2p_bwe.c $BASE_DIR/userspace/p2p_trend.c $BASE_DIR/userspace/wf_aead.c $BASE_DIR/userspace/wf_regdom.c $BASE_DIR/userspace/wf_idna.c $BASE_DIR/userspace/osui_frame.c $BASE_DIR/userspace/plat_form.c $BASE_DIR/userspace/p2p_shape.c"
        cflags="$cflags -I$BASE_DIR/kernel -I$BASE_DIR/userspace -I$BASE_DIR/include"
    fi
    if [ "$(basename "$test_file")" = "test_edid.c" ] || [ "$(basename "$test_file")" = "test_edid_cea.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/edid.c"
    fi
    if [ "$(basename "$test_file")" = "test_lot157_argv.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/exec_args.c"
    fi
    if [ "$(basename "$test_file")" = "test_out_capture.c" ] || [ "$(basename "$test_file")" = "test_lot157_stdin.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/out_capture.c"
    fi
    if [ "$(basename "$test_file")" = "test_lot158_pipe.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/pipe.c"
    fi
    if [ "$(basename "$test_file")" = "test_gfx_desktop.c" ] || [ "$(basename "$test_file")" = "test_lot90_title.c" ] || [ "$(basename "$test_file")" = "test_lot115_chrome.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/gfx_desktop.c $BASE_DIR/kernel/gfx_fb.c $BASE_DIR/kernel/edid.c $BASE_DIR/kernel/clipboard.c $BASE_DIR/kernel/gfx_wm.c $BASE_DIR/kernel/gfx_term.c $BASE_DIR/kernel/pci_service.c $BASE_DIR/kernel/input/usb_tablet.c"
    fi
    if [ "$(basename "$test_file")" = "test_ipc.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/ipc.c"
    fi
    if [ "$(basename "$test_file")" = "test_service_registry.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/service_registry.c"
    fi
    if [ "$(basename "$test_file")" = "test_net_tls_record.c" ] || [ "$(basename "$test_file")" = "test_tls_rsa_handshake.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/net_tls_record.c"
        extra_src="$extra_src $BASE_DIR/kernel/sha256.c"
        extra_src="$extra_src $BASE_DIR/kernel/aes_gcm.c"
        extra_src="$extra_src $BASE_DIR/kernel/x509_der.c"
        extra_src="$extra_src $BASE_DIR/kernel/rsa_verify.c $BASE_DIR/kernel/bigint.c $BASE_DIR/kernel/ecdsa_p256.c"
    fi
    if [ "$(basename "$test_file")" = "test_aes_gcm.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/aes_gcm.c"
    fi
    if [ "$(basename "$test_file")" = "test_bigint.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/bigint.c"
    fi
    case "$(basename "$test_file")" in
        test_net_tls_record.c|test_tls_rsa_handshake.c|test_net_tcp.c|test_net_http_tls.c|test_ne2k.c)
            extra_src="$extra_src $BASE_DIR/kernel/x25519.c" ;;
    esac
    if [ "$(basename "$test_file")" = "test_ecdsa_p256.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/ecdsa_p256.c $BASE_DIR/kernel/bigint.c"
    fi
    if [ "$(basename "$test_file")" = "test_x25519.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/x25519.c $BASE_DIR/kernel/bigint.c"
    fi
    if [ "$(basename "$test_file")" = "test_rsa_verify.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/rsa_verify.c $BASE_DIR/kernel/bigint.c"
    fi
    if [ "$(basename "$test_file")" = "test_x509_der.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/x509_der.c"
        extra_src="$extra_src $BASE_DIR/kernel/sha256.c"
        extra_src="$extra_src $BASE_DIR/kernel/rsa_verify.c $BASE_DIR/kernel/bigint.c $BASE_DIR/kernel/ecdsa_p256.c"
    fi
    if [ "$(basename "$test_file")" = "test_sha256.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/sha256.c"
    fi
    if [ "$(basename "$test_file")" = "test_fat32.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/fs/fat32.c"
    fi
    if [ "$(basename "$test_file")" = "test_rtc.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/rtc.c"
    fi
    if [ "$(basename "$test_file")" = "test_net_socket.c" ] || [ "$(basename "$test_file")" = "test_net_llm_socket.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/net_socket.c"
        extra_src="$extra_src $BASE_DIR/kernel/x25519.c"
    fi
    if [ "$(basename "$test_file")" = "test_net_llm_socket.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/net_llm_socket.c"
    fi
    if [ "$(basename "$test_file")" = "test_net_socket.c" ] || [ "$(basename "$test_file")" = "test_net_llm_socket.c" ] || [ "$(basename "$test_file")" = "test_net_tcp.c" ] || [ "$(basename "$test_file")" = "test_net_http_tls.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/net_tcp.c"
        extra_src="$extra_src $BASE_DIR/kernel/net_tls_record.c"
        extra_src="$extra_src $BASE_DIR/kernel/sha256.c"
        extra_src="$extra_src $BASE_DIR/kernel/aes_gcm.c"
        extra_src="$extra_src $BASE_DIR/kernel/x509_der.c"
        extra_src="$extra_src $BASE_DIR/kernel/rsa_verify.c $BASE_DIR/kernel/bigint.c $BASE_DIR/kernel/ecdsa_p256.c"
    fi
    if [ "$(basename "$test_file")" = "test_net_llm_socket.c" ] || [ "$(basename "$test_file")" = "test_net_tcp.c" ] || [ "$(basename "$test_file")" = "test_net_http_tls.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/net_http_tls.c"
    fi
    if [ "$(basename "$test_file")" = "test_net_dns.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/net_dns.c"
    fi
    if [ "$(basename "$test_file")" = "test_net_ipv4_udp.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/net_ipv4_udp.c"
    fi
    if [ "$(basename "$test_file")" = "test_net_dhcp.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/net_dhcp.c"
    fi
    if [ "$(basename "$test_file")" = "test_lot89_ne2k_ring.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/ne2k_hw.c"
    fi
    if [ "$(basename "$test_file")" = "test_lot90_rxq.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/ne2k_hw.c $BASE_DIR/userspace/net_rxq.c"
    fi
    if [ "$(basename "$test_file")" = "test_ne2k.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/ne2k.c $BASE_DIR/kernel/ne2k_hw.c $BASE_DIR/kernel/net_socket.c $BASE_DIR/kernel/net_llm_socket.c $BASE_DIR/kernel/rtc.c"
        extra_src="$extra_src $BASE_DIR/kernel/net_nic.c"
        extra_src="$extra_src $BASE_DIR/kernel/net_ethernet_arp.c"
        extra_src="$extra_src $BASE_DIR/kernel/net_ipv4_udp.c"
        extra_src="$extra_src $BASE_DIR/kernel/net_dhcp.c"
        extra_src="$extra_src $BASE_DIR/kernel/net_dns.c"
        extra_src="$extra_src $BASE_DIR/kernel/net_tcp.c"
        extra_src="$extra_src $BASE_DIR/kernel/net_tls_record.c $BASE_DIR/kernel/net_http_tls.c"
        extra_src="$extra_src $BASE_DIR/kernel/sha256.c"
        extra_src="$extra_src $BASE_DIR/kernel/aes_gcm.c"
        extra_src="$extra_src $BASE_DIR/kernel/x509_der.c"
        extra_src="$extra_src $BASE_DIR/kernel/rsa_verify.c $BASE_DIR/kernel/bigint.c $BASE_DIR/kernel/ecdsa_p256.c"
    fi
    if [ "$(basename "$test_file")" = "test_pci.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/pci.c"
    fi
    if [ "$(basename "$test_file")" = "test_net_nic.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/net_nic.c"
    fi
    if [ "$(basename "$test_file")" = "test_net_ethernet_arp.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/net_ethernet_arp.c"
    fi
    if [ "$(basename "$test_file")" = "test_gpt2_gguf_bounds.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/llm/gpt2_gguf.c"
    fi
    if [ "$(basename "$test_file")" = "test_pci_service.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/pci_service.c"
    fi
    if [ "$(basename "$test_file")" = "test_device_service.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/device_service.c"
    fi
    if [ "$(basename "$test_file")" = "test_arm_mmu.c" ]; then
        extra_src="$extra_src $BASE_DIR/arch/arm/arm_mmu.c"
    fi
    if [ "$(basename "$test_file")" = "test_usb_dma.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/usb_dma.c $BASE_DIR/kernel/io_bitmap.c"
    fi
    if [ "$(basename "$test_file")" = "test_io_bitmap.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/io_bitmap.c"
    fi
    if [ "$(basename "$test_file")" = "test_ata_job.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/ata_job.c"
    fi
    # Tranche 4 suite: FS op slot/mirror + shared FAT/overlay codec/dispatch.
    if [ "$(basename "$test_file")" = "test_ata_fsop.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/ata_fsop.c $BASE_DIR/kernel/fs/fsop_exec.c"
        extra_src="$extra_src $BASE_DIR/kernel/fs/fat16.c $BASE_DIR/kernel/fs/fat32.c"
    fi
    # Tranche 5 slices 2-3: net relay (pure) and wire bookkeeping/demux.
    if [ "$(basename "$test_file")" = "test_net_relay.c" ] || [ "$(basename "$test_file")" = "test_net_wire.c" ] || [ "$(basename "$test_file")" = "test_net_stack_exec.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/net_relay.c $BASE_DIR/kernel/net_socket.c $BASE_DIR/kernel/net_tcp.c"
        extra_src="$extra_src $BASE_DIR/kernel/net_tls_record.c $BASE_DIR/kernel/sha256.c $BASE_DIR/kernel/aes_gcm.c"
        extra_src="$extra_src $BASE_DIR/kernel/x509_der.c $BASE_DIR/kernel/x25519.c $BASE_DIR/kernel/rsa_verify.c"
        extra_src="$extra_src $BASE_DIR/kernel/bigint.c $BASE_DIR/kernel/ecdsa_p256.c"
    fi
    if [ "$(basename "$test_file")" = "test_net_nic_owner.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/net_nic_owner.c"
    fi
    if [ "$(basename "$test_file")" = "test_net_wire.c" ] || [ "$(basename "$test_file")" = "test_net_stack_exec.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/net_wire.c $BASE_DIR/kernel/ne2k.c $BASE_DIR/kernel/ne2k_hw.c $BASE_DIR/kernel/net_llm_socket.c"
        extra_src="$extra_src $BASE_DIR/kernel/rtc.c $BASE_DIR/kernel/net_nic.c $BASE_DIR/kernel/net_ethernet_arp.c"
        extra_src="$extra_src $BASE_DIR/kernel/net_ipv4_udp.c $BASE_DIR/kernel/net_dhcp.c $BASE_DIR/kernel/net_dns.c"
        extra_src="$extra_src $BASE_DIR/kernel/net_http_tls.c"
    fi
    if [ "$(basename "$test_file")" = "test_net_stack_exec.c" ]; then
        extra_src="$extra_src $BASE_DIR/kernel/net_stack_exec.c $BASE_DIR/kernel/net_llm_client.c $BASE_DIR/kernel/net_p2p.c $BASE_DIR/kernel/net_tls_server.c $BASE_DIR/kernel/net_nic_owner.c"
    fi
    
    # Compiler
    local fw_src="$TEST_DIR/framework/unity.c $TEST_DIR/framework/test_kernel.c $TEST_DIR/framework/kernel_mocks.c"
    local link_src="$extra_src $fw_src"
    # Lot 156: under make coverage the shared sources (webeng.c alone is
    # about a minute at -O0 with --coverage) were compiled again for every
    # test. Each one is now compiled once per set of flags into
    # build/objcache and linked; the .gcda of a shared object merges the
    # counts of every test that runs it (libgcov locks the file), which
    # is what gcov_host_summary.py did across copies. TEST_OBJ_CACHE=0
    # turns it off.
    if [ "${ENABLE_COVERAGE:-0}" = "1" ] && [ "${TEST_OBJ_CACHE:-1}" = "1" ]; then
        link_src=""
        local src obj
        for src in $extra_src $fw_src; do
            obj=$(cached_object "$src" "$cflags") || { echo "Compilation failed for $test_name ($src)" >> "$RESULTS_FILE"; return 2; }
            link_src="$link_src $obj"
        done
    fi
    echo "${TEST_CC:-gcc} $cflags -o \"$test_binary\" \"$test_file\" $link_src" >> "$RESULTS_FILE"
    if ${TEST_CC:-gcc} $cflags -o "$test_binary" "$test_file" $link_src $extra_libs 2>> "$RESULTS_FILE"; then
        # Exécuter le test
        local test_output
        # TEST_RUNNER lets a non-x86 host run the i386 ELF (for example
        # TEST_RUNNER="qemu-i386 -L /usr/i686-linux-gnu" on arm64). Empty on x86.
        if test_output=$(${TEST_RUNNER:-} "$test_binary" 2>&1); then
            echo "$test_output" >> "$RESULTS_FILE"
            printf '%s\n' "$test_output" > "$RESULTS_FILE.out"
            return 0
        else
            echo "Test: $test_name" >> "$RESULTS_FILE"
            echo "$test_output" >> "$RESULTS_FILE"
            echo "---" >> "$RESULTS_FILE"
            printf '%s\n' "$test_output" > "$RESULTS_FILE.out"
            return 1
        fi
    else
        echo "Compilation failed for $test_name" >> "$RESULTS_FILE"
        return 2
    fi
}

# cached_object SRC CFLAGS: prints build/objcache/<key>.o, compiling it
# once (the first worker holds a mkdir lock, the others wait for it).
cached_object() {
    local src=$1 flags=$2 key dir obj
    dir="$BUILD_DIR/objcache"
    mkdir -p "$dir"
    key=$(printf "%s|%s|%s" "$flags" "$src" "$(stat -c %Y:%s "$src")" | md5sum | cut -c1-16)
    obj="$dir/$(basename "$src" .c)-$key.o"
    while [ ! -f "$obj.done" ]; do
        if mkdir "$obj.lock" 2>/dev/null; then
            if [ ! -f "$obj.done" ]; then
                if ${TEST_CC:-gcc} $flags -c -o "$obj" "$src" 2>> "$RESULTS_FILE"; then
                    : > "$obj.done"
                else
                    rmdir "$obj.lock"
                    return 1
                fi
            fi
            rmdir "$obj.lock"
        else
            sleep 0.2
        fi
    done
    printf '%s\n' "$obj"
}

# Worker: one test in a subshell, its log part and return code in $PAR_DIR.
start_test() {
    local test_file=$1 test_name=$2 test_type=$3 rc=0
    local part="$PAR_DIR/$test_name"
    local t0
    t0=$(date +%s%N)
    : > "$part.log"
    ( RESULTS_FILE="$part.log"; set +e; run_test_body "$test_file" "$test_name" "$test_type"; echo $? > "$part.rc" ) || true
    # compile + run time in ms, for TEST_SLOWEST (see run_test_category)
    echo $(( ($(date +%s%N) - t0) / 1000000 )) > "$part.ms"
}

# Collector: prints the PASS/FAIL line, appends the log part to the results
# file and updates the counters, in discovery order (same output as the old
# sequential runner). Returns the test's code.
collect_test() {
    local test_name=$1
    local part="$PAR_DIR/$test_name"
    local rc
    rc=$(cat "$part.rc" 2>/dev/null || echo 2)
    echo -n "Running $test_name... "
    cat "$part.log" >> "$RESULTS_FILE"
    case "$rc" in
        0)
            echo -e "${GREEN}PASS${NC}"
            add_unity_counts "$(cat "$part.log.out" 2>/dev/null)" pass
            ;;
        1)
            echo -e "${RED}FAIL${NC}"
            add_unity_counts "$(cat "$part.log.out" 2>/dev/null)" fail
            ;;
        *)
            echo -e "${YELLOW}COMPILATION_ERROR${NC}"
            # A test that does not build is a failure, not a skip: otherwise a
            # broken test silently drops out of make test-all.
            TOTAL_TESTS=$((TOTAL_TESTS + 1))
            FAILED_TESTS=$((FAILED_TESTS + 1))
            rc=2
            ;;
    esac
    rm -f "$part.log" "$part.log.out" "$part.rc"
    return "$rc"
}

# Sequential form kept for callers that run one test.
run_test() {
    start_test "$@"
    collect_test "$2"
}

# Fonction pour exécuter une catégorie de tests
run_test_category() {
    local category=$1
    local description=$2
    
    print_header "$description"
    
    local category_passed=0
    local category_failed=0
    local category_total=0
    
    # Every test of the category is compiled and run by up to TEST_JOBS
    # workers (each test has its own binary, log part and .gcda names), then
    # collected in discovery order. TEST_JOBS=1 is the old sequential run.
    local names=()
    local running=0
    # The longest tests start first (longest-processing-time order), so
    # the last workers do not wait on one long test started late; the
    # results are still collected in discovery order (same output).
    # Measured with TEST_SLOWEST under make coverage (Lot 156).
    local slow_first="test_webeng test_lot154_zjs test_lot154_gc test_lot156_atoms test_lot154_sb test_osui_gui test_lot152_pk test_lot115_layout test_lot117_box test_lot104_geom test_lot108_xflow test_lot107_flow test_x25519 test_gfx_desktop test_x509_der"
    local ordered=() f
    for f in $slow_first; do
        [ -f "$TEST_DIR/$category/$f.c" ] && ordered+=("$TEST_DIR/$category/$f.c")
    done
    for test_file in "$TEST_DIR/$category"/*.c; do
        case " $slow_first " in *" $(basename "$test_file" .c) "*) ;; *) ordered+=("$test_file") ;; esac
    done
    for test_file in "$TEST_DIR/$category"/*.c; do
        [ -f "$test_file" ] && names+=("$(basename "$test_file" .c)")
    done
    for test_file in "${ordered[@]}"; do
        if [ -f "$test_file" ]; then
            local test_name=$(basename "$test_file" .c)
            if [ "$TEST_JOBS" -le 1 ]; then
                start_test "$test_file" "$test_name" "$category"
            else
                start_test "$test_file" "$test_name" "$category" &
                running=$((running + 1))
                if [ "$running" -ge "$TEST_JOBS" ]; then
                    wait -n || true
                    running=$((running - 1))
                fi
            fi
        fi
    done
    wait || true
    local test_name
    # TEST_SLOWEST=N prints the N slowest tests of the category (compile
    # and run, ms): the critical path of a parallel run
    if [ "${TEST_SLOWEST:-0}" -gt 0 ] 2>/dev/null; then
        for test_name in "${names[@]}"; do
            echo "$(cat "$PAR_DIR/$test_name.ms" 2>/dev/null || echo 0) $test_name"
        done | sort -rn | head -n "$TEST_SLOWEST" | sed 's/^/[slowest] /'
        for test_name in "${names[@]}"; do cat "$PAR_DIR/$test_name.ms" 2>/dev/null || echo 0; done |
            awk '{ t += $1 } END { printf "[slowest] sum %d ms over %d tests\n", t, NR }'
    fi
    for test_name in "${names[@]}"; do
        category_total=$((category_total + 1))
        if collect_test "$test_name"; then
            category_passed=$((category_passed + 1))
        else
            category_failed=$((category_failed + 1))
        fi
    done
    
    echo ""
    if [ $category_total -eq 0 ]; then
        print_warning "No tests found in $category"
    else
        echo "Category Results: $category_passed/$category_total passed"
        if [ $category_failed -gt 0 ]; then
            print_error "$category_failed tests failed in $category"
        else
            print_success "All tests passed in $category"
        fi
    fi
    echo ""
}

# Couverture : ce lanceur ne mesure rien (pas d'instrumentation gcov/lcov).
# Les anciens pourcentages 85/72/78 etaient des constantes codees en dur ; ils
# ont ete retires pour ne plus afficher de mesure inventee.
generate_coverage_report() {
    print_header "Code Coverage Analysis"

    if [ "${ENABLE_COVERAGE:-0}" = "1" ]; then
        echo "Coverage: --coverage is on for this runner. The line percentage is printed by scripts/gcov_host_summary.py."
    else
        echo "Coverage: not measured (no gcov/lcov instrumentation in this runner)."
        echo "No percentage is reported; see test counts above for what was run."
    fi

    echo ""
}

# Fonction pour nettoyer les anciens fichiers de test
cleanup_old_files() {
    print_header "Cleanup"
    
    # Nettoyer les anciens binaires de test
    rm -f "$BUILD_DIR"/test_*
    
    # Nettoyer les anciens logs (garder les 5 derniers)
    ls -t "$LOG_DIR"/test_results_*.log 2>/dev/null | tail -n +6 | xargs rm -f 2>/dev/null || true
    
    print_success "Cleanup completed"
    echo ""
}

# Fonction principale
main() {
    local start_time=$(date +%s)
    
    echo "Starting test suite at $(date)"
    echo "Results will be logged to: $RESULTS_FILE"
    echo ""
    
    # Initialiser le fichier de résultats
    echo "MOHHDY Test Suite Results - $(date)" > "$RESULTS_FILE"
    echo "=========================================" >> "$RESULTS_FILE"
    echo "" >> "$RESULTS_FILE"
    
    # Nettoyer les anciens fichiers
    cleanup_old_files
    
    # Exécuter les différentes catégories de tests
    
    # 1. Tests unitaires kernel
    run_test_category "unit/kernel" "Unit Tests - Kernel Modules"
    
    # 2. Tests unitaires userspace
    run_test_category "unit/userspace" "Unit Tests - Userspace Modules"
    
    # 3. Tests unitaires filesystem
    run_test_category "unit/fs" "Unit Tests - Filesystem Modules"
    
    # 4. Tests d'intégration
    run_test_category "integration" "Integration Tests"
    
    # 5. Tests système
    run_test_category "system" "System Tests"
    
    # 6. Tests de performance
    run_test_category "performance" "Performance Tests"
    
    # 7. Tests de robustesse
    run_test_category "robustness" "Robustness Tests"
    
    # Générer le rapport de couverture
    generate_coverage_report
    
    # Calculer le temps d'exécution
    local end_time=$(date +%s)
    local duration=$((end_time - start_time))
    
    # Afficher le résumé final
    print_header "Final Results Summary"
    echo "Total Tests: $TOTAL_TESTS"
    echo "Passed: $PASSED_TESTS"
    echo "Failed: $FAILED_TESTS" 
    echo "Skipped: $SKIPPED_TESTS"
    echo "Execution Time: ${duration}s"
    echo ""
    
    # Écrire le résumé dans le fichier de log
    echo "" >> "$RESULTS_FILE"
    echo "=========================================" >> "$RESULTS_FILE"
    echo "FINAL SUMMARY" >> "$RESULTS_FILE"
    echo "=========================================" >> "$RESULTS_FILE"
    echo "Total Tests: $TOTAL_TESTS" >> "$RESULTS_FILE"
    echo "Passed: $PASSED_TESTS" >> "$RESULTS_FILE"
    echo "Failed: $FAILED_TESTS" >> "$RESULTS_FILE"
    echo "Skipped: $SKIPPED_TESTS" >> "$RESULTS_FILE"
    echo "Execution Time: ${duration}s" >> "$RESULTS_FILE"
    echo "Completed at: $(date)" >> "$RESULTS_FILE"
    
    # Déterminer le code de sortie
    if [ $FAILED_TESTS -eq 0 ]; then
        print_success "All tests completed successfully!"
        echo ""
        echo "Detailed results: $RESULTS_FILE"
        exit 0
    else
        print_error "Some tests failed!"
        echo ""
        echo "Check detailed results: $RESULTS_FILE"
        exit 1
    fi
}

# Options de ligne de commande
case "${1:-}" in
    --quick)
        print_header "Quick Test Mode"
        echo "Running only critical tests..."
        run_test_category "unit/kernel" "Critical Kernel Tests"
        ;;
    --kernel-only)
        print_header "Kernel Tests Only"
        run_test_category "unit/kernel" "Kernel Unit Tests"
        ;;
    --userspace-only)
        print_header "Userspace Tests Only" 
        run_test_category "unit/userspace" "Userspace Unit Tests"
        ;;
    --integration)
        print_header "Integration Tests Only"
        run_test_category "integration" "Integration Tests"
        ;;
    --performance)
        print_header "Performance Tests Only"
        run_test_category "performance" "Performance Tests"
        ;;
    --help)
        echo "Usage: $0 [option]"
        echo ""
        echo "Options:"
        echo "  --quick           Run only critical tests"
        echo "  --kernel-only     Run only kernel tests" 
        echo "  --userspace-only  Run only userspace tests"
        echo "  --integration     Run only integration tests"
        echo "  --performance     Run only performance tests"
        echo "  --help            Show this help"
        echo ""
        echo "Default: Run all tests"
        exit 0
        ;;
    "")
        # Mode par défaut - tous les tests
        main
        ;;
    *)
        echo "Unknown option: $1"
        echo "Use --help for usage information"
        exit 1
        ;;
esac
