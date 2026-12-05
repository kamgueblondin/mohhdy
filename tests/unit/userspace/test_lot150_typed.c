/* Lot 150 (US-031): ArrayBuffer, the nine typed arrays and DataView in
 * the JavaScript subset (wf_jstyped.c), on the host. A buffer keeps its
 * bytes in one JK_LEAF block of the arena (at most 1 MiB, and never the
 * last 64 KiB of the arena); a view keeps its buffer, offset, length and
 * element kind. Elements are read and written through the integer-indexed
 * hooks of wf_jsrt.c (get, put, has, delete, own keys); Float32 goes
 * through an integer-only binary32 conversion (no FPU). The cases compare
 * the console lines joined with '|' with what node v24 prints for the
 * same source (expectations produced by node); the console of the guest
 * prints on one line, so the cases print a long array with join(). The
 * last tests check the binary32 rounding bit by bit, the buffer limits
 * and that buffers no script holds come back to the arena. */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "wf_jsi.h"

#define ARENA (3u * 1024u * 1024u)
static unsigned char g_mem[ARENA];
static js_vm_t g_vm;
static char g_out[8192];

static void fresh(void) { TEST_ASSERT_EQUAL(0, js_init(&g_vm, g_mem, ARENA)); }

static const char *run(const char *src) {
    int rc, n, i, k = 0;
    const char *log;
    js_log_clear(&g_vm);
    js_set_budget(&g_vm, 6000000u);
    rc = js_eval(&g_vm, src, (int)strlen(src), 0);
    if (rc == JS_OK) {
        js_set_budget(&g_vm, 6000000u);
        rc = js_run_jobs(&g_vm);
    }
    log = js_log_text(&g_vm, &n);
    while (n > 0 && log[n - 1] == '\n') n--;
    for (i = 0; i < n && k < (int)sizeof(g_out) - 1; i++) g_out[k++] = log[i] == '\n' ? '|' : log[i];
    g_out[k] = 0;
    if (rc != JS_OK) snprintf(g_out + k, sizeof(g_out) - (size_t)k, "!%s", js_last_error(&g_vm));
    return g_out;
}

typedef struct { const char *src, *want; } acase_t;

static void run_cases(const acase_t *c) {
    int i;
    for (i = 0; c[i].src; i++) {
        const char *got;
        fresh();
        got = run(c[i].src);
        if (strcmp(got, c[i].want) != 0) printf("  case %d: %s\n    got  %s\n    want %s\n", i, c[i].src, got, c[i].want);
        TEST_ASSERT_EQUAL_STRING(c[i].want, got);
    }
}

/* run, then collect (the collector only runs between runs); a broken
 * heap walk shows in the output */
static const char *run_gc(const char *src) {
    const char *r = run(src);
    int ck;
    js_gc(&g_vm);
    ck = js_gc_check(&g_vm);
    if (ck != 0) snprintf(g_out + strlen(g_out), sizeof(g_out) - strlen(g_out), "!heap %d", ck);
    return r;
}

