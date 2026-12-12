/* wf_jsi.h - Lot 113: internals shared by wf_jsrt.c (values, strings,
 * objects), wf_jsparse.c (lexer, parser), wf_jsrun.c (interpreter),
 * wf_jslib.c (built-ins), wf_jsre.c (regular expressions) and
 * wf_jsdom.c (the page DOM). Every reference is an offset into the
 * realm's arena (0 is "none"). */
#ifndef WF_JSI_H
#define WF_JSI_H

#include <stdint.h>
#include "wf_js.h"
#include "wf_jsnum.h"

/* value tags */
enum { JT_UNDEF = 0, JT_NULL, JT_BOOL, JT_INT, JT_NUM, JT_STR, JT_OBJ, JT_EMPTY,
       JT_SYM            /* Lot 115: a symbol; a is its record (a js_str_t, see JS_SYM_*) */
};

/* object classes */
enum {
    JS_CLASS_OBJECT = 0, JS_CLASS_ARRAY, JS_CLASS_FUNC, JS_CLASS_NATIVE, JS_CLASS_BOUND, JS_CLASS_ERROR,
    JS_CLASS_BOOLEAN, JS_CLASS_NUMBER, JS_CLASS_STRING, JS_CLASS_REGEXP, JS_CLASS_ARGS, JS_CLASS_DATE,
    JS_CLASS_HOST, JS_CLASS_ITER, JS_CLASS_MAP, JS_CLASS_SET,
    JS_CLASS_PROMISE, JS_CLASS_GEN,          /* Lot 114 */
    JS_CLASS_SYMBOL,                         /* Lot 115: Object(symbol); JS_CLASS_ITER is now used */
    JS_CLASS_WEAKMAP, JS_CLASS_WEAKSET, JS_CLASS_WEAKREF, JS_CLASS_FINREG,  /* Lot 115: wf_jsweak.c */
    JS_CLASS_PROXY,                          /* Lot 115: wf_jsproxy.c (x0 target, x1 handler) */
    JS_CLASS_AGEN,                           /* Lot 115: an async generator (wf_jsco.c) */
    JS_CLASS_ABUF, JS_CLASS_TYPED, JS_CLASS_DVIEW,   /* Lot 150: wf_jstyped.c */
    JS_CLASS_TEXTENC, JS_CLASS_TEXTDEC,      /* Lot 150: wf_jstext.c */
    JS_CLASS_INTL,                           /* Lot 150: wf_jsintl.c (x0 kind, x1 options record) */
    JS_CLASS_MUTOBS,                         /* Lot 150: wf_jsmo.c (x0 callback, x1 registrations, x2 queue) */
    JS_CLASS_CRYPTO,                         /* Lot 150: wf_jscrypto.c (x0 0 crypto / 1 subtle, x1 the subtle object) */
    JS_CLASS_BLOB,                           /* Lot 150: wf_jsblob.c (x0 bytes ArrayBuffer, x1 type, x2 File record or 0) */
    JS_CLASS_FREADER,                        /* Lot 150: wf_jsblob.c (x0 readyState, x1 read generation, x2 record) */
    JS_CLASS_CKEY,                           /* Lot 151: wf_jssubtle.c (x0 key bytes ArrayBuffer, x1 record, x2 packed bits) */
    JS_CLASS_RSTREAM, JS_CLASS_RREADER,      /* Lot 151: wf_jsstream.c (x0 state record) */
    JS_CLASS_WSTREAM, JS_CLASS_WWRITER,      /* Lot 151: wf_jsstream.c */
    JS_CLASS_FORMDATA,                       /* Lot 151: wf_jsform.c (x0 entries array) */
    JS_CLASS_RCTRL, JS_CLASS_WCTRL, JS_CLASS_TSTREAM, JS_CLASS_TCTRL, JS_CLASS_RITER,   /* Lot 151: wf_jsstream.c (x0 slots) */
    JS_CLASS_QSTRAT,                         /* Lot 151: wf_jsstream.c (x0 0 count / 1 byte length) */
    JS_CLASS_RBCTRL, JS_CLASS_BYOBREADER, JS_CLASS_BYOBREQ,  /* Lot 152: wf_jsstream.c byte streams (x0 slots) */
    JS_CLASS_ASIGNAL, JS_CLASS_ACTRL, JS_CLASS_ETARGET   /* Lot 153: wf_jsabort.c (signal: x0 slots; controller: x0 the signal) */
};

typedef struct { uint32_t len; uint32_t hash; uint32_t interned; char s[4]; } js_str_t;

/* Lot 115: a symbol is a js_str_t record that is never interned: its
 * interned field says what it is, s holds the description and hash a
 * serial number (JS_SYM_NODESC set when Symbol() had no description).
 * Property keys stay plain uint32 refs, so a symbol key is compared by
 * identity like an interned string. */
#define JS_SYM_PUBLIC  2u
#define JS_SYM_PRIVATE 3u           /* a class private name (#x) */
#define JS_SYM_NODESC  0x80000000u
#define JS_STR_KIND_MASK 0xFFu      /* the kind: 0 plain, 1 interned, JS_SYM_* */
#define JS_KEY_IS_SYM(vm, k) ((JSTR(vm, k)->interned & JS_STR_KIND_MASK) >= JS_SYM_PUBLIC)
#define JS_KEY_IS_PRIV(vm, k) ((JSTR(vm, k)->interned & JS_STR_KIND_MASK) == JS_SYM_PRIVATE)
/* Lot 115 (wf_jsu16.c): the UTF-16 length of a string, cached above the kind */
#define JS_U16_INFO   0x100u       /* the bits below are valid */
#define JS_U16_ASCII  0x200u       /* every byte < 0x80: units = bytes */
#define JS_U16_SHIFT  10           /* the unit count (JS_U16_MAXC: too big to cache) */
#define JS_U16_MAXC   0x3FFFFFu

#define P_ENUM     1u
#define P_WRITE    2u
#define P_CONF     4u
#define P_ACCESSOR 8u
#define P_DEFAULT  (P_ENUM | P_WRITE | P_CONF)
#define P_HIDDEN   (P_WRITE | P_CONF)

typedef struct { uint32_t key; uint32_t flags; jv v; } js_prop_t;

