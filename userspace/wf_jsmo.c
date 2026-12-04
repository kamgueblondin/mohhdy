/* wf_jsmo.c - Lot 150 (US-031): MutationObserver for the page DOM.
 *
 * What it does. new MutationObserver(callback); observe(node, options)
 * with childList, attributes, characterData, subtree, attributeOldValue,
 * characterDataOldValue and attributeFilter (the WHATWG DOM rules: an
 * old-value or filter option turns its kind on, at least one kind is
 * required, observing the same node again replaces its options);
 * disconnect() and takeRecords(). wf_jsdom.c calls the js_mo_note_*
 * hooks from its mutation primitives, so every DOM API that changes the
 * tree (appendChild, insertBefore, remove, replaceWith, append, prepend,
 * before, after, innerHTML, outerHTML, textContent, insertAdjacent*,
 * setAttribute, removeAttribute, toggleAttribute, className, id,
 * classList, dataset, style, data, nodeValue...) is seen. A record goes
 * to every observer with an interested registration (the node itself or,
 * with subtree, an inclusive ancestor of the target); the records of one
 * observer are delivered together in one microtask after the script, as
 * mutation observer microtasks are: callback(records, observer). A
 * compound change (innerHTML, textContent, replaceChildren, a fragment)
 * is one childList record per target with all its added and removed
 * nodes, as browsers give.
 *
 * Bounds: 64 observers with registrations, 64 registrations each, 4096
 * queued records per observer (past that the oldest stay and the new
 * ones are dropped and counted in vm state "mo_dropped"), 256 nodes in
 * one batched record (a longer batch is split).
 *
 * Not done (docs/lot150_plan.md): transient registrations (a node removed
 * from an observed subtree is not followed), addedNodes/removedNodes are
 * arrays (length, index, forEach, for-of; no item()), attributeNamespace
 * is always null. Freestanding C, no libc. */
#include "wf_jsmo.h"

#define MO_OBSERVERS 64
#define MO_REGS 64
#define MO_QUEUE 4096
#define MO_BATCH 256

enum { MF_CHILD = 1, MF_ATTR = 2, MF_DATA = 4, MF_SUBTREE = 8, MF_ATTR_OLD = 16, MF_DATA_OLD = 32 };
enum { MT_CHILD, MT_ATTR, MT_DATA };

static int g_on;              /* some observer has a registration */
static int g_pending;         /* the notify microtask is queued */
static uint32_t g_dropped;
/* a batch keeps one pending record per target, in the order the
 * targets first changed (a fragment insert touches the fragment, then
 * the parent; replaceWith touches the old parent of the new node, then
 * the parent) */
#define MO_SLOTS 4
typedef struct {
    int target, prev, next, na, nr;
    int added[MO_BATCH], removed[MO_BATCH];
} mo_slot_t;
static struct {
    int depth, nslots;
    mo_slot_t s[MO_SLOTS];
} g_b;

#define KEY(vm, s) js_intern((vm), (s), cslen(s))
static int cslen(const char *s) { int n = 0; while (s[n]) n++; return n; }

void js_mo_reset(void) {
    g_on = 0;
    g_pending = 0;
    g_dropped = 0;
    g_b.depth = 0;
    g_b.nslots = 0;
}

/* ---- registrations ---- */

static int is_mo(js_vm_t *vm, jv v) { return v.t == JT_OBJ && JOBJ(vm, v.a)->cls == JS_CLASS_MUTOBS; }

static uint32_t regs_of(js_vm_t *vm, uint32_t o) { return JOBJ(vm, o)->x1; }
static uint32_t queue_of(js_vm_t *vm, uint32_t o) { return JOBJ(vm, o)->x2; }

/* the flags of the first registration of observer o interested in a
 * mutation of kind kind on target (and, for attributes, the name); 0
 * when none. *old gets 1 when one of them asks for the old value. */