static const acase_t k_typed_ctor[] = {
    { "const a = new Int8Array([127, 128, -129, 1.9, -1.9, NaN]); console.log(a, a.length, a.byteLength, Int8Array.BYTE"
      "S_PER_ELEMENT)",
      "Int8Array(6) [ 127, -128, 127, 1, -1, 0 ] 6 6 1" },
    { "const b = new Uint8ClampedArray([300, -5, 1.5, 2.5, 3.5, NaN, Infinity]); console.log(b.join(), b.length)",
      "255,0,2,2,4,0,255 7" },
    { "console.log(new Uint16Array([65536, -1, 70000]), new Int16Array([32768, -32769]), new Uint32Array([-1, 429496729"
      "6.5]), new Int32Array([2147483648, -2147483649]))",
      "Uint16Array(3) [ 0, 65535, 4464 ] Int16Array(2) [ -32768, 32767 ] Uint32Array(2) [ 4294967295, 0 ] Int32Array(2)"
      " [ -2147483648, 2147483647 ]" },
    { "console.log(new Float64Array([0.1, -0, NaN, Infinity, 1e300]), new Float32Array([1e40, -1e-50, 16777217, "
      "3.4028234663852886e38]))",
      "Float64Array(5) [ 0.1, -0, NaN, Infinity, 1e+300 ] Float32Array(4) [ Infinity, -0, 16777216, 3.4028234663852886e"
      "+38 ]" },
    { "const buf = new ArrayBuffer(16); const u8 = new Uint8Array(buf, 4, 8); const u32 = new Uint32Array(buf); "
      "u32[1] = 0x01020304; console.log(u8[0], u8[3], u8.byteOffset, u8.length, u8.buffer === buf, buf.byteLength)",
      "4 1 4 8 true 16" },
    { "const t = new Uint8Array(4); console.log(t, new Uint8Array(new Uint16Array([258, 3])), Uint8Array.from('123'), "
      "Uint8Array.of(1, 2, 3), Int16Array.from([1, 2], x => x * 10))",
      "Uint8Array(4) [ 0, 0, 0, 0 ] Uint8Array(2) [ 2, 3 ] Uint8Array(3) [ 1, 2, 3 ] Uint8Array(3) [ 1, 2, 3 ] "
      "Int16Array(2) [ 10, 20 ]" },
    { "console.log(new Uint8Array({ length: 3, 0: 7, 2: 9 }), new Uint8Array(new Set([4, 5])), new Float32Array([1, "
      "2, 3].values()))",
      "Uint8Array(3) [ 7, 0, 9 ] Uint8Array(2) [ 4, 5 ] Float32Array(3) [ 1, 2, 3 ]" },
    { "for (const f of [() => new Uint8Array(-1), () => Uint8Array(2), () => new Uint32Array(new ArrayBuffer(6)), "
      "() => new Uint16Array(new ArrayBuffer(8), 1), () => new Uint8Array(new ArrayBuffer(4), 2, 5), () => new "
      "ArrayBuffer(-1), () => ArrayBuffer(1)]) try { f(); console.log('ok') } catch (e) { console.log(e.constructor.nam"
      "e) }",
      "RangeError|TypeError|RangeError|RangeError|RangeError|RangeError|TypeError" },
    { "console.log(typeof Uint8Array, Uint8Array.name, Uint8Array.length, Float64Array.BYTES_PER_ELEMENT, Object.getPro"
      "totypeOf(Uint8Array).name, Object.getPrototypeOf(Int8Array) === Object.getPrototypeOf(Float32Array))",
      "function Uint8Array 3 8 TypedArray true" },
    { 0, 0 }
};

static const acase_t k_typed_access[] = {
    { "const a = new Uint8Array(3); a[0] = 257; a[5] = 1; a[-1] = 2; a['1.0'] = 3; a.foo = 4; console.log(a[0], "
      "a[5], a[-1], a['1.0'], a.foo, a.length, 5 in a, 1 in a, '-0' in a, Object.keys(a))",
      "1 undefined undefined 3 4 3 false true false [ '0', '1', '2', '1.0', 'foo' ]" },
    { "const a = new Int32Array([1, 2, 3]); console.log(delete a[0], delete a[7], a[0], Object.getOwnPropertyNames(a), "
      "JSON.stringify(a), a.hasOwnProperty(2), a.hasOwnProperty(3))",
      "false true 1 [ '0', '1', '2' ] {\"0\":1,\"1\":2,\"2\":3} true false" },
    { "const a = new Float64Array([1.5, 2.5]); let s = 0; for (const x of a) s += x; for (const i in a) s += Number(i);"
      " console.log(s, [...a.keys()], [...a.entries()], Array.from(a))",
      "5 [ 0, 1 ] [ [ 0, 1.5 ], [ 1, 2.5 ] ] [ 1.5, 2.5 ]" },
    { "const a = new Uint8Array([1, 2, 3]); console.log(Object.prototype.toString.call(a), a[Symbol.toStringTag], "
      "String(a), a + '', `${new Float32Array([0.5])}`, Array.isArray(a), ArrayBuffer.isView(a), ArrayBuffer.isView(a.b"
      "uffer), ArrayBuffer.isView(new DataView(a.buffer)))",
      "[object Uint8Array] Uint8Array 1,2,3 1,2,3 0.5 false true false true" },
    { 0, 0 }
};

