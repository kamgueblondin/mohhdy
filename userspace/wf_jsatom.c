/* wf_jsatom.c - Lot 156 (US-031): atom (intern table) collection.
 *
 * The intern table (JS_ITAB slots, open addressing with linear probing)
 * maps a property name or an interned string to its single js_str_t
 * block, so property keys compare by identity. Until Lot 155 the table
 * kept every atom forever: a script that made many distinct keys (JSON
 * with generated ids, o['k' + i] = v) filled it and stopped with
 * "too many distinct property names" although the objects holding the
 * keys were long dead.
 *
 * Now the table is a leaf block (its slots keep nothing alive) and the
 * collector (wf_jsgc.c gc_finish) calls js_atom_settle after marking and
 * before the sweep:
 *  - an atom whose block was marked is live: something reachable holds
 *    it (a property array, a scope, a syntax tree node, the private
 *    stack or a coroutine stack, the host roots, the realm structure);
 *  - a pinned atom is kept and marked: the pinned atoms are those present
 *    when the realm first runs a script, so every built-in name the C
 *    code keeps in its own variables (vm->s_*, the DOM key tables) stays
 *    valid without a root;
 *  - any other atom leaves the table and its block is freed by the sweep.
 * Removing entries from a linear probing table breaks the probe chains,
 * so the survivors are then re-inserted in place, starting after an empty
 * slot (each one lands at its home slot or earlier in its cluster). The
 * pin bit moves with its entry.
 *
 * When an insertion finds the table at JS_ITAB_LIMIT inside a run,
 * js_atom_reclaim runs a collection inside the run (js_gc_run) and the
 * insertion looks again; only when the live atoms really fill the table
 * does it fail, as before.
 *
 * Bounds: no memory beyond the table and JS_ITAB / 8 bytes of pin bits;
 * the settle pass is two walks of the table. Freestanding C, no libc. */
#include "wf_jsi.h"

/* the block header of wf_jsgc.c */
#define A_HDR(vm, r) (*(uint32_t *)JPTR(vm, (r) - 4u))
#define A_MARK 0x10u
#define A_FREE 0x20u

static uint32_t *slots(js_vm_t *vm) { return (uint32_t *)JPTR(vm, vm->itab); }
static uint8_t *pins(js_vm_t *vm) { return vm->atom_pin ? (uint8_t *)JPTR(vm, vm->atom_pin) : 0; }

static int pin_get(js_vm_t *vm, uint32_t i) {
    uint8_t *p = pins(vm);
    return p ? (p[i >> 3] >> (i & 7u)) & 1 : 1;     /* no pin bits: everything is pinned (safe) */
}

static void pin_put(js_vm_t *vm, uint32_t i, int on) {
    uint8_t *p = pins(vm);
    if (!p) return;
    if (on) p[i >> 3] = (uint8_t)(p[i >> 3] | (1u << (i & 7u)));
    else p[i >> 3] = (uint8_t)(p[i >> 3] & ~(1u << (i & 7u)));
}

int js_atom_pinned_slot(js_vm_t *vm, uint32_t slot) {
    if (!vm->itab || slot >= JS_ITAB || !slots(vm)[slot]) return 0;
    return pin_get(vm, slot);
}

int js_atom_pin_all(js_vm_t *vm) {
    uint32_t *t, i, n = 0;
    vm->atom_pinned = 1;
    if (!vm->itab) return 0;
    t = slots(vm);
    for (i = 0; i < JS_ITAB; i++) {
        if (t[i]) { pin_put(vm, i, 1); n++; }
    }
    vm->atom_npinned = n;
    return (int)n;
}

/* re-insert every entry once, starting after an empty slot, so that no
 * probe chain crosses a hole a removal left */
static void rehash(js_vm_t *vm) {
    uint32_t *t = slots(vm), mask = JS_ITAB - 1u, e, n, i;
    for (e = 0; e < JS_ITAB && t[e]; e++) {}
    if (e == JS_ITAB) return;             /* cannot happen: the table is never full */
    for (n = 1; n <= JS_ITAB; n++) {
        uint32_t r, j;
        int pin;
        i = (e + n) & mask;
        r = t[i];
        if (!r) continue;
        pin = pin_get(vm, i);
        t[i] = 0;
        pin_put(vm, i, 0);
        for (j = JSTR(vm, r)->hash & mask; t[j]; j = (j + 1u) & mask) {}
        t[j] = r;
        pin_put(vm, j, pin);
    }
}

void js_atom_settle(js_vm_t *vm) {
    uint32_t *t, i, dead = 0;
    if (!vm->itab) return;
    t = slots(vm);
    for (i = 0; i < JS_ITAB; i++) {
        uint32_t r = t[i], h;
        if (!r) continue;
        h = A_HDR(vm, r);
        if (vm->atom_keep || pin_get(vm, i) || (h & A_FREE)) {
            /* kept: mark it so that the sweep leaves it (a free header
             * here would be a bug elsewhere: keep the slot, never free) */
            if (!(h & A_FREE)) A_HDR(vm, r) = h | A_MARK;
            continue;
        }
        if (h & A_MARK) continue;
        t[i] = 0;
        pin_put(vm, i, 0);
        dead++;
    }
    vm->atom_swept_last = dead;
    if (!dead) return;
    vm->icount -= dead;
    vm->atom_swept_total += dead;
    vm->atom_sweeps++;
    rehash(vm);
}

int js_atom_reclaim(js_vm_t *vm) {
    if (vm->atom_keep) return 0;
    vm->atom_full_runs++;
    if (!js_gc_run(vm)) return 0;
    return vm->icount < JS_ITAB_LIMIT;
}

void js_atom_stats(const js_vm_t *vm, js_atom_stats_t *st) {
    st->count = vm->icount;
    st->limit = JS_ITAB_LIMIT;
    st->peak = vm->atom_peak;
    st->pinned = vm->atom_npinned;
    st->swept_last = vm->atom_swept_last;
    st->swept_total = vm->atom_swept_total;
    st->sweeps = vm->atom_sweeps;
    st->full_runs = vm->atom_full_runs;
}

void js_atom_config(js_vm_t *vm, int keep) { vm->atom_keep = keep; }
