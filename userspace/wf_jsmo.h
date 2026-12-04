/* wf_jsmo.h - Lot 150 (US-031): MutationObserver for the page DOM of
 * wf_jsdom.c. The DOM calls the js_mo_note_* hooks from its few mutation
 * primitives (insert, detach, attribute set and remove, character data);
 * wf_jsmo.c turns them into MutationRecords for the observers whose
 * registrations are interested and delivers them in one microtask, as
 * browsers do. wf_jsdom.c gives wf_jsmo.c a narrow view of its nodes
 * through the wf_dom_* functions below (node indices, never pointers). */
#ifndef WF_JSMO_H
#define WF_JSMO_H

#include "wf_jsi.h"

/* ---- wf_jsdom.c: the nodes as wf_jsmo.c sees them ---- */
jv wf_dom_node_js(js_vm_t *vm, int k);                 /* the node's object, null for -1 */
int wf_dom_node_index(js_vm_t *vm, jv v);              /* -1 when v is not a DOM node */
int wf_dom_parent(int k);
int wf_dom_inclusive_ancestor(int a, int k);           /* a is k or contains k */
/* the current (decoded) value of attribute name, *found 0 when absent */
uint32_t wf_dom_attr_value(js_vm_t *vm, int k, const char *name, int nl, int *found);
uint32_t wf_dom_attr_name(js_vm_t *vm, const char *name, int nl);   /* lowercase, interned */
uint32_t wf_dom_char_data(js_vm_t *vm, int k);         /* text or comment data, decoded */
void wf_dom_report_throw(js_vm_t *vm);                 /* log an uncaught error and go on */
void wf_dom_mo_enable(js_vm_t *vm, int on);            /* hooks on once an observer observes */
void wf_dom_mo_mute(int on);                           /* the fragment parser does not notify */

/* ---- wf_jsmo.c ---- */
int js_mo_init(js_vm_t *vm);
void js_mo_reset(void);                                /* a new page: no observer, no batch */
/* a child change of target: added or removed is a node (the other -1),
 * prev / next its siblings at the time of the change */
void js_mo_note_child(js_vm_t *vm, int target, int added, int removed, int prev, int next);
void js_mo_note_attr(js_vm_t *vm, int target, const char *name, int nl);   /* before the change */
void js_mo_note_data(js_vm_t *vm, int target);                             /* before the change */
/* a compound change (innerHTML, textContent, replaceChildren, a fragment
 * insert) gives one childList record per target, as in browsers */
void js_mo_batch(js_vm_t *vm, int begin);

#endif