static int interested(js_vm_t *vm, uint32_t o, int kind, int target, uint32_t attr, int *old) {
    uint32_t regs = regs_of(vm, o), i, n = JOBJ(vm, regs)->alen;
    int any = 0;
    *old = 0;
    for (i = 0; i < n; i++) {
        jv r = js_array_get(vm, regs, i);
        int node, flags;
        if (r.t != JT_OBJ) continue;
        node = wf_dom_node_index(vm, js_array_get(vm, r.a, 0));
        flags = js_to_int32(vm, js_array_get(vm, r.a, 1));
        if (node < 0) continue;
        if (node != target && !((flags & MF_SUBTREE) && wf_dom_inclusive_ancestor(node, target))) continue;
        if (kind == MT_CHILD && !(flags & MF_CHILD)) continue;
        if (kind == MT_DATA) {
            if (!(flags & MF_DATA)) continue;
            if (flags & MF_DATA_OLD) *old = 1;
        }
        if (kind == MT_ATTR) {
            jv filter = js_array_get(vm, r.a, 2);
            if (!(flags & MF_ATTR)) continue;
            if (filter.t == JT_OBJ) {
                uint32_t k, fl = JOBJ(vm, filter.a)->alen;
                int hit = 0;
                for (k = 0; k < fl && !hit; k++) hit = js_array_get(vm, filter.a, k).a == attr;
                if (!hit) continue;
            }
            if (flags & MF_ATTR_OLD) *old = 1;
        }
        any = 1;
    }
    return any;
}

/* ---- records ---- */

static uint32_t node_array(js_vm_t *vm, const int *nodes, int n) {
    uint32_t a = js_array_new(vm, n > 0 ? (uint32_t)n : 1u);
    int i;
    if (!a) return 0;
    for (i = 0; i < n && !vm->ctl; i++) js_array_push(vm, a, wf_dom_node_js(vm, nodes[i]));
    return a;
}

static uint32_t new_record(js_vm_t *vm, const char *type, int target) {
    uint32_t r = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_mutrec);
    if (!r) return 0;
    js_define(vm, r, KEY(vm, "type"), jv_str(KEY(vm, type)), P_DEFAULT);
    js_define(vm, r, KEY(vm, "target"), wf_dom_node_js(vm, target), P_DEFAULT);
    return r;
}

static void finish_record(js_vm_t *vm, uint32_t r, uint32_t added, uint32_t removed, int prev, int next,
                          jv attr, jv old) {
    js_define(vm, r, KEY(vm, "addedNodes"), jv_obj(added), P_DEFAULT);
    js_define(vm, r, KEY(vm, "removedNodes"), jv_obj(removed), P_DEFAULT);
    js_define(vm, r, KEY(vm, "previousSibling"), wf_dom_node_js(vm, prev), P_DEFAULT);
    js_define(vm, r, KEY(vm, "nextSibling"), wf_dom_node_js(vm, next), P_DEFAULT);
    js_define(vm, r, KEY(vm, "attributeName"), attr, P_DEFAULT);
    js_define(vm, r, KEY(vm, "attributeNamespace"), jv_null(), P_DEFAULT);
    js_define(vm, r, KEY(vm, "oldValue"), old, P_DEFAULT);
}

static jv mo_notify(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m);

static void schedule(js_vm_t *vm) {
    uint32_t f;
    if (g_pending) return;
    f = js_native_new(vm, "", mo_notify, 0, 0);
    if (!f || js_queue_microtask(vm, jv_obj(f)) != 0) return;
    g_pending = 1;
}

static void enqueue(js_vm_t *vm, uint32_t o, uint32_t rec) {
    uint32_t q = queue_of(vm, o);
    if (JOBJ(vm, q)->alen >= MO_QUEUE) { g_dropped++; return; }
    js_array_push(vm, q, jv_obj(rec));
    schedule(vm);
}

/* one mutation for every interested observer: each gets its own record,
 * with the old value only when it asked for it */
static void queue_mutation(js_vm_t *vm, int kind, int target, const int *added, int na, const int *removed, int nr,
                           int prev, int next, uint32_t attr, jv old) {
    uint32_t list = vm->mo_list, i, n;
    if (!list || vm->ctl) return;
    n = JOBJ(vm, list)->alen;
    for (i = 0; i < n && !vm->ctl; i++) {
        jv ov = js_array_get(vm, list, i);
        uint32_t rec, ad, rm;
        int want_old;
        if (!is_mo(vm, ov) || !interested(vm, ov.a, kind, target, attr, &want_old)) continue;
        rec = new_record(vm, kind == MT_CHILD ? "childList" : kind == MT_ATTR ? "attributes" : "characterData", target);
        ad = node_array(vm, added, na);
        rm = node_array(vm, removed, nr);
        if (!rec || !ad || !rm) return;
        finish_record(vm, rec, ad, rm, kind == MT_CHILD ? prev : -1, kind == MT_CHILD ? next : -1,
                      kind == MT_ATTR ? jv_str(attr) : jv_null(), want_old ? old : jv_null());
        enqueue(vm, ov.a, rec);
    }
}