static const acase_t k_typed_methods[] = {
    { "const a = new Int16Array([5, -3, 10, 0, 7]); console.log(a.indexOf(10), a.lastIndexOf(7), a.includes(-3), "
      "a.at(-1), a.find(x => x > 6), a.findIndex(x => x < 0), a.findLast(x => x > 0), a.findLastIndex(x => x > "
      "100), a.some(x => x > 9), a.every(x => x > -5))",
      "2 4 true 7 10 1 7 -1 true true" },
    { "const a = new Float64Array([3, 1, NaN, -0, 0, -Infinity, 2]); console.log(a.sort(), new Int32Array([10, "
      "9, 100, 1]).sort(), new Uint8Array([3, 1, 2]).sort((x, y) => y - x))",
      "Float64Array(7) [ -Infinity, -0, 0, 1, 2, 3, NaN ] Int32Array(4) [ 1, 9, 10, 100 ] Uint8Array(3) [ 3, 2, 1 ]" },
    { "const a = new Uint8Array([1, 2, 3, 4, 5]); console.log(a.slice(1, 3), a.slice(-2), a.subarray(1, 4), a.map(x "
      "=> x * 100), a.filter(x => x % 2), a.reduce((s, x) => s + x), a.reduceRight((s, x) => s + '' + x, ''))",
      "Uint8Array(2) [ 2, 3 ] Uint8Array(2) [ 4, 5 ] Uint8Array(3) [ 2, 3, 4 ] Uint8Array(5) [ 100, 200, 44, 144, "
      "244 ] Uint8Array(3) [ 1, 3, 5 ] 15 54321" },
    { "const a = new Uint8Array([1, 2, 3, 4, 5]); const s = a.subarray(1, 3); s[0] = 99; console.log(a, s.byteOffset, "
      "s.length, a.reverse(), a.fill(7, 1, 3), a.copyWithin(0, 3), a.join(), a.join(''))",
      "Uint8Array(5) [ 99, 1, 7, 99, 1 ] 1 2 Uint8Array(5) [ 99, 1, 7, 99, 1 ] Uint8Array(5) [ 99, 1, 7, 99, 1 "
      "] Uint8Array(5) [ 99, 1, 7, 99, 1 ] 99,1,7,99,1 9917991" },
    { "const a = new Int8Array(6); a.set([1, 2]); a.set(new Int8Array([5, 6]), 3); console.log(a); try { a.set([1, "
      "2, 3], 5) } catch (e) { console.log(e.constructor.name) }",
      "Int8Array(6) [ 1, 2, 0, 5, 6, 0 ]|RangeError" },
    { "const a = new Uint8Array([3, 1, 2]); console.log(a.toSorted(), a.toReversed(), a.with(0, 9), a, a.toLocaleString"
      "(), a.forEach(x => x) === undefined)",
      "Uint8Array(3) [ 1, 2, 3 ] Uint8Array(3) [ 2, 1, 3 ] Uint8Array(3) [ 9, 1, 2 ] Uint8Array(3) [ 3, 1, 2 ] "
      "3,1,2 true" },
    { "const a = new Uint16Array([1, 2, 3, 4]); const s = a.subarray(1); s.set([7, 8]); console.log(a, new Uint8Array(a"
      ".buffer, 2, 4))",
      "Uint16Array(4) [ 1, 7, 8, 4 ] Uint8Array(4) [ 7, 0, 8, 0 ]" },
    { "class Bytes extends Uint8Array { sum() { return this.reduce((s, x) => s + x, 0) } } const b = new Bytes([1, "
      "2, 3]); console.log(b.sum(), b instanceof Uint8Array, b.length, b.constructor.name)",
      "6 true 3 Bytes" },
    { "const v = new Uint8Array([10, 20, 30]); const it = v[Symbol.iterator](); console.log(it.next().value, it.next()."
      "value, [...v.values()].length, typeof it[Symbol.iterator])",
      "10 20 3 function" },
    { 0, 0 }
};

