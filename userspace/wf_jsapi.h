/* wf_jsapi.h - Lot 114: the web APIs of the page realm beside the DOM
 * and the network (wf_jsapi.c): URL and URLSearchParams, FormData,
 * localStorage and sessionStorage, AbortController and AbortSignal,
 * DOMException. Internal to the page pass (wf_jsdom.c sets them up).
 *
 * Bounds and limits (said in docs/lot114_plan.md):
 * - URL follows the WHATWG parser for the common cases: special schemes
 *   (http, https, ws, wss, ftp, file) with an authority, other schemes
 *   with an authority or an opaque path, relative references against a
 *   base, dot segments, default ports, percent-encoding of the bytes the
 *   standard encodes. No IDNA (hosts are lowercased ASCII), no IPv6 or
 *   IPv4 number forms beyond copying them, at most WF_JSAPI_URL_MAX bytes.
 * - localStorage and sessionStorage live in the shell process (a static
 *   store of WF_JSAPI_STORE_BYTES for keys and values, WF_JSAPI_STORE_ITEMS
 *   items, WF_JSAPI_STORE_ORIGINS origins, the oldest origin dropped for
 *   a new one): they last across pages until the shell ends, never on
 *   disk. Items are read with getItem/setItem/removeItem/key/clear and
 *   length (no named properties). A full store throws QuotaExceededError.
 * - FormData holds strings and (Lot 151) File values (a Blob becomes a
 *   File named "blob" or the filename); a FormData body is sent as
 *   multipart/form-data with a fixed boundary, a URLSearchParams body
 *   as urlencoded. Response.formData() parses both (at most
 *   WF_JSAPI_FORM_PARTS parts).
 * - entries(), keys() and values() return (Lot 151) array iterators of
 *   a snapshot of the list, not live "URLSearchParams Iterator" objects. */
#ifndef WF_JSAPI_H
#define WF_JSAPI_H

#include "wf_jsi.h"

#define WF_JSAPI_URL_MAX 2048
#define WF_JSAPI_STORE_BYTES 32768
#define WF_JSAPI_STORE_ITEMS 256
#define WF_JSAPI_STORE_ORIGINS 8
#define WF_JSAPI_BOUNDARY "----mohhdyFormBoundary114"
#define WF_JSAPI_FORM_PARTS 256

/* the constructors and localStorage/sessionStorage on the global object;
 * page_url gives the storage origin. 0 or -1. */
int js_api_init(js_vm_t *vm, const char *page_url);
/* Lot 115: the arena references this module keeps in statics (wf_jsgc.c) */
void js_api_gc_roots(js_vm_t *vm);

/* a fetch or XMLHttpRequest body: a URLSearchParams (urlencoded) or a
 * FormData (multipart) as its string and content type; 1 when body was
 * one of them, 0 otherwise (the caller converts it to a string) */
int js_api_body(js_vm_t *vm, jv body, uint32_t *str, const char **ctype);

/* Lot 151: body bytes as a new FormData by their content type
 * (multipart/form-data with a boundary, or urlencoded); a TypeError
 * (jv_undef with vm->ctl set) when the type is neither or the body does
 * not parse */
jv js_api_formdata(js_vm_t *vm, const char *body, int n, const char *ctype, int cl);

/* an AbortSignal: 1 when it is aborted (*reason set), 0 when not or not
 * a signal */
int js_api_aborted(js_vm_t *vm, jv signal, jv *reason);

/* the storage store, for tests: forget every item */
void js_api_store_reset(void);

/* Lot 114, for wf_jshist.c: a DOMException object (name gives the code) */
uint32_t js_api_domexc(js_vm_t *vm, const char *msg, const char *name);
/* rel resolved against the absolute base by the URL parser into out
 * (serialized); 0, or -1 when either does not parse or out is short */
int js_api_resolve(const char *rel, const char *base, char *out, int cap);
/* 1 when the absolute URLs a and b differ at most in path, query and
 * fragment (history.pushState's rule), 0 otherwise */
int js_api_same_document(const char *a, const char *b);
/* 1 for a URL, URLSearchParams, FormData, Storage, AbortSignal or
 * AbortController object (structuredClone refuses them) */
int js_api_platform(js_vm_t *vm, jv v);

/* from wf_jsdom.c: the named controls of a form element as [name, value]
 * pairs pushed onto list (submit buttons, files and disabled controls
 * left out, boxes only when checked); 0, or -1 when form is not a form */
int wf_jsdom_form_pairs(js_vm_t *vm, jv form, uint32_t list);

#endif
