/* Lot 156 (US-031): atom (intern table) collection (wf_jsatom.c), on
 * the host.
 *
 * Until Lot 155 every property name stayed in the intern table forever,
 * so a script that made more than JS_ITAB_LIMIT distinct keys stopped with
 * "too many distinct property names" even though the objects holding the
 * keys were dead. Now the collector drops the atoms nothing references
 * (the pinned built-in names excepted) and a full table collects inside
 * the run before an insertion fails.
 *
 * Each scenario runs in a fresh 3 MiB realm, once with the default
 * triggers and once with a collection every 61 allocations and poisoned
 * freed blocks. The other tests check that the 200 000-key loop fails
 * with the Lot 155 behaviour (atoms kept), that live keys survive many
 * sweeps with the right values and order, that the built-in names stay
 * pinned, that the table invariants hold (every atom is found again by a
 * lookup, the count matches) and that live keys over the bound still
 * fail honestly. The expected lines were worked out by hand and checked
 * with node v24 on the same programs. */
#include "../../framework/unity.h"
#include <string.h>
#include <stdio.h>
#include "wf_jsi.h"

#define ARENA (3u * 1024u * 1024u)
static unsigned char g_mem[ARENA] __attribute__((aligned(16)));
static js_vm_t g_vm;
static char g_out[8192];

static void fresh(void) { TEST_ASSERT_EQUAL(0, js_init(&g_vm, g_mem, ARENA)); }

static int run_rc(const char *src) {
    int rc, n, i, k = 0;
    const char *log;
    js_log_clear(&g_vm);
    js_set_budget(&g_vm, 200000000u);
    rc = js_eval(&g_vm, src, (int)strlen(src), 0);
    if (rc == JS_OK) {
        js_set_budget(&g_vm, 200000000u);
        rc = js_run_jobs(&g_vm);
    }
    log = js_log_text(&g_vm, &n);
    while (n > 0 && log[n - 1] == '\n') n--;
    for (i = 0; i < n && k < (int)sizeof(g_out) - 1; i++) g_out[k++] = log[i] == '\n' ? '|' : log[i];
    g_out[k] = 0;
    if (rc != JS_OK) snprintf(g_out + k, sizeof(g_out) - (size_t)k, "!%s", js_last_error(&g_vm));
    return rc;
}

static const char *run(const char *src) { (void)run_rc(src); return g_out; }

/* every slot holds an interned string found again by its own lookup, the
 * count matches, and the table keeps at least one empty slot */
static void check_table(void) {
    uint32_t *t = (uint32_t *)JPTR(&g_vm, g_vm.itab), i, n = 0, empty = 0;
    for (i = 0; i < JS_ITAB; i++) {
        uint32_t r = t[i];
        js_str_t *p;
        if (!r) { empty++; continue; }
        n++;
        p = JSTR(&g_vm, r);
        TEST_ASSERT_EQUAL(1u, p->interned & JS_STR_KIND_MASK);
        TEST_ASSERT_EQUAL(r, js_intern_find(&g_vm, p->s, (int)p->len));
    }
    TEST_ASSERT_EQUAL(g_vm.icount, n);
    TEST_ASSERT_TRUE(empty >= JS_ITAB / 8u);
    TEST_ASSERT_EQUAL(0, js_gc_check(&g_vm));
}

typedef struct { const char *src, *want; } acase_t;

static const acase_t k_cases[] = {
    /* 200 000 distinct keys, one short-lived object each */
    { "let s = 0; for (let i = 0; i < 200000; i++) { const o = {}; o['k' + i] = i; s += o['k' + i] } console.log(s)",
      "19999900000" },
    /* the same keys on one long-lived object, deleted at once */
    { "const o = {}; let c = 0; for (let i = 0; i < 100000; i++) { o['id' + i] = i; if (o['id' + i] === i) c++; delete o['id' + i] } console.log(c, Object.keys(o).length)",
      "100000 0" },
    /* JSON with generated ids */
    { "let t = 0; for (let i = 0; i < 30000; i++) { const j = JSON.parse('{\"user' + i + '\":{\"n\":' + i + '}}'); t += j['user' + i].n } console.log(t)",
      "449985000" },
    /* live keys survive while garbage keys come and go */
    { "const keep = {}; for (let i = 0; i < 3000; i++) keep['live' + i] = i * 2; for (let i = 0; i < 60000; i++) { const g = {}; g['tmp' + i] = 1 } let ok = 0; for (let i = 0; i < 3000; i++) if (keep['live' + i] === i * 2) ok++; const ks = Object.keys(keep); console.log(ok, ks.length, ks[0], ks[2999])",
      "3000 3000 live0 live2999" },
    /* computed method names and getters made in a loop */
    { "let n = 0; for (let i = 0; i < 20000; i++) { const name = 'm' + i; const C = class { [name]() { return i } get ['g' + i]() { return 1 } }; n += new C()[name]() + new C()['g' + i] } console.log(n)",
      "200010000" },
    /* Symbol.for and well-known names keep working after many sweeps */
    { "for (let i = 0; i < 50000; i++) { const o = {['x' + i]: i} } const s = Symbol.for('app'); console.log(s === Symbol.for('app'), [1, 2, 3].length, Object.prototype.toString.call([]), typeof JSON.stringify)",
      "true 3 [object Array] function" },
    /* in and hasOwnProperty on keys made again after their atom died */
    { "const a = {}; a['again' + 7] = 1; for (let i = 0; i < 40000; i++) { const o = {}; o['z' + i] = 0 } console.log('again7' in a, a.hasOwnProperty('again' + (3 + 4)), Object.keys(a)[0] === 'again7')",
      "true true true" },
    /* Map keys are not atoms; object keys from a Map's entries are */
    { "const m = new Map(); for (let i = 0; i < 8000; i++) m.set('q' + i, i); let s = 0; for (const [k, v] of m) { const o = {[k]: v}; s += o[k] } console.log(m.size, s)",
      "8000 31996000" },
    /* a closure keeps its variable names; reflection lists keys */
    { "const fs = []; for (let i = 0; i < 9000; i++) { const o = {}; o['f' + i] = () => i; if (i % 3000 == 0) fs.push(o) } console.log(fs.map(o => Object.keys(o)[0] + '=' + o[Object.keys(o)[0]]()).join())",
      "f0=0,f3000=3000,f6000=6000" },
    /* destructuring and spread over generated keys */
    { "let t = 0; for (let i = 0; i < 20000; i++) { const src = {['a' + i]: i, b: 1}; const {b, ...rest} = src; t += rest['a' + i] + b } console.log(t)",
      "200010000" },
};