#define O_EXT     1u      /* extensible */
#define O_FROZEN  2u

typedef struct {
    uint8_t cls, oflags;
    uint16_t nprop, pcap, pad;
    uint32_t proto, props;
    uint32_t arr, alen, acap;
    uint32_t x0, x1, x2;
} js_obj_t;

/* environments (scopes); vars reuse the property layout */
#define V_CONST 1u
#define V_LET   2u
#define V_TDZ   4u
#define V_SBUILD 8u   /* Lot 154: the slot alone holds its string, which has room to grow (wf_jsrun.c) */
enum { E_GLOBAL = 0, E_FUNC, E_ARROW, E_BLOCK, E_CATCH };
#define E_KIND(k) ((k) & 0xFFu)
#define E_CAPTURED 0x100u     /* a closure holds it: never recycled */

typedef struct {
    uint32_t parent;
    uint16_t n, cap;
    uint32_t vars;
    uint32_t kind;
    jv thisv;
    uint32_t fobj;       /* the called function (super, new.target) */
    uint32_t newtarget;
} js_env_t;

/* AST */
typedef struct {
    uint8_t k, op;
    uint16_t fl;
    uint32_t line;
    uint32_t a, b, c, d, next;
} js_node_t;

enum {
    N_NONE = 0,
    /* expressions */
    N_NUM, N_STR, N_TMPL, N_TTAG, N_IDENT, N_THIS, N_SUPER, N_ARRAY, N_OBJECT, N_PROP, N_FUNC, N_CLASS, N_UNARY,
    N_UPDATE, N_BINARY, N_LOGICAL, N_ASSIGN, N_COND, N_CALL, N_NEW, N_MEMBER, N_INDEX, N_SEQ, N_SPREAD,
    N_REGEX, N_NULL, N_TRUE, N_FALSE, N_UNDEF_LIT, N_NEWTARGET, N_ELISION,
    /* patterns */
    N_OPAT, N_APAT, N_PPROP, N_PELEM, N_PARAM,
    /* statements */
    N_PROG, N_VAR, N_DECL, N_EXPR, N_BLOCK, N_IF, N_FOR, N_FORIN, N_FOROF, N_WHILE, N_DOWHILE, N_RETURN,
    N_BREAK, N_CONTINUE, N_THROW, N_TRY, N_SWITCH, N_CASE, N_LABEL, N_EMPTY, N_FUNCDECL, N_CLASSDECL,
    N_VARNAME, N_METHOD, N_FIELD, N_DEBUGGER,
    /* Lot 114 */
    N_YIELD,          /* op 1: yield* (delegate) */
    N_AWAIT,
    /* Lot 115 */
    N_PRIVNAME        /* a: "#x"; evaluates to the class's private symbol (obj.#x is N_INDEX on it) */
};

/* Lot 115: N_METHOD / N_FIELD op values */
#define MK_PUBLIC  0
#define MK_PRIVATE 1      /* #x: a is the "#x" name */
#define MK_SBLOCK  2      /* N_FIELD: a static { } block, b its block statement */

/* Lot 114: N_FUNC op bits (the 16 fl bits are all taken) */
#define FK_GEN   1u       /* function* */
#define FK_ASYNC 2u       /* async function */

/* N_VAR op */
#define DK_VAR   0
#define DK_LET   1
#define DK_CONST 2

/* node flags */
#define F_ARROW     0x0001u
#define F_EXPRBODY  0x0002u
#define F_ARGS      0x0004u   /* body reads `arguments` */
#define F_METHOD    0x0008u
#define F_CTOR      0x0010u   /* class constructor */
#define F_DERIVED   0x0020u   /* class with extends */
#define F_STATIC    0x0040u
#define F_COMPUTED  0x0080u
#define F_REST      0x0100u
#define F_OPT       0x0200u   /* ?. on this link */
#define F_CHAIN     0x0400u   /* outermost link of an optional chain */
#define F_PREFIX    0x0800u
#define F_LEX       0x1000u   /* block declares let/const/class/function */
#define F_SHORT     0x2000u   /* shorthand property */
#define F_GETTER    0x4000u
#define F_SETTER    0x8000u

/* operators (punctuators and keyword operators) */
enum {
    OP_NONE = 0,
    OP_LBRACE, OP_RBRACE, OP_LPAREN, OP_RPAREN, OP_LBRACK, OP_RBRACK, OP_SEMI, OP_COMMA, OP_DOT, OP_ELLIPSIS,
    OP_QDOT, OP_QUESTION, OP_COLON, OP_ARROW,
    OP_LT, OP_GT, OP_LE, OP_GE, OP_EQ, OP_NE, OP_SEQ, OP_SNE,
    OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_MOD, OP_EXP, OP_INC, OP_DEC,
    OP_SHL, OP_SAR, OP_SHR, OP_BAND, OP_BOR, OP_BXOR, OP_NOT, OP_BNOT, OP_AND, OP_OR, OP_NULLISH,
    OP_ASSIGN, OP_ADD_A, OP_SUB_A, OP_MUL_A, OP_DIV_A, OP_MOD_A, OP_EXP_A, OP_SHL_A, OP_SAR_A, OP_SHR_A,
    OP_BAND_A, OP_BOR_A, OP_BXOR_A, OP_AND_A, OP_OR_A, OP_NULLISH_A,
    OP_TYPEOF, OP_VOID, OP_DELETE, OP_IN, OP_INSTANCEOF, OP_NEG, OP_PLUS,
    OP_COUNT
};

/* control state after a statement */
enum { CTL_NONE = 0, CTL_RETURN, CTL_BREAK, CTL_CONTINUE, CTL_THROW, CTL_ABORT };

#define JS_MAX_NATIVES 384
#define JS_ITAB 8192          /* interned string slots (power of two) */
#define JS_STACK_SIZE (384u * 1024u)
#define JS_STACK_RESERVE (48u * 1024u)   /* abort below this much free stack */
#define JS_LOG_MAX 8192
#define JS_MAX_DEPTH 64
#define JS_DEFAULT_BUDGET 4000000u
/* Lot 114: coroutines (generators, async functions) and microtasks */
#define JS_CO_STACK (192u * 1024u)       /* per started coroutine, in the arena */
#define JS_CALL_MARGIN (16u * 1024u)     /* calls stop this far above the abort threshold */
#define JS_CO_MAX 8                      /* coroutines holding a stack at once */
#define JS_JOBS_MAX 100000u              /* microtasks in one drain */
#define JS_UNHANDLED_MAX 16