static const acase_t k_typed_abuf[] = {
    { "const b = new ArrayBuffer(8); const c = b.slice(2, 6); new Uint8Array(b)[2] = 9; console.log(new Uint8Array(b).j"
      "oin(''), c.byteLength, new Uint8Array(c)[0], Object.prototype.toString.call(b), ArrayBuffer.name, b instanceof "
      "ArrayBuffer)",
      "00900000 4 0 [object ArrayBuffer] ArrayBuffer true" },
    { "console.log(new ArrayBuffer(3), new ArrayBuffer(0).byteLength, new ArrayBuffer(2.7).byteLength, new ArrayBuffer("
      "'4').byteLength)",
      "ArrayBuffer { [Uint8Contents]: <00 00 00>, [byteLength]: 3 } 0 2 4" },
    { 0, 0 }
};

static const acase_t k_typed_dataview[] = {
    { "const dv = new DataView(new ArrayBuffer(16), 2); dv.setInt8(0, -2); dv.setUint16(1, 0xABCD); dv.setUint16(3, "
      "0xABCD, true); console.log(dv.getInt8(0), dv.getUint8(0), dv.getUint16(1), dv.getUint16(3), dv.getInt16(1, "
      "true), dv.byteOffset, dv.byteLength)",
      "-2 254 43981 52651 -12885 2 14" },
    { "const dv = new DataView(new ArrayBuffer(16)); dv.setFloat32(0, 1.5); dv.setFloat64(4, Math.PI, true); dv.setInt3"
      "2(12, -100000); console.log(dv.getFloat32(0), dv.getFloat64(4, true), dv.getInt32(12), dv.getUint32(12), "
      "dv.getUint32(0).toString(16), dv.getFloat64(4))",
      "1.5 3.141592653589793 -100000 4294867296 3fc00000 3.207375630676366e-192" },
    { "const dv = new DataView(new ArrayBuffer(4)); for (const f of [() => dv.getUint32(1), () => dv.setInt16(3, "
      "1), () => dv.getInt8(-1), () => new DataView({}), () => new DataView(new ArrayBuffer(2), 3)]) try { f(); "
      "console.log('ok') } catch (e) { console.log(e.constructor.name) }",
      "RangeError|RangeError|RangeError|TypeError|RangeError" },
    { "console.log(new DataView(new ArrayBuffer(2)).byteLength, Object.prototype.toString.call(new DataView(new "
      "ArrayBuffer(1))))",
      "2 [object DataView]" },
    { 0, 0 }
};

static const acase_t k_typed_mixed[] = {
    { "const enc = new Uint8Array([0x48, 0x69]); console.log(String.fromCharCode(...enc), Math.max(...new Int8Array([-1"
      ", 5, 3])), [].concat(Array.from(new Uint8Array([1, 2]))), new Uint8Array([1, 2]).length === 2)",
      "Hi 5 [ 1, 2 ] true" },
    { "function crc(b) { let c = ~0; for (let i = 0; i < b.length; i++) { c ^= b[i]; for (let k = 0; k < 8; k++) "
      "c = (c >>> 1) ^ (0xEDB88320 & -(c & 1)); } return (~c) >>> 0 } console.log(crc(new TextEncoder().encode('hello "
      "world')).toString(16))",
      "d4a1185" },
    { "const px = new Uint8ClampedArray(4 * 4); for (let i = 0; i < px.length; i += 4) { px[i] = i * 20; px[i + "
      "3] = 255 } console.log(px.length, px[12], px[15], px.filter((x, i) => i % 4 === 0).join(','))",
      "16 240 255 0,80,160,240" },
    { "const f = new Float32Array(3); f[0] = 0.1; f[1] = 1 / 3; f[2] = -2.5e-8; console.log(f[0], f[1], f[2], f[0] "
      "+ f[1], Math.fround(0.1) === f[0], Math.fround(5.5), Math.fround(1e40))",
      "0.10000000149011612 0.3333333432674408 -2.5000000292152436e-8 0.4333333447575569 true 5.5 Infinity" },
    { 0, 0 }
};