static void run_cases(int stress) {
    unsigned k;
    for (k = 0; k < sizeof(k_cases) / sizeof(k_cases[0]); k++) {
        js_atom_stats_t st;
        fresh();
        if (stress) {
            js_gc_run_config(&g_vm, 0, 61, 0);
            js_gc_config(&g_vm, 0, 1, 0);
        }
        { const char *got = run(k_cases[k].src); if (strcmp(got, k_cases[k].want)) printf("case %u: got %s\n", k, got); TEST_ASSERT_EQUAL_STRING(k_cases[k].want, got); }
        js_atom_stats(&g_vm, &st);
        TEST_ASSERT_TRUE(st.count <= st.limit);
        TEST_ASSERT_TRUE(st.peak <= st.limit);
        check_table();
    }
}

void test_atoms_cases(void) { run_cases(0); }
void test_atoms_cases_stress(void) { run_cases(1); }

/* the brief's proof: 200 000 distinct keys with the table bounded */
void test_atoms_200k_bounded(void) {
    js_atom_stats_t st;
    fresh();
    TEST_ASSERT_EQUAL_STRING("200000",
        run("let n = 0; for (let i = 0; i < 200000; i++) { const o = {}; o['key_' + i] = 1; n += o['key_' + i] } console.log(n)"));
    js_atom_stats(&g_vm, &st);
    TEST_ASSERT_EQUAL((uint32_t)JS_ITAB_LIMIT, st.limit);
    TEST_ASSERT_TRUE(st.peak <= st.limit);
    TEST_ASSERT_TRUE(st.swept_total >= 190000u);
    TEST_ASSERT_TRUE(st.sweeps >= 25u);
    TEST_ASSERT_TRUE(st.pinned > 500u);
    check_table();
}

/* without the collection of atoms the same loop fails (Lot 155) */
void test_atoms_keep_fails(void) {
    fresh();
    js_atom_config(&g_vm, 1);
    TEST_ASSERT_EQUAL(JS_ABORTED, run_rc("for (let i = 0; i < 200000; i++) { const o = {}; o['key_' + i] = 1 }"));
    TEST_ASSERT_NOT_NULL(strstr(g_out, "too many distinct property names"));
}

/* live keys over the bound still fail: the bound is real */
void test_atoms_live_over_bound(void) {
    fresh();
    TEST_ASSERT_EQUAL(JS_ABORTED, run_rc("const o = {}; for (let i = 0; i < 9000; i++) o['p' + i] = i"));
    TEST_ASSERT_NOT_NULL(strstr(g_out, "too many distinct property names"));
}

/* the built-in names are pinned: no sweep drops them */
void test_atoms_pinned_builtins(void) {
    uint32_t len, proto, i, slot = 0;
    uint32_t *t;
    fresh();
    TEST_ASSERT_EQUAL_STRING("ok", run("for (let i = 0; i < 30000; i++) { const o = {}; o['w' + i] = i } console.log('ok')"));
    len = js_intern_find(&g_vm, "length", 6);
    proto = js_intern_find(&g_vm, "prototype", 9);
    TEST_ASSERT_EQUAL(g_vm.s_length, len);
    TEST_ASSERT_EQUAL(g_vm.s_prototype, proto);
    t = (uint32_t *)JPTR(&g_vm, g_vm.itab);
    for (i = 0; i < JS_ITAB; i++) if (t[i] == len) slot = i;
    TEST_ASSERT_EQUAL(1, js_atom_pinned_slot(&g_vm, slot));
    TEST_ASSERT_TRUE(g_vm.atom_swept_total >= 20000u);
}

/* an idle collection between runs drops the run's dead keys too */
void test_atoms_idle_gc(void) {
    js_atom_stats_t a, b;
    fresh();
    TEST_ASSERT_EQUAL_STRING("1", run("var keep = {}; for (let i = 0; i < 3000; i++) { const o = {}; o['idle' + i] = i } keep.stay = 1; console.log(keep.stay)"));
    js_atom_stats(&g_vm, &a);
    (void)js_gc(&g_vm);
    js_atom_stats(&g_vm, &b);
    TEST_ASSERT_TRUE(b.count + 2500u <= a.count);
    TEST_ASSERT_TRUE(js_intern_find(&g_vm, "stay", 4) != 0);
    TEST_ASSERT_TRUE(js_intern_find(&g_vm, "keep", 4) != 0);
    TEST_ASSERT_EQUAL_STRING("1", run("console.log(keep.stay)"));
    check_table();
}

int main(void) {
    unity_init();
    RUN_TEST(test_atoms_cases);
    RUN_TEST(test_atoms_cases_stress);
    RUN_TEST(test_atoms_200k_bounded);
    RUN_TEST(test_atoms_keep_fails);
    RUN_TEST(test_atoms_live_over_bound);
    RUN_TEST(test_atoms_pinned_builtins);
    RUN_TEST(test_atoms_idle_gc);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