/* JS_CLASS_FUNC objects use arr/alen/acap for: */
#define FN_HOME(o)  ((o)->arr)        /* home object (super lookups) */
#define FN_CLASS(o) ((o)->alen)       /* class node (instance fields) */
#define FN_FLAGS(o) ((o)->acap)
#define FN_CLASSCTOR 1u
#define FN_DERIVED   2u
#define FN_DEFAULT   4u               /* synthesized default constructor */

/* Lot 115: block kinds and collector bounds (wf_jsgc.c) */
enum {
    JK_SCAN = 0,      /* every word is a candidate */
    JK_LEAF,          /* no reference (strings, symbols) */
    JK_OBJ,           /* js_obj_t: proto, props, arr, x0..x2 */
    JK_COSTACK,       /* a coroutine stack: every word, also as a pointer */
    JK_ENV,           /* js_env_t */
    JK_PROPS,         /* js_prop_t[] (properties, scope variables) */
    JK_JVS,           /* jv[] (array elements, arguments) */
    JK_NODE,          /* js_node_t */
    JK_CO,            /* a coroutine record (wf_jsco.c scans it and the live part of its stack) */
    JK_WEAK           /* a weak table (wf_jsweak.c): its keys do not keep anything alive */
};
#define JS_GC_WEAK 64     /* weak tables the collector clears per run (more are kept strongly) */
#define JS_GC_CLASSES 16
#define JS_GC_MSTACK 512
#define JS_GC_MIN_STEP (256u * 1024u)
#define JS_GC_XROOTS 16   /* Lot 154: extra root areas (statics of the parser, JSON, RegExp) */

/* error kinds */
enum { JE_ERROR = 0, JE_TYPE, JE_RANGE, JE_SYNTAX, JE_REFERENCE, JE_URI, JE_EVAL, JE_COUNT };

struct js_vm {
    uint8_t *mem;
    uint32_t size, top, limit;            /* limit: start of the stack area */
    uint8_t *stack_top, *stack_base;
    uint32_t itab, icount;
    uint32_t atom_pin;                    /* Lot 156: one bit per intern slot, set for a pinned atom */
    uint32_t global, genv;
    uint32_t p_object, p_function, p_array, p_string, p_number, p_boolean, p_regexp, p_date, p_iter, p_map, p_set;
    uint32_t p_err[JE_COUNT];
    uint32_t c_object, c_array, c_function;
    int ctl;
    jv exc, ret;
    uint32_t label;                       /* break/continue label (str) or 0 */
    uint32_t steps, budget;
    int depth;
    int opt_short;
    int in_new;                           /* a native called through new */
    uint32_t super_this;                  /* a native called through super() */
    uint32_t free_env;                    /* recycled environments */
    uint32_t free_vars[8];                /* recycled var arrays, cap 4 << k */
    jv completion;                        /* value of the last expression statement */
    char err[200];
    int err_line;
    char log[JS_LOG_MAX];
    int log_len;
    js_native_fn nat[JS_MAX_NATIVES];
    uint32_t nat_magic[JS_MAX_NATIVES];
    int nnat;
    js_host_get_fn host_get;
    js_host_set_fn host_set;
    js_host_del_fn host_del;              /* Lot 115 */
    void *host_ctx;
    uint32_t rng;
    uint32_t date_now_lo, date_now_hi;    /* fixed clock (ms since 1970) */
    /* common interned names */
    uint32_t s_length, s_prototype, s_constructor, s_message, s_name, s_toString, s_valueOf, s_callee,
        s_arguments, s_get, s_set, s_value, s_writable, s_enumerable, s_configurable, s_index, s_input,
        s_lastIndex, s_join, s_stack, s_cause, s_default, s_empty, s_undefined, s_toJSON, s_next, s_done,
        s_raw, s_source, s_flags, s_global;
    /* parser output kept for the run */
    const char *src;
    int src_len;
    /* entry for js_eval on the private stack */
    int run_rc;
    uint32_t run_prog;
    jv run_out;
    jv run_fn, run_this;
    jv *run_argv;
    int run_argc;
    /* Lot 114: promises, generators, async functions (wf_jsco.c) */
    uint32_t p_promise, p_gen, c_promise;
    uint32_t co_cur;                      /* the running coroutine, 0 on the main stack */
    uint32_t co_free_stack;               /* recycled coroutine stacks */
    int co_live;
    uint32_t job_head, job_tail;          /* the microtask queue */
    uint32_t rec_free;                    /* recycled job and reaction records */
    uint32_t unhandled[JS_UNHANDLED_MAX];
    int nunhandled;
    uint32_t jobs_run, rejections_reported, rejections_lost;
    /* Lot 115: symbols and the iterator protocol (wf_jssym.c) */
    uint32_t p_symbol, c_symbol;
    uint32_t sym_iterator, sym_async_iterator, sym_has_instance, sym_to_primitive, sym_to_string_tag,
        sym_species, sym_unscopables, sym_is_concat_spreadable, sym_match;
    uint32_t sym_registry;                /* Symbol.for: an object from key to symbol */
    uint32_t sym_serial;
    uint32_t fn_iter_values, fn_iter_self; /* the built-in iterator methods (fast paths) */
    uint32_t fn_ta_values;                 /* Lot 154: %TypedArray%.prototype.values (live typed iterators) */
    uint32_t fn_str_iter, fn_map_iter, fn_set_iter;
    uint32_t s_description;
    uint32_t s_privm;                     /* " privm": the class scope's private method holder */
    uint32_t u16_str, u16_unit, u16_byte; /* wf_jsu16.c: the last index conversion (a cursor) */
    /* Lot 115: weak collections and Reflect (wf_jsweak.c) */
    uint32_t p_weakmap, p_weakset, p_weakref, p_finreg;
    /* Lot 150: typed arrays (wf_jstyped.c), text codecs (wf_jstext.c), Intl (wf_jsintl.c);
     * before gc_bits: scan_vm treats them as roots */
    uint32_t p_abuf, p_dview, p_typed, p_ta[9];
    uint32_t p_textenc, p_textdec;
    uint32_t p_intl[8];
    uint32_t p_mutobs, p_mutrec, mo_list;   /* Lot 150: wf_jsmo.c (the observers with registrations) */
    uint32_t p_blob, p_file, p_freader, p_progress, fr_pending, blob_urls;   /* Lot 150: wf_jsblob.c */
    uint32_t p_ckey;                      /* Lot 151: wf_jssubtle.c */
    uint32_t p_rstream, p_rreader, p_rctrl, p_wstream, p_wwriter, p_wctrl, p_tstream, p_tctrl;   /* Lot 151: wf_jsstream.c */
    uint32_t p_riter, p_cqs, p_bqs, p_textencs, p_textdecs;
    uint32_t p_rbctrl, p_byobreader, p_byobreq;   /* Lot 152: wf_jsstream.c byte streams */
    uint32_t p_zcomp, p_zdecomp;          /* Lot 153: CompressionStream, DecompressionStream */
    uint32_t p_formdata;                  /* Lot 151: wf_jsform.c */
    uint32_t p_asignal, p_actrl, p_domexc, p_etarget, p_event, p_cevent; /* Lot 153: wf_jsabort.c */
    uint32_t p_iterproto, p_mapiter, p_setiter, p_striter, p_ithelper, p_itwrap, c_iterator; /* Lot 153: wf_jsiter.c */
    uint32_t p_agen;                      /* Lot 115: async generator objects (wf_jsco.c) */
    /* Lot 115: arena reclaim (wf_jsgc.c) */
    uint32_t gc_bits, gc_bitmap_bytes;    /* the payload start bitmap */
    uint32_t gc_heap_lo;                  /* the first block header */
    uint32_t gc_free[JS_GC_CLASSES];      /* free lists by size class */
    uint32_t gc_free_bytes;
    uint32_t gc_since;                    /* bytes allocated since the last collection */
    uint32_t gc_live, gc_freed_last, gc_freed_total, gc_runs, gc_marked_bytes;
    uint32_t gc_mstack[JS_GC_MSTACK];
    int gc_msp, gc_overflow;
    uint32_t gc_last, gc_last_end;        /* a cache: the block a candidate fell in last */
    int gc_hold;                          /* > 0 while a script runs (on_stack) */
    int gc_stress, gc_poison, gc_off;
    uint32_t gc_weak[JS_GC_WEAK];         /* the weak tables reached in this run */
    int gc_nweak, gc_weak_strong;         /* how many; tables marked strongly (the list was full) */
    uint32_t gc_weak_cleared;             /* entries dropped in the last run */
    js_gc_roots_fn gc_roots;
    void *gc_roots_ctx;
    /* Lot 154: collection inside a run (wf_jsgc.c js_gc_run) */
    uint32_t gc_run_step, gc_run_every, gc_run_count, gc_run_next;
    int gc_run_off, gc_in;
    uint32_t gc_inrun_runs, gc_inrun_full;
    uint32_t sb_appends, sb_grows;        /* Lot 154: string builders (wf_jsrun.c) */
    const void *gc_xr_p[JS_GC_XROOTS];    /* Lot 154: C statics that hold references during a call */
    uint32_t gc_xr_n[JS_GC_XROOTS];
    int gc_nxr, gc_xr_over;
    /* Lot 153: a timer of the host (the page runtime): fn(arg) after ms;
     * 0 when there is none (AbortSignal.timeout then never fires) */
    int (*timer_hook)(js_vm_t *vm, jv fn, jv arg, uint32_t ms);
    /* Lot 156: atom (intern table) collection, wf_jsatom.c */
    int atom_pinned;                      /* the built-in atoms were pinned (first run) */
    int atom_keep;                        /* tests: keep every atom (the Lot 155 behaviour) */
    uint32_t atom_swept_last, atom_swept_total, atom_sweeps, atom_peak, atom_full_runs, atom_npinned;
};