static void flush_batch(js_vm_t *vm) {
    int i, n = g_b.nslots;
    g_b.nslots = 0;
    for (i = 0; i < n; i++) {
        mo_slot_t *t = &g_b.s[i];
        if (t->na || t->nr)
            queue_mutation(vm, MT_CHILD, t->target, t->added, t->na, t->removed, t->nr, t->prev, t->next, 0, jv_null());
    }
}

void js_mo_batch(js_vm_t *vm, int begin) {
    if (begin) { g_b.depth++; return; }
    if (g_b.depth > 0 && --g_b.depth == 0) flush_batch(vm);
}

void js_mo_note_child(js_vm_t *vm, int target, int added, int removed, int prev, int next) {
    if (!g_on || target < 0) return;
    if (!g_b.depth) {
        queue_mutation(vm, MT_CHILD, target, &added, added >= 0, &removed, removed >= 0, prev, next, 0, jv_null());
        return;
    }
    {
        mo_slot_t *t = 0;
        int i;
        for (i = 0; i < g_b.nslots; i++) if (g_b.s[i].target == target) t = &g_b.s[i];
        if (t && (t->na >= MO_BATCH || t->nr >= MO_BATCH)) { flush_batch(vm); t = 0; }   /* split a long batch */
        if (!t) {
            if (g_b.nslots >= MO_SLOTS) flush_batch(vm);
            t = &g_b.s[g_b.nslots++];
            t->target = target;
            t->prev = prev;
            t->na = t->nr = 0;
        }
        if (added >= 0) t->added[t->na++] = added;
        if (removed >= 0) t->removed[t->nr++] = removed;
        t->next = next;
    }
}

void js_mo_note_attr(js_vm_t *vm, int target, const char *name, int nl) {
    uint32_t an, ov;
    int found;
    if (!g_on || target < 0) return;
    if (g_b.depth) flush_batch(vm);     /* keep the order of the records */
    an = wf_dom_attr_name(vm, name, nl);
    ov = wf_dom_attr_value(vm, target, name, nl, &found);
    queue_mutation(vm, MT_ATTR, target, 0, 0, 0, 0, -1, -1, an, found ? jv_str(ov) : jv_null());
}

void js_mo_note_data(js_vm_t *vm, int target) {
    if (!g_on || target < 0) return;
    if (g_b.depth) flush_batch(vm);
    queue_mutation(vm, MT_DATA, target, 0, 0, 0, 0, -1, -1, 0, jv_str(wf_dom_char_data(vm, target)));
}

/* ---- delivery ---- */

static jv mo_notify(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t list = vm->mo_list, snap, i, n;
    (void)thisv; (void)argv; (void)argc; (void)m;
    g_pending = 0;
    if (!list) return jv_undef();
    n = JOBJ(vm, list)->alen;
    snap = js_array_new(vm, n ? n : 1u);
    if (!snap) return jv_undef();
    for (i = 0; i < n; i++) js_array_push(vm, snap, js_array_get(vm, list, i));
    for (i = 0; i < n && !vm->ctl; i++) {
        jv ov = js_array_get(vm, snap, i), a[2];
        uint32_t q, fresh;
        if (!is_mo(vm, ov)) continue;
        q = queue_of(vm, ov.a);
        if (!JOBJ(vm, q)->alen) continue;
        fresh = js_array_new(vm, 4);
        if (!fresh) return jv_undef();
        JOBJ(vm, ov.a)->x2 = fresh;
        a[0] = jv_obj(q);
        a[1] = ov;
        js_call(vm, jv_obj(JOBJ(vm, ov.a)->x0), ov, a, 2);
        if (vm->ctl == CTL_THROW) wf_dom_report_throw(vm);
    }
    return jv_undef();
}

/* ---- the MutationObserver interface ---- */