void test_typed_ctor(void) { run_cases(k_typed_ctor); }
void test_typed_access(void) { run_cases(k_typed_access); }
void test_typed_methods(void) { run_cases(k_typed_methods); }
void test_typed_abuf(void) { run_cases(k_typed_abuf); }
void test_typed_dataview(void) { run_cases(k_typed_dataview); }
void test_typed_mixed(void) { run_cases(k_typed_mixed); }

/* binary64 -> binary32 -> binary64, round half to even, subnormals,
 * overflow to infinity; expectations from node's Buffer.writeFloatLE */
static const uint32_t k_f32[][3] = {
    { 0x00000000u, 0x00000000u, 0x00000000u },   /* 0 */
    { 0x80000000u, 0x00000000u, 0x80000000u },   /* -0 */
    { 0x3ff00000u, 0x00000000u, 0x3f800000u },   /* 1 */
    { 0x3ff19999u, 0x9999999au, 0x3f8ccccdu },   /* 1.1 */
    { 0x3fb99999u, 0x9999999au, 0x3dcccccdu },   /* 0.1 */
    { 0xc0040000u, 0x00000000u, 0xc0200000u },   /* -2.5 */
    { 0x47efffffu, 0xe0000000u, 0x7f7fffffu },   /* FLT_MAX */
    { 0x47efffffu, 0xf0000000u, 0x7f800000u },   /* FLT_MAX + half ulp: ties to even, infinity */
    { 0x47f074f8u, 0xc4d3cd7bu, 0x7f800000u },   /* 3.5e38 */
    { 0x3696d601u, 0xad376ab9u, 0x00000001u },   /* 1e-45: the smallest subnormal */
    { 0x36a00000u, 0x00000000u, 0x00000001u },   /* 2^-149 */
    { 0x368ff868u, 0xbf4d956au, 0x00000000u },   /* 7e-46: below half the smallest */
    { 0x36900000u, 0x00000000u, 0x00000000u },   /* 2^-150: a tie, to even (zero) */
    { 0x380fffffu, 0xc0000000u, 0x007fffffu },   /* the largest subnormal */
    { 0x38100000u, 0x00000000u, 0x00800000u },   /* FLT_MIN */
    { 0x41700000u, 0x10000000u, 0x4b800000u },   /* 16777217: a tie, down to even */
    { 0x41700000u, 0x30000000u, 0x4b800002u },   /* 16777219: a tie, up to even */
    { 0x7ff00000u, 0x00000000u, 0x7f800000u },   /* Infinity */
    { 0xfff00000u, 0x00000000u, 0xff800000u },   /* -Infinity */
    { 0x358dee7au, 0x4ad4b81fu, 0x00000000u },   /* 1e-50 */
    { 0x40000000u, 0x10000000u, 0x40000000u },   /* 2 + 2^-23 / 2: a tie, to even */
    { 0x38000000u, 0x00000000u, 0x00400000u },   /* 2^-127: a subnormal */
};

void test_typed_f32_bits(void) {
    unsigned i;
    for (i = 0; i < sizeof(k_f32) / sizeof(k_f32[0]); i++) {
        jf64 d = ((jf64)k_f32[i][0] << 32) | k_f32[i][1];
        uint32_t f = js_f64_to_f32(d);
        if (f != k_f32[i][2]) printf("  f32 case %u: got %08x want %08x\n", i, (unsigned)f, (unsigned)k_f32[i][2]);
        TEST_ASSERT_EQUAL((int)(k_f32[i][2]), (int)(f));
        /* every binary32 value is exact in binary64: the way back is exact */
        TEST_ASSERT_EQUAL((int)(k_f32[i][2]), (int)(js_f64_to_f32(js_f32_to_f64(f))));
    }
    /* NaN stays NaN (quiet) both ways */
    TEST_ASSERT_EQUAL((int)(0x7fc00000u), (int)(js_f64_to_f32(JF_NAN) & 0x7fc00000u));
    TEST_ASSERT_TRUE(jf_isnan(js_f32_to_f64(0x7fc00000u)));
}