#define JPTR(vm, r) ((void *)((vm)->mem + (r)))
#define JOBJ(vm, r) ((js_obj_t *)JPTR(vm, r))
#define JSTR(vm, r) ((js_str_t *)JPTR(vm, r))
#define JNODE(vm, r) ((js_node_t *)JPTR(vm, r))
#define JENV(vm, r) ((js_env_t *)JPTR(vm, r))

/* ---- wf_jsrt.c ---- */
jv jv_undef(void);
jv jv_null(void);
jv jv_bool(int b);
jv jv_int(int32_t i);
jv jv_num(jf64 n);                 /* an int32 value is stored as JT_INT */
jv jv_str(uint32_t r);
jv jv_obj(uint32_t r);
jv jv_empty(void);
jf64 jv_f64(jv v);                 /* JT_INT or JT_NUM */
int jv_is_num(jv v);
int jv_is_obj(jv v);
int jv_is_nullish(jv v);

uint32_t js_alloc(js_vm_t *vm, uint32_t n);          /* 0 on exhaustion (vm aborted) */
/* ---- wf_jsgc.c (Lot 115) ---- */
uint32_t js_alloc_k(js_vm_t *vm, uint32_t n, int kind);   /* JK_*: JK_LEAF holds no reference */
int js_gc_init(js_vm_t *vm);
int js_gc_busy(const js_vm_t *vm);
void js_gc_mark_ref(js_vm_t *vm, uint32_t r);
int js_gc_check(js_vm_t *vm);
void js_co_gc_scan(js_vm_t *vm, uint32_t c);        /* wf_jsco.c: a JK_CO record */
void js_co_gc_scan_running(js_vm_t *vm);            /* Lot 154: the stacks below the running coroutines */
uint32_t js_gc_block_bytes(js_vm_t *vm, uint32_t r); /* Lot 154: the payload size of a block */
/* Lot 154: a C static that holds references while the code that fills it
 * allocates (the parser state, JSON.stringify, the RegExp compiler):
 * scanned by every collection until popped. push returns the mark to give
 * to pop; past JS_GC_XROOTS areas no collection runs inside the run. */