static jv mo_ctor(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    uint32_t o, regs, q;
    (void)thisv; (void)m;
    if (!vm->in_new)
        return js_throw_err(vm, JE_TYPE, "Failed to construct 'MutationObserver': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
    if (!js_is_callable(vm, JARG(0)))
        return js_throw_err(vm, JE_TYPE, "Failed to construct 'MutationObserver': parameter 1 is not of type 'Function'.");
    o = js_obj_new(vm, JS_CLASS_MUTOBS, vm->super_this ? JOBJ(vm, vm->super_this)->proto : vm->p_mutobs);
    regs = js_array_new(vm, 2);
    q = js_array_new(vm, 4);
    if (!o || !regs || !q) return jv_undef();
    JOBJ(vm, o)->x0 = JARG(0).a;
    JOBJ(vm, o)->x1 = regs;
    JOBJ(vm, o)->x2 = q;
    return jv_obj(o);
}

/* an options member: -1 absent (undefined), else its truth value */
static int opt_bool(js_vm_t *vm, jv opts, const char *name) {
    jv v;
    if (opts.t != JT_OBJ) return -1;
    v = js_get_c(vm, opts, name);
    if (vm->ctl || v.t == JT_UNDEF) return -1;
    return js_truthy(vm, v);
}

static jv observe(js_vm_t *vm, uint32_t o, jv target, jv opts) {
    int node = wf_dom_node_index(vm, target), child, attr, data, sub, aold, dold, flags = 0;
    jv filter = jv_undef(), fv;
    uint32_t regs, i, n, list;
    if (node < 0)
        return js_throw_err(vm, JE_TYPE, "Failed to execute 'observe' on 'MutationObserver': parameter 1 is not of type 'Node'.");
    child = opt_bool(vm, opts, "childList");
    attr = opt_bool(vm, opts, "attributes");
    data = opt_bool(vm, opts, "characterData");
    sub = opt_bool(vm, opts, "subtree");
    aold = opt_bool(vm, opts, "attributeOldValue");
    dold = opt_bool(vm, opts, "characterDataOldValue");
    if (vm->ctl) return jv_undef();
    fv = opts.t == JT_OBJ ? js_get_c(vm, opts, "attributeFilter") : jv_undef();
    if (vm->ctl) return jv_undef();
    if (fv.t != JT_UNDEF) {
        uint32_t src = 0, arr, k, fl;
        if (fv.t != JT_OBJ)
            return js_throw_err(vm, JE_TYPE, "Failed to execute 'observe' on 'MutationObserver': The provided value cannot be converted to a sequence.");
        js_iter_values(vm, fv, &src);
        if (vm->ctl || !src) return jv_undef();
        fl = JOBJ(vm, src)->alen;           /* a copy: the page's own array is left as it is */
        arr = js_array_new(vm, fl ? fl : 1u);
        if (!arr) return jv_undef();
        for (k = 0; k < fl; k++) {      /* names as given: setAttribute lowercases HTML names */
            uint32_t s = js_to_string(vm, js_array_get(vm, src, k));
            if (vm->ctl) return jv_undef();
            js_array_push(vm, arr, jv_str(js_intern(vm, JSTR(vm, s)->s, (int)JSTR(vm, s)->len)));
        }
        filter = jv_obj(arr);
    }
    if ((aold > 0 || filter.t == JT_OBJ) && attr < 0) attr = 1;
    if (dold > 0 && data < 0) data = 1;
    if (child <= 0 && attr <= 0 && data <= 0)
        return js_throw_err(vm, JE_TYPE, "Failed to execute 'observe' on 'MutationObserver': The options object must set at least one of 'attributes', 'characterData', or 'childList' to true.");
    if (aold > 0 && attr <= 0)
        return js_throw_err(vm, JE_TYPE, "Failed to execute 'observe' on 'MutationObserver': The options object may only set 'attributeOldValue' to true when 'attributes' is true or not present.");
    if (filter.t == JT_OBJ && attr <= 0)
        return js_throw_err(vm, JE_TYPE, "Failed to execute 'observe' on 'MutationObserver': The options object may only set 'attributeFilter' when 'attributes' is true or not present.");
    if (dold > 0 && data <= 0)
        return js_throw_err(vm, JE_TYPE, "Failed to execute 'observe' on 'MutationObserver': The options object may only set 'characterDataOldValue' to true when 'characterData' is true or not present.");
    if (child > 0) flags |= MF_CHILD;
    if (attr > 0) flags |= MF_ATTR;
    if (data > 0) flags |= MF_DATA;
    if (sub > 0) flags |= MF_SUBTREE;
    if (aold > 0) flags |= MF_ATTR_OLD;
    if (dold > 0) flags |= MF_DATA_OLD;
    regs = regs_of(vm, o);
    n = JOBJ(vm, regs)->alen;
    for (i = 0; i < n; i++) {         /* the same node again: its options are replaced */
        jv r = js_array_get(vm, regs, i);
        if (r.t == JT_OBJ && wf_dom_node_index(vm, js_array_get(vm, r.a, 0)) == node) break;
    }
    if (i == n && n >= MO_REGS) return js_throw_err(vm, JE_RANGE, "MutationObserver: too many observed nodes (the guest keeps 64)");
    {
        uint32_t r = js_array_new(vm, 3);
        if (!r) return jv_undef();
        js_array_push(vm, r, target);
        js_array_push(vm, r, jv_int(flags));
        js_array_push(vm, r, filter);
        if (i == n) js_array_push(vm, regs, jv_obj(r));
        else js_array_set(vm, regs, i, jv_obj(r));
    }
    list = vm->mo_list;
    n = JOBJ(vm, list)->alen;
    for (i = 0; i < n && js_array_get(vm, list, i).a != o; i++) {}
    if (i == n) {
        if (n >= MO_OBSERVERS) return js_throw_err(vm, JE_RANGE, "MutationObserver: too many observers (the guest keeps 64)");
        js_array_push(vm, list, jv_obj(o));
    }
    g_on = 1;
    wf_dom_mo_enable(vm, 1);
    return jv_undef();
}

/* observe 0, disconnect 1, takeRecords 2 */
static jv mo_method(js_vm_t *vm, jv thisv, jv *argv, int argc, uint32_t m) {
    static const char *const names[] = { "observe", "disconnect", "takeRecords" };
    uint32_t q;
    if (!is_mo(vm, thisv)) {
        char msg[96];
        const char *a = "Illegal invocation: MutationObserver.prototype.";
        int i = 0, j = 0;
        while (a[j] && i < 80) msg[i++] = a[j++];
        for (j = 0; names[m][j] && i < 94; j++) msg[i++] = names[m][j];
        msg[i] = 0;
        return js_throw_err(vm, JE_TYPE, msg);
    }
    if (m == 0) return observe(vm, thisv.a, JARG(0), JARG(1));
    q = queue_of(vm, thisv.a);
    if (m == 1) {
        uint32_t regs = js_array_new(vm, 2), fresh = js_array_new(vm, 4);
        if (!regs || !fresh) return jv_undef();
        JOBJ(vm, thisv.a)->x1 = regs;
        JOBJ(vm, thisv.a)->x2 = fresh;
        return jv_undef();
    }
    {
        uint32_t fresh = js_array_new(vm, 4);
        if (!fresh) return jv_undef();
        JOBJ(vm, thisv.a)->x2 = fresh;
        return jv_obj(q);
    }
}

int js_mo_init(js_vm_t *vm) {
    uint32_t c;
    js_mo_reset();
    vm->mo_list = js_array_new(vm, 4);
    vm->p_mutobs = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    vm->p_mutrec = js_obj_new(vm, JS_CLASS_OBJECT, vm->p_object);
    if (!vm->mo_list || !vm->p_mutobs || !vm->p_mutrec) return -1;
    c = js_native_new(vm, "MutationObserver", mo_ctor, 1, 0);
    if (!c) return -1;
    js_define(vm, c, vm->s_prototype, jv_obj(vm->p_mutobs), 0);
    js_define(vm, vm->p_mutobs, vm->s_constructor, jv_obj(c), P_HIDDEN);
    js_def_native(vm, vm->p_mutobs, "observe", mo_method, 1, 0);
    js_def_native(vm, vm->p_mutobs, "disconnect", mo_method, 0, 1);
    js_def_native(vm, vm->p_mutobs, "takeRecords", mo_method, 0, 2);
    js_define(vm, vm->p_mutobs, vm->sym_to_string_tag, jv_str(KEY(vm, "MutationObserver")), P_CONF);
    js_define(vm, vm->p_mutrec, vm->sym_to_string_tag, jv_str(KEY(vm, "MutationRecord")), P_CONF);
    js_define(vm, vm->global, KEY(vm, "MutationObserver"), jv_obj(c), P_HIDDEN);
    js_define(vm, vm->global, KEY(vm, "WebKitMutationObserver"), jv_obj(c), P_HIDDEN);
    return 0;
}