/* the guest bounds: 1 MiB per buffer, and a RangeError (catchable, no
 * abort) when the arena cannot keep its 64 KiB margin */
void test_typed_limits(void) {
    fresh();
    TEST_ASSERT_EQUAL_STRING("RangeError true|1048576 262144",
        run("try { new ArrayBuffer(1048577) } catch (e) { console.log(e.constructor.name, /1 MiB/.test(e.message)) }"
            " console.log(new ArrayBuffer(1048576).byteLength, new Float32Array(262144).length)"));
    fresh();
    TEST_ASSERT_EQUAL_STRING("RangeError true",
        run("const keep = []; try { for (let i = 0; i < 8; i++) keep.push(new ArrayBuffer(1 << 20)) }"
            " catch (e) { console.log(e.constructor.name, keep.length >= 1 && keep.length < 3) }"));
    TEST_ASSERT_TRUE(js_mem_free(&g_vm) >= 65536u);
    TEST_ASSERT_EQUAL_STRING("4", run("console.log(new Uint8Array(4).length)"));
}

/* buffers nothing holds come back: forty 512 KiB buffers, one per run,
 * in a 3 MiB arena; the held one keeps its bytes */
void test_typed_gc_reclaim(void) {
    int i;
    char src[160];
    fresh();
    js_gc_config(&g_vm, 0, 1, 0);
    TEST_ASSERT_EQUAL_STRING("", run_gc("var held = new Uint8Array([7, 8, 9]), view = new DataView(held.buffer, 1); 0;"));
    for (i = 0; i < 40; i++) {
        snprintf(src, sizeof(src), "var tmp = new Float64Array(65536); tmp[%d] = %d.5; console.log(tmp[%d]); 0;", i, i, i);
        {
            char want[24];
            snprintf(want, sizeof(want), "%d.5", i);
            TEST_ASSERT_EQUAL_STRING(want, run_gc(src));
        }
    }
    TEST_ASSERT_TRUE(js_mem_free(&g_vm) > 1024u * 1024u);
    TEST_ASSERT_EQUAL_STRING("7,8,9 8 9", run_gc("console.log(held.join(), view.getUint8(0), held.subarray(2)[0]); 0;"));
}

/* a weak table full of dead slots is compacted in place (wf_jsweak.c):
 * a session that keeps making temporary keys reuses the same three
 * tables, so the heap top does not move between runs */
void test_weak_compact_in_place(void) {
    uint32_t top1 = 0, wm1 = 0, i;
    fresh();
    js_gc_config(&g_vm, 0, 1, 0);
    run_gc("var wm = new WeakMap(), ws = new WeakSet(), fr = new FinalizationRegistry(function () {}); 0;");
    for (i = 0; i < 6; i++) {
        TEST_ASSERT_EQUAL_STRING("", run_gc("for (let i = 0; i < 2000; i++) { const k = { i }; wm.set(k, [i, i]); ws.add(k);"
                                            " fr.register(k, i); } 0;"));
        if (i == 1) {
            top1 = g_vm.top;
            TEST_ASSERT_EQUAL_STRING("", run_gc("var wmo = wm; 0;"));
        }
        if (i == 2) wm1 = g_vm.top;
    }
    TEST_ASSERT_EQUAL((int)top1, (int)g_vm.top);
    TEST_ASSERT_EQUAL((int)top1, (int)wm1);
    TEST_ASSERT_EQUAL_STRING("true 1", run_gc("const o = {}; wm.set(o, 1); console.log(wm.get(o) === 1, wm === wmo ? 1 : 0); 0;"));
}

int main(void) {
    unity_init();
    RUN_TEST(test_typed_ctor);
    RUN_TEST(test_typed_access);
    RUN_TEST(test_typed_methods);
    RUN_TEST(test_typed_abuf);
    RUN_TEST(test_typed_dataview);
    RUN_TEST(test_typed_mixed);
    RUN_TEST(test_typed_f32_bits);
    RUN_TEST(test_typed_limits);
    RUN_TEST(test_typed_gc_reclaim);
    RUN_TEST(test_weak_compact_in_place);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