int js_gc_root_push(js_vm_t *vm, const void *p, uint32_t bytes);
void js_gc_root_pop(js_vm_t *vm, int mark);
void js_abort(js_vm_t *vm, const char *msg);
uint32_t js_str_new(js_vm_t *vm, const char *s, int len);
uint32_t js_str_cat(js_vm_t *vm, uint32_t a, uint32_t b);
uint32_t js_str_c(js_vm_t *vm, const char *s);       /* NUL-terminated */
uint32_t js_intern(js_vm_t *vm, const char *s, int len);
uint32_t js_intern_str(js_vm_t *vm, uint32_t r);     /* the interned twin of r */
uint32_t js_intern_find(js_vm_t *vm, const char *s, int len);
/* ---- wf_jsatom.c (Lot 156) ---- */
#define JS_ITAB_LIMIT (JS_ITAB - JS_ITAB / 8)   /* atoms at once: the table stays 1/8 empty */
void js_atom_settle(js_vm_t *vm);       /* the collector, after marking: drop dead atoms */
int js_atom_pin_all(js_vm_t *vm);       /* pin every atom present now (the built-in names) */
int js_atom_pinned_slot(js_vm_t *vm, uint32_t slot);
int js_atom_reclaim(js_vm_t *vm);       /* the table is full: collect inside the run; 1 when room was made */
int js_str_eq(js_vm_t *vm, uint32_t a, uint32_t b);
int js_str_cmp(js_vm_t *vm, uint32_t a, uint32_t b);
uint32_t js_str_sub(js_vm_t *vm, uint32_t r, int from, int to);
int js_str_index_key(js_vm_t *vm, uint32_t key, uint32_t *idx);   /* "123" -> 123 */
uint32_t js_key_of_index(js_vm_t *vm, uint32_t idx);

uint32_t js_obj_new(js_vm_t *vm, int cls, uint32_t proto);
uint32_t js_array_new(js_vm_t *vm, uint32_t cap);
int js_array_push(js_vm_t *vm, uint32_t arr, jv v);
int js_array_set(js_vm_t *vm, uint32_t arr, uint32_t idx, jv v);
int js_array_set_len(js_vm_t *vm, uint32_t arr, uint32_t len);
jv js_array_get(js_vm_t *vm, uint32_t arr, uint32_t idx);
js_prop_t *js_own_prop(js_vm_t *vm, uint32_t obj, uint32_t key);
int js_define(js_vm_t *vm, uint32_t obj, uint32_t key, jv v, uint32_t flags);
int js_define_c(js_vm_t *vm, uint32_t obj, const char *name, jv v, uint32_t flags);
int js_define_accessor(js_vm_t *vm, uint32_t obj, uint32_t key, uint32_t getter, uint32_t setter, uint32_t flags);
int js_delete_own(js_vm_t *vm, uint32_t obj, uint32_t key);
uint32_t js_native_new(js_vm_t *vm, const char *name, js_native_fn fn, int nargs, uint32_t magic);
uint32_t js_def_native(js_vm_t *vm, uint32_t obj, const char *name, js_native_fn fn, int nargs, uint32_t magic);
int js_is_callable(js_vm_t *vm, jv v);
int js_is_array(js_vm_t *vm, jv v);

/* exceptions */
jv js_throw(js_vm_t *vm, jv v);
jv js_throw_err(js_vm_t *vm, int kind, const char *msg);
jv js_throw_err2(js_vm_t *vm, int kind, const char *msg, uint32_t s);
uint32_t js_error_new(js_vm_t *vm, int kind, uint32_t msg);

/* conversions (may call JavaScript: check vm->ctl after) */
int js_truthy(js_vm_t *vm, jv v);
jf64 js_to_number(js_vm_t *vm, jv v);
jv js_to_numeric(js_vm_t *vm, jv v);
int32_t js_to_int32(js_vm_t *vm, jv v);
uint32_t js_to_uint32(js_vm_t *vm, jv v);
jf64 js_to_integer(js_vm_t *vm, jv v);   /* ToIntegerOrInfinity */
uint32_t js_to_string(js_vm_t *vm, jv v);    /* a string ref */
uint32_t js_to_key(js_vm_t *vm, jv v);       /* interned string ref */
jv js_to_primitive(js_vm_t *vm, jv v, int hint_string);
uint32_t js_to_object(js_vm_t *vm, jv v);
uint32_t js_num_to_str(js_vm_t *vm, jf64 n);
jf64 js_str_to_num(js_vm_t *vm, uint32_t s);
int js_strict_eq(js_vm_t *vm, jv a, jv b);
int js_loose_eq(js_vm_t *vm, jv a, jv b);
int js_same_value_zero(js_vm_t *vm, jv a, jv b);
uint32_t js_typeof(js_vm_t *vm, jv v);

/* properties through the prototype chain and host hooks */
jv js_get(js_vm_t *vm, jv obj, uint32_t key);
jv js_get_recv(js_vm_t *vm, jv obj, uint32_t key, jv recv);
jv js_get_v(js_vm_t *vm, jv obj, jv key);
jv js_get_c(js_vm_t *vm, jv obj, const char *name);
int js_put(js_vm_t *vm, jv obj, uint32_t key, jv v);
int js_put_v(js_vm_t *vm, jv obj, jv key, jv v);
int js_has(js_vm_t *vm, uint32_t obj, uint32_t key);
int js_delete(js_vm_t *vm, jv obj, jv key);
uint32_t js_own_keys(js_vm_t *vm, uint32_t obj, int only_enum);   /* array of strings */
int js_instanceof(js_vm_t *vm, jv v, jv ctor);
jv js_length_of(js_vm_t *vm, jv obj, uint32_t *len);

/* console log */
void js_log_put(js_vm_t *vm, const char *s, int n);

/* ---- wf_jsparse.c ---- */
uint32_t js_parse(js_vm_t *vm, const char *src, int len, int as_function_body);
uint32_t js_node_new(js_vm_t *vm, int k, uint32_t line);

/* ---- wf_jsrun.c ---- */
jv js_call(js_vm_t *vm, jv fn, jv thisv, jv *argv, int argc);
jv js_construct(js_vm_t *vm, jv ctor, jv *argv, int argc, jv newtarget);
jv js_run_program(js_vm_t *vm, uint32_t prog);
void js_step(js_vm_t *vm);
uint32_t js_env_new(js_vm_t *vm, uint32_t parent, int kind);
int js_env_declare(js_vm_t *vm, uint32_t env, uint32_t name, jv v, uint32_t flags);
uint32_t js_closure(js_vm_t *vm, uint32_t fnode, uint32_t env);

