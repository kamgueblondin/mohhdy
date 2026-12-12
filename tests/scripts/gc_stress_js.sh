#!/bin/bash
# Lot 154: the JavaScript engine's host tests again, with a collection
# inside running scripts every N allocations (-DJS_GC_RUN_STRESS=N) and
# freed blocks poisoned (-DJS_GC_RUN_POISON), so a block the engine still
# uses but the collector did not see as live shows up as a wrong value or
# a crash. Same expectations as make test-all: nothing is relaxed.
# Usage: tests/scripts/gc_stress_js.sh [N] [test names...]
set -u
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BASE="$(cd "$SCRIPT_DIR/../.." && pwd)"
N="${1:-97}"
shift || true
U="$BASE/userspace"
OUT="$BASE/build/gcstress"
mkdir -p "$OUT"
ENGINE="wf_jsnum wf_jsrt wf_jsparse wf_jsrun wf_jslib wf_jslib2 wf_jsre wf_jsco wf_jssym wf_jsweak wf_jsproxy wf_jsu16 wf_jsgc wf_jsatom wf_jstyped wf_jstext wf_jsintl wf_jstz wf_jscrypto wf_jsblob wf_jssubtle wf_jsbn wf_jsec wf_jsed wf_jsrsa wf_jsasn1 wf_jsstream wf_jsabort wf_jsiter wf_deflate wf_zstream wf_inflate"
PAGE="wf_jsdom wf_jsmo wf_entity wf_jsnet wf_jssri wf_jsapi wf_jshist wf_http wf_jsweb umalloc"
# test_lot115_gc is not here: it counts collections and checks the coroutine
# bound between runs, which a collection every N allocations changes by
# design (it runs in make test-all as before).
ENGINE_TESTS="test_lot113_js test_lot114_async test_lot115_lang test_lot115_weak test_lot115_proxy test_lot115_agen test_lot150_typed test_lot150_text test_lot150_blob test_lot151_stream test_lot152_stream test_lot153_iter test_lot153_abort test_lot153_transfer test_lot153_stream test_lot153_zip test_lot154_gc test_lot154_sb"
PAGE_TESTS="test_lot114_page test_lot114_api test_lot114_hist test_lot115_compat test_lot150_mo test_lot151_page test_lot152_page test_lot153_page test_lot154_page"
if [ $# -gt 0 ]; then LIST="$*"; else LIST="$ENGINE_TESTS $PAGE_TESTS"; fi
fail=0
pass=0
for t in $LIST; do
    f="$BASE/tests/unit/userspace/$t.c"
    [ -f "$f" ] || { echo "skip $t (no file)"; continue; }
    src="$BASE/fs/overlay.c"
    for x in $ENGINE; do src="$src $U/$x.c"; done
    case " $PAGE_TESTS " in *" $t "*) for x in $PAGE; do src="$src $U/$x.c"; done ;; esac
    if ! gcc -m32 -O1 -msse2 -mfpmath=sse -std=c99 -DKERNEL_TEST=1 -DJS_GC_RUN_STRESS="$N" -DJS_GC_RUN_POISON=1 \
        -I"$BASE/tests" -I"$BASE" -I"$BASE/kernel" -I"$BASE/include" -I"$U" -w \
        -o "$OUT/$t" "$f" $src "$BASE/tests/framework/unity.c" "$BASE/tests/framework/test_kernel.c" \
        "$BASE/tests/framework/kernel_mocks.c" 2> "$OUT/$t.cc.log"; then
        echo "FAIL $t (build, see $OUT/$t.cc.log)"; fail=$((fail + 1)); continue
    fi
    if (cd "$BASE" && "$OUT/$t" > "$OUT/$t.log" 2>&1) && grep -q "^0 Failures\|Tests Failed: 0" "$OUT/$t.log"; then
        echo "ok   $t ($(grep -m1 -o '[0-9]* Tests' "$OUT/$t.log"))"; pass=$((pass + 1))
    else
        echo "FAIL $t (see $OUT/$t.log)"; tail -5 "$OUT/$t.log"; fail=$((fail + 1))
    fi
done
echo "gc stress N=$N: $pass passed, $fail failed"
[ "$fail" -eq 0 ]