/* ---- wf_jslib.c ---- */
int js_lib_init(js_vm_t *vm);
int js_lib2_init(js_vm_t *vm);      /* wf_jslib2.c: String, Number, Math, JSON, Date, Map, Set */
uint32_t js_ctor_new(js_vm_t *vm, const char *name, js_native_fn fn, int nargs, uint32_t proto);
jv js_this_number(js_vm_t *vm, jv thisv, int *ok);
uint32_t js_this_string(js_vm_t *vm, jv thisv);
uint32_t js_json_stringify(js_vm_t *vm, jv v, jv replacer, jv space, int *undef);
jv js_iter_values(js_vm_t *vm, jv v, uint32_t *arr_out);   /* spread/for-of source as an array */
uint32_t js_join(js_vm_t *vm, uint32_t arr, uint32_t sep);

/* a growing byte buffer in the arena (wf_jslib2.c); the old block is
 * left behind on growth, so a build costs at most twice its size */
typedef struct { uint32_t ref, len, cap; } js_sb_t;
void js_sb_init(js_vm_t *vm, js_sb_t *b);
void js_sb_put(js_vm_t *vm, js_sb_t *b, const char *s, int n);
void js_sb_str(js_vm_t *vm, js_sb_t *b, uint32_t str);
void js_sb_ch(js_vm_t *vm, js_sb_t *b, char c);
uint32_t js_sb_finish(js_vm_t *vm, js_sb_t *b);

/* ---- wf_jsco.c (Lot 114) ---- */
int js_co_init(js_vm_t *vm);
jv js_gen_new(js_vm_t *vm, uint32_t f, uint32_t env);
jv js_gen_step(js_vm_t *vm, uint32_t g, int mode, jv v, int *done);   /* mode 0 next, 1 throw, 2 return */
void js_gen_close(js_vm_t *vm, uint32_t g);
int js_is_gen(js_vm_t *vm, jv v);
jv js_agen_new(js_vm_t *vm, uint32_t f, uint32_t env);      /* Lot 115 */
int js_is_agen(js_vm_t *vm, jv v);
int js_agen_init(js_vm_t *vm);
jv js_co_yield(js_vm_t *vm, jv v, int delegate);
jv js_co_await(js_vm_t *vm, jv v);
jv js_async_call(js_vm_t *vm, uint32_t f, uint32_t env);
jv js_async_rejected(js_vm_t *vm);
int js_is_promise(js_vm_t *vm, jv v);
int js_promise_state(js_vm_t *vm, jv v, jv *value);    /* -1 not a promise, 0 pending, 1 fulfilled, 2 rejected */
void js_promise_react(js_vm_t *vm, uint32_t p, jv onf, jv onr);   /* Lot 151: PerformPromiseThen without a result */
uint32_t js_promise_of(js_vm_t *vm, jv v);                       /* Lot 151: PromiseResolve(%Promise%, v) */
void js_promise_handled(js_vm_t *vm, uint32_t p);                /* Lot 151: [[PromiseIsHandled]] = true */
uint32_t js_promise_new(js_vm_t *vm);
void js_promise_resolve(js_vm_t *vm, uint32_t p, jv x);
void js_promise_reject(js_vm_t *vm, uint32_t p, jv reason);
int js_jobs_drain(js_vm_t *vm);
int js_queue_microtask(js_vm_t *vm, jv fn);   /* Lot 150: a callable as a microtask (wf_jsco.c) */
/* wf_jsrun.c: the body of a function whose environment is ready */
jv js_fn_body(js_vm_t *vm, uint32_t f, uint32_t env);

/* ---- wf_jssym.c (Lot 115) ---- */
int js_sym_init(js_vm_t *vm);
jv jv_sym(uint32_t r);
uint32_t js_sym_new(js_vm_t *vm, uint32_t desc, uint32_t kind);   /* desc: a string ref or 0 */
uint32_t js_sym_descr(js_vm_t *vm, uint32_t sym);                  /* "Symbol(desc)" */
/* an iterator object over a snapshot array (keys(), values(), entries()) */
uint32_t js_iter_over(js_vm_t *vm, uint32_t arr);
/* Lot 154: a live iterator over a typed array (what: 0 keys, 1 values,
 * 2 entries); the length is read again at every step, no snapshot */
#define JS_ITER_TYPED 0x40000000u
uint32_t js_iter_typed(js_vm_t *vm, uint32_t ta, int what);
/* the element(s) a typed iterator gives at index i */
jv js_iter_typed_at(js_vm_t *vm, uint32_t ta, int what, uint32_t i);
/* the iterator protocol: 1 when v has an [Symbol.iterator] method other
 * than the built-in ones the fast paths know; *it gets the iterator and
 * *next its next method */
int js_iter_custom(js_vm_t *vm, jv v, jv *it, jv *next);
jv js_iter_step(js_vm_t *vm, jv it, jv next, int *done);
void js_iter_close(js_vm_t *vm, jv it);
uint32_t js_iter_take(js_vm_t *vm, jv v, int max);
uint32_t js_own_symbols(js_vm_t *vm, uint32_t obj, int only_enum);

/* ---- Lot 115: wf_jslib.c object internals shared with Reflect ---- */
int js_define_desc(js_vm_t *vm, uint32_t o, uint32_t key, jv desc, int throw_on_fail);
int js_set_proto(js_vm_t *vm, uint32_t o, uint32_t p);     /* 1 done, 0 refused */
jv js_desc_of(js_vm_t *vm, jv o, uint32_t key);

/* ---- Lot 115: wf_jsweak.c ---- */
int js_weak_init(js_vm_t *vm);
int js_reflect_set(js_vm_t *vm, jv target, uint32_t key, jv v, jv recv);

/* ---- Lot 115: wf_jsproxy.c ---- */
int js_proxy_init(js_vm_t *vm);
jv js_proxy_get(js_vm_t *vm, uint32_t p, uint32_t key, jv recv);
int js_proxy_set(js_vm_t *vm, uint32_t p, uint32_t key, jv v, jv recv);
int js_proxy_has(js_vm_t *vm, uint32_t p, uint32_t key);
int js_proxy_delete(js_vm_t *vm, uint32_t p, uint32_t key);
jv js_proxy_desc(js_vm_t *vm, uint32_t p, uint32_t key);
int js_proxy_define(js_vm_t *vm, uint32_t p, uint32_t key, jv desc);
uint32_t js_proxy_keys(js_vm_t *vm, uint32_t p, int only_enum, int symbols);
jv js_proxy_getproto(js_vm_t *vm, uint32_t p);
int js_proxy_setproto(js_vm_t *vm, uint32_t p, uint32_t proto);
jv js_proxy_call(js_vm_t *vm, uint32_t p, jv thisv, jv *argv, int argc);
jv js_proxy_construct(js_vm_t *vm, uint32_t p, jv *argv, int argc, jv newtarget);
uint32_t js_proxy_target(js_vm_t *vm, uint32_t p);
int js_proxy_is_array(js_vm_t *vm, jv v);       /* a proxy whose final target is an array */
/* A weak table (JK_WEAK): used and cap, then cap entries of three values:
 * k the weak key (empty: a free slot), v the value (alive while k is), t a
 * second weak value (FinalizationRegistry's unregister token). The
 * collector keeps v alive only through k and clears k, v and t when k
 * dies, and t alone when t dies. */
typedef struct { uint32_t used, cap; } js_weak_t;
typedef struct { jv k, v, t; } js_weak_ent_t;
#define JWEAK_ENT(vm, b) ((js_weak_ent_t *)JPTR(vm, (b) + (uint32_t)sizeof(js_weak_t)))
/* private names: a TypeError for a missing member */
jv js_priv_missing(js_vm_t *vm, uint32_t key, int write);

/* ---- wf_jsu16.c (Lot 115): UTF-16 units over UTF-8 bytes ---- */
uint32_t js_str_units(js_vm_t *vm, uint32_t r);
int js_str_ascii(js_vm_t *vm, uint32_t r);
int js_u16_off(js_vm_t *vm, uint32_t r, uint32_t unit, int *mid);
uint32_t js_u16_unit_of(js_vm_t *vm, uint32_t r, int off);
int js_u16_at(js_vm_t *vm, uint32_t r, uint32_t unit);
int js_u16_cp_at(js_vm_t *vm, uint32_t r, uint32_t unit);
uint32_t js_u16_sub(js_vm_t *vm, uint32_t r, uint32_t from, uint32_t to);
int js_u8_step(js_vm_t *vm, uint32_t r, int i);
uint32_t js_u16_join(js_vm_t *vm, uint32_t a, uint32_t b);
uint32_t js_u16_lone_at(const char *s, int left);

/* ---- wf_jsre.c ---- */
int js_regexp_init(js_vm_t *vm);
uint32_t js_regexp_new(js_vm_t *vm, uint32_t source, uint32_t flags);
/* a literal: the compiled program is kept in *cache for the next evaluation */
uint32_t js_regexp_lit(js_vm_t *vm, uint32_t source, uint32_t flags, uint32_t *cache);
/* exec at lastIndex rules; returns the match array or null */
jv js_regexp_exec(js_vm_t *vm, uint32_t re, uint32_t str);
int js_is_regexp(js_vm_t *vm, jv v);
#define JS_RE_MAXCAP 32
/* find the first match at or after byte start; caps gets 2 * ncap
 * offsets (start, end; -1 when a group did not take part). 1 on a
 * match, 0 on none, -1 when the run aborted (budget) */
int js_regexp_search(js_vm_t *vm, uint32_t re, uint32_t str, int start, int *caps);
int js_regexp_ncap(js_vm_t *vm, uint32_t re);      /* groups + 1 */
uint32_t js_regexp_names(js_vm_t *vm, uint32_t re);  /* Lot 115: array of group names, or 0 */
int js_regexp_global(js_vm_t *vm, uint32_t re);
/* the exec() result array for a match */
jv js_regexp_result(js_vm_t *vm, uint32_t re, uint32_t str, const int *caps);

/* ---- wf_jstyped.c (Lot 150) ---- */
int js_typed_init(js_vm_t *vm);
uint32_t js_f64_to_f32(jf64 a);
jf64 js_f32_to_f64(uint32_t b);
uint32_t js_typed_len(js_vm_t *vm, uint32_t o);
int js_typed_oob(js_vm_t *vm, uint32_t o);     /* Lot 154: detached or out of bounds */
uint32_t js_typed_new(js_vm_t *vm, int kind, uint32_t len);     /* kind 1: Uint8Array */
jv js_typed_get(js_vm_t *vm, uint32_t o, uint32_t idx);
int js_typed_put(js_vm_t *vm, uint32_t o, uint32_t idx, jv v);
int js_typed_key(js_vm_t *vm, uint32_t o, uint32_t key, uint32_t *idx);
uint8_t *js_buffer_bytes(js_vm_t *vm, jv v, uint32_t *len);
int js_typed_kind(js_vm_t *vm, uint32_t o);    /* 0 Int8 .. 6 Uint32, 7 Float32, 8 Float64 */
uint32_t js_abuf_new(js_vm_t *vm, uint32_t n); /* a zero-filled ArrayBuffer; 0 after a RangeError */
int js_is_buffer_source(js_vm_t *vm, jv v);
int js_view_parts(js_vm_t *vm, jv v, uint32_t *buf, uint32_t *off, uint32_t *blen, int *kind);   /* Lot 152 */
int js_view_esize(int kind);
uint32_t js_view_make(js_vm_t *vm, int kind, uint32_t buf, uint32_t off, uint32_t count);
int js_typed_disp(js_vm_t *vm, jv v, char *out, int max);
#define JS_TA_UINT8 1
/* ---- wf_jscrypto.c (Lot 150) ---- */
int js_crypto_init(js_vm_t *vm);
void js_crypto_entropy(const uint8_t *seed, int n);   /* the host's entropy: mixed into the key */
int js_crypto_seeded(void);                           /* 0: unseeded, the values are predictable */
void js_crypto_random(js_vm_t *vm, uint8_t *out, uint32_t n);
int js_crypto_hash(int alg, const uint8_t *d, uint32_t n, uint8_t *out);   /* 1 SHA-1 .. 4 SHA-512 */
/* Lot 151: streaming hashes (wf_jscrypto.c) and SubtleCrypto (wf_jssubtle.c) */
typedef struct { int alg; uint32_t pad; uint64_t st[32]; } js_hash_t;
int js_hash_init(js_hash_t *h, int alg);
void js_hash_update(js_hash_t *h, const uint8_t *d, uint32_t n);
int js_hash_final(js_hash_t *h, uint8_t *out);
int js_hash_size(int alg);
int js_hash_block(int alg);
int js_subtle_init(js_vm_t *vm, uint32_t subtle_proto);
int js_crypto_alg_of(const char *s, int n);     /* digest names: 1..4, 0 unknown */
uint32_t js_dom_error(js_vm_t *vm, const char *msg, const char *name, int code);   /* DOMException or Error */
jv js_throw_dom(js_vm_t *vm, const char *msg, const char *name, int code);
void js_chacha20_block(const uint8_t key[32], uint32_t ctr, const uint8_t nonce[12], uint8_t out[64]);
/* ---- wf_jstext.c (Lot 150) ---- */
int js_text_init(js_vm_t *vm);
uint32_t js_text_utf8(js_vm_t *vm, uint32_t s, uint8_t *out, uint32_t cap);   /* USVString UTF-8, full length */
uint32_t js_text_decode(js_vm_t *vm, const uint8_t *in, uint32_t n, const char *label, int ll);   /* BOM sniffing */
/* ---- wf_jsblob.c (Lot 150) ---- */
int js_blob_init(js_vm_t *vm);
int js_is_blob(js_vm_t *vm, jv v);
uint8_t *js_blob_bytes(js_vm_t *vm, jv v, uint32_t *len, uint32_t *type);    /* type: string ref */
uint32_t js_blob_new(js_vm_t *vm, const uint8_t *d, uint32_t n, const char *type, int tl);   /* 0 after a throw */
uint32_t js_file_new(js_vm_t *vm, jv blob, uint32_t name, uint32_t type);        /* Lot 151: a File sharing the bytes */
uint32_t js_file_name(js_vm_t *vm, jv v);                                       /* Lot 151: 0 unless a File */
uint32_t js_blob_url_create(js_vm_t *vm, jv blob, const char *origin);       /* "blob:origin/uuid" */
void js_blob_url_revoke(js_vm_t *vm, jv url);
int js_blob_url_lookup(js_vm_t *vm, uint32_t url, jv *blob);                 /* 1 when registered */
/* ---- wf_jsstream.c (Lot 151) ---- */
int js_stream_init(js_vm_t *vm);
/* ---- wf_jsabort.c (Lot 153) ---- */
int js_abort_init(js_vm_t *vm);
int js_domexc_code(js_vm_t *vm, uint32_t name);
uint32_t js_domexc_new(js_vm_t *vm, uint32_t msg, uint32_t name);
uint32_t js_domexc_c(js_vm_t *vm, const char *msg, const char *name);
int js_signal_is(js_vm_t *vm, jv v);
uint32_t js_signal_new(js_vm_t *vm);
int js_signal_aborted(js_vm_t *vm, jv sig, jv *reason);
int js_signal_add(js_vm_t *vm, uint32_t s, jv fn);
void js_signal_remove(js_vm_t *vm, uint32_t s, jv fn);
void js_signal_abort(js_vm_t *vm, uint32_t s, jv reason);
jv js_throw_received(js_vm_t *vm, const char *pre, jv v);
/* Lot 153: wf_jstyped.c detach */
int js_abuf_detached(js_vm_t *vm, uint32_t b);
uint32_t js_abuf_transfer(js_vm_t *vm, uint32_t b);
uint32_t js_abuf_clone(js_vm_t *vm, uint32_t b);
uint32_t js_abuf_placeholder(js_vm_t *vm);
void js_abuf_move(js_vm_t *vm, uint32_t dst, uint32_t src);
uint32_t js_view_clone(js_vm_t *vm, uint32_t v, uint32_t nb);
uint32_t js_blob_clone(js_vm_t *vm, uint32_t b);
int js_is_rstream(js_vm_t *vm, jv v);
int js_rstream_locked(js_vm_t *vm, jv v);
int js_rstream_disturbed(js_vm_t *vm, jv v);
uint32_t js_rstream_of_bytes(js_vm_t *vm, jv buffer);        /* a stream of Uint8Array chunks (1 MiB) of an ArrayBuffer */
/* Lot 154: each chunk to fn as it is read (0 go on, -1 + *err cancel);
 * a promise of the byte count; max bytes in all (0: no bound) */
typedef int (*js_chunk_fn)(js_vm_t *vm, jv ctx, const uint8_t *d, uint32_t n, jv *err);
uint32_t js_rstream_each(js_vm_t *vm, jv stream, js_chunk_fn fn, jv ctx, uint32_t max);
uint32_t js_rstream_collect(js_vm_t *vm, jv stream);          /* a promise of an ArrayBuffer of every chunk */
/* ---- wf_jsiter.c (Lot 153): %IteratorPrototype%, Iterator, the iterator helpers ---- */
int js_iterh_init(js_vm_t *vm);
/* ---- wf_jsintl.c (Lot 150) ---- */
int js_intl_init(js_vm_t *vm);
/* Number.prototype.toLocaleString(locales, options) through Intl.NumberFormat */
jv js_intl_number_locale(js_vm_t *vm, jf64 x, jv locales, jv options);
jv js_intl_locale_compare(js_vm_t *vm, uint32_t a, uint32_t b, jv locales, jv options);
jv js_intl_date_locale(js_vm_t *vm, jf64 t, int which, jv locales, jv options);   /* which 0 all, 1 date, 2 time */

/* wf_jsu16.c: String.fromCharCode units into a builder */
void js_u16_put_units(js_vm_t *vm, js_sb_t *b, const uint32_t *u, int n);

#define JARG(i) ((i) < argc ? argv[(i)] : jv_undef())
#define JCK(vm) do { if ((vm)->ctl) return jv_undef(); } while (0)

#endif
