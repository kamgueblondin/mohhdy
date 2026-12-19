/* userspace/webeng.h - Lot 6 (US-031, US-043, US-045): minimal guest web
 * engine. Pure C, no libc, no JavaScript, no Chromium/WebKit.
 *   parse: HTML tokenizer and DOM tree (nesting, void elements, implied
 *          </p> and </li>, comments, entities, <style> collected, <script>
 *          skipped and counted).
 *   style: CSS rules from <style> and style="" (type, .class, #id,
 *          compounds, one descendant combinator, comma groups), cascade by
 *          specificity then source order, inherited color/bold/align, a
 *          user-agent sheet.
 *   layout: block boxes (margin, border, padding, width/height px or %)
 *          stacked vertically, inline text flowed in line boxes of the
 *          8x8 font (8 px per char, 10 px per line), text-align, <br>.
 *          intrinsic text/box sizes; flex packing and alignment on both
 *          axes; bounded grid tracks/placement, table colspan and clipping.
 *          Lot 56: position absolute against the nearest positioned box,
 *          flex order, reverse and wrap-reverse, table rowspan and
 *          two-axis border-spacing, pre and pre-line whitespace, auto
 *          margins on the flex main axis, clear, line-height, text-indent,
 *          inline-block, table vertical-align and absolute z-index.
 *          No margin collapsing,
 *          bounded floats, tables, local images; no font loading or JavaScript.
 *   paint: display list (os_fb_web_item_t) drawn by the OS-UI web pane.
 * US-043: phase counters (we_perf_t). US-045: DOM dump, box inspector,
 * diagnostics console. */
#ifndef MOHHDY_WEBENG_H
#define MOHHDY_WEBENG_H
#include <stdint.h>
#include "os_syscalls.h"
#include "wf_geom.h"            /* Lot 104 */

/* Lot 71: WE_POOL raised for text heavy pages. Long pages are cut into
 * sections of at most 120 nodes by wf_section (the reader view), so the
 * node and item tables keep their size: WE_MAX_ITEMS is the scene
 * limit, the image and layout workspaces are sized by it. */
#define WE_MAX_NODES 160
#define WE_MAX_ITEMS OS_FB_WEB_ITEMS
#define WE_MAX_RULES 64
/* Lot 74: cascade layers (@layer): names of one level, the parent, the
 * rank (post-order: sublayers before their layer, unlayered last) */
#define WE_LAYERS_MAX 16
#define WE_LAYER_NAME 24
#define WE_VARS_MAX 12   /* lot 73: custom properties per element */
#define WE_HINTS_MAX 8   /* lot 73: presentational attributes per element */
#define WE_POOL 32768
/* Lot 116: the longest attribute value read (a longer one is refused
 * whole, "attribute exceeds limit"): 255 bytes, and 1279 for style (the
 * reader writes box lengths with math expressions there, wf_html.c) */
#define WE_ATTR_MAX 255
#define WE_STYLE_ATTR_MAX 1279
#define WE_TEXT_SOURCE_MAX 512
#define WE_CSS_MAX 2048
#define WE_MAX_DIAG 8
#define WE_DIAG_LEN 48
#define WE_DEPTH_MAX 24
#define WE_CHAR_W 8
#define WE_LINE_H 10
/* Lot 69: font sizes. 16 px is the 8x10 cell (scale 4 quarters); a node
 * renders at round(font_px / 4) quarters, clamped to 4..16 (16..64 px).
 * The kernel has no font below the 8 px cell: smaller sizes are laid out
 * and drawn at 16 px (documented limit). */
#define WE_FONT_PX_DEFAULT 16
#define WE_FONT_PX_MIN 4
#define WE_FONT_PX_MAX 64
int we_font_q(int font_px);
int we_parse_font_size(const char *v, int vl, int parent_px, int *out_px);
/* Lot 117: font-relative lengths. A context gives, in hundredths of a
 * px, the font size (em, ic; ex, ch and cap from its 8x8 glyph scale),
 * the root font size (rem), the line height (lh) and the root line
 * height (rlh). */
typedef struct { int font100, root100, lh100, rlh100; int vw, vh, vertical; int cqw, cqh; } we_unit_ctx_t;
/* Lot 118: vw/vh are the viewport in px for the viewport-percentage units
 * (vw, vh, vi, vb, vmin, vmax and their sv/lv/dv forms; 0: 640 x 480),
 * vertical a vertical root writing mode (vi is then vh).
 * Lot 119: cqw/cqh are the content box in px of the query container for
 * the container units (cqw, cqh, cqi, cqb, cqmin, cqmax); 0: none, the
 * units are then the viewport ones (CSS Conditional 5, 7). */
/* "1.5em", "-2rem", ".25ch": hundredths of a px (three decimals read, the
 * whole part at most 2000); 0, or -1 for px, numbers and other units */
int we_unit_len100(const char *v, int len, const we_unit_ctx_t *c, int *h100);
/* font-size against the parent context (keywords, smaller/larger, px and
 * pt with decimals, em/% of the parent, rem, ex, ch, cap, ic, lh, rlh and
 * calc/min/max/clamp of them): hundredths of a px within
 * WE_FONT_PX_MIN..WE_FONT_PX_MAX px, 0, or -1 when refused */
int we_font_size100(const char *v, int vl, const we_unit_ctx_t *parent, int *out100);
/* Lot 118: a math value (calc, min, max, clamp, round, mod, rem, abs,
 * sign, pow, sqrt, hypot, log, exp, sin, cos, tan, asin, acos, atan,
 * atan2; the constants e, pi, infinity, -infinity, NaN) in the context c
 * (0: the defaults), percentages of basis px: *type is WE_MATH_NUMBER,
 * WE_MATH_LENGTH or WE_MATH_ANGLE and *milli its used value in
 * thousandths of a number, px or degree (NaN is 0, the infinities
 * +-1e9); 0, or -1 when refused or past the range. */
#define WE_MATH_NUMBER 0
#define WE_MATH_LENGTH 1
#define WE_MATH_ANGLE 2
int we_math_milli(const char *v, int len, const we_unit_ctx_t *c, int basis, int *type, int *milli);
#define WE_TEXT_BASELINE 9
#define WE_TRACKS_MAX 8
#define WE_GRID_ROWS_MAX WE_MAX_NODES
/* Static layout/measure/clip scratch; document storage is caller-owned. */
#define WE_LAYOUT_WORKSPACE_MAX (512 * 1024)
#define WE_MEASURE_BUDGET (WE_MAX_NODES * WE_MAX_NODES)
#define WE_TRACK_AUTO (-32768)
/* lot 80: a percentage track is stored as WE_TRACK_PCT - pct (pct 0..2000),
 * resolved against track_base at layout; never aliases fr (-1..-8) or auto. */
#define WE_TRACK_PCT (-30000)
#define WE_TRACK_IS_PCT(v) ((v) <= WE_TRACK_PCT && (v) >= WE_TRACK_PCT - 2000)
/* lot 81: a linear calc() track (px + pct) is stored as WE_TRACK_CALC - slot,
 * the slot indexing the node's track_calc table (template axis 0: 0..11,
 * axis 1: 12..23, grid-auto-columns: 24..27, grid-auto-rows: 28..31). */
#define WE_TRACK_CALC (-29000)
#define WE_TRACK_CALC_MAX 32
#define WE_TRACK_IS_CALC(v) ((v) <= WE_TRACK_CALC && (v) > WE_TRACK_CALC - WE_TRACK_CALC_MAX)
#define WE_TRACK_IS_MARK(v) (WE_TRACK_IS_PCT(v) || WE_TRACK_IS_CALC(v))
#define WE_GRID_AREAS_MAX 8
#define WE_GRID_NAME_MAX 16
#define WE_GRID_LINE_ALIASES 2
/* Lot 73: we_node_t.form_type of a form control */
enum {
    WE_FORM_NONE = 0, WE_FORM_TEXT, WE_FORM_PASSWORD, WE_FORM_CHECKBOX, WE_FORM_RADIO,
    WE_FORM_SUBMIT, WE_FORM_RESET, WE_FORM_BUTTON, WE_FORM_HIDDEN,
    WE_FORM_FILE,   /* Lot 75: input type=file, multipart only */
    WE_FORM_COLOR,  /* Lot 76: input type=color (#rrggbb) */
    WE_FORM_DATE    /* Lot 76: input type=date (YYYY-MM-DD) */
};

typedef struct { char name[WE_TRACKS_MAX + 1][WE_GRID_LINE_ALIASES][WE_GRID_NAME_MAX]; } we_grid_names_t;
/* Lot 74: live state of the form controls of a page, kept by the caller
 * across renders (we_set_forms). Control k is the k-th input, select,
 * textarea, button or details in document order. An entry with set = 0
 * shows the markup; a click or a key copies the markup state first. */
#define WE_FSTATE_MAX 32
#define WE_TARGET_MAX 32
#define WE_BOXSCROLL_MAX 8
#define WE_FSTATE_VAL 64
typedef struct {
    uint8_t set, checked, sel, len;   /* checked: box, radio, open details; sel: option */
    uint32_t selmask;                 /* list box: selected options (first 32) */
    char val[WE_FSTATE_VAL];          /* text, password, textarea value */
} we_fstate_t;
/* Lot 77: up to WE_FFILE_MAX_N absolute paths per type=file control. */
#define WE_FFILE_MAX_N 4
#define WE_FFILE_PATH 56
typedef struct {
    uint8_t npaths;                   /* 0..WE_FFILE_MAX_N */
    char paths[WE_FFILE_MAX_N][WE_FFILE_PATH];
} we_ffile_pack_t;
typedef struct {
    int16_t focus;        /* focused control, -1 none */
    int16_t submitter;    /* control of the requested submission, -1 implicit */
    int16_t submit_form;  /* node of the form to submit, -1 none */
    uint16_t edits, toggles, submits, resets, refused;
    uint8_t autofocused;  /* the autofocus control was focused once */
    we_fstate_t c[WE_FSTATE_MAX];
    we_ffile_pack_t files[WE_FSTATE_MAX]; /* Lot 77: type=file path packs */
    char target[WE_TARGET_MAX];   /* the URL fragment: the :target element id, "" none */
    char scroll_id[WE_BOXSCROLL_MAX][WE_TARGET_MAX];
    int16_t scroll_y[WE_BOXSCROLL_MAX];
    int16_t scroll_x[WE_BOXSCROLL_MAX];   /* Lot 108: the offsets along x */
    uint8_t nscroll;
} we_forms_t;
/* we_form_click / we_form_key results */
enum { WE_FACT_NONE = 0, WE_FACT_CHANGED = 1, WE_FACT_SUBMIT = 2 };
/* keys of we_form_key beside ASCII 32..126 */
#define WE_KEY_BACKSPACE 8
#define WE_KEY_TAB 9
#define WE_KEY_ENTER 13
#define WE_KEY_ESC 27
#define WE_KEY_UP 0x101
#define WE_KEY_DOWN 0x102
#define WE_KEY_SHIFT_TAB 0x103
#define WE_KEY_LEFT 0x104
#define WE_KEY_RIGHT 0x105
/* a form submission: urlencoded or multipart/form-data (Lot 75) */
#define WE_FREQ_URL 512
#define WE_FREQ_BODY 8192
#define WE_FREQ_CTYPE 96
#define WE_FREQ_BOUNDARY 48
#define WE_FFILE_MAX 2048   /* max bytes read from a VFS file part */
typedef struct {
    uint8_t post;          /* method=post */
    uint8_t multipart;     /* 1: body is multipart, ctype set */
    uint8_t target_blank;  /* Lot 76: formtarget=_blank on the submitter/form */
    int16_t form;          /* node of the form */
    char url[WE_FREQ_URL]; /* GET: action (no query, no fragment) ? body; POST: action */
    char body[WE_FREQ_BODY];
    int body_len;
    char ctype[WE_FREQ_CTYPE];     /* Lot 75: Content-Type (with boundary) */
    char boundary[WE_FREQ_BOUNDARY];
    char target[16];       /* Lot 76: formtarget name (_self / _blank / custom) */
} we_form_req_t;

/* Lot 61: an edge is auto, a line number, a name with an occurrence
 * (nth, negative counts from the end) or a span. A named span counts
 * lines carrying edge[] from the opposite resolved edge. */
typedef struct {
    char edge[2][WE_GRID_NAME_MAX];
    uint8_t span[2], active;
    int8_t nth[2];
    uint8_t named_span[2], bare[2];
    /* Plain numeric placement kept so subgrid clamping can be undone. */
    uint8_t plain_start, plain_span;
} we_grid_request_t;
#define WE_TRACK_LIMIT 2000
enum { WE_AUTO_REPEAT_NONE, WE_AUTO_FILL, WE_AUTO_FIT };
enum { WE_FIT_FILL, WE_FIT_CONTAIN, WE_FIT_COVER, WE_FIT_NONE, WE_FIT_SCALE_DOWN };
typedef struct {
    char name[WE_GRID_NAME_MAX];
    uint8_t row, col, rows, cols;
} we_grid_area_t;
#define WE_FLOATS_MAX 16
#define WE_ORDER_MAX 8
#define WE_SPACING_MAX 64
/* Lot 63: break-spaces preserves spaces and wraps them like letters. */
enum { WE_WS_NORMAL = 0, WE_WS_PRE = 1, WE_WS_PRE_WRAP = 2, WE_WS_PRE_LINE = 3, WE_WS_BREAK_SPACES = 4 };
/* Lot 63: a soft hyphen (&shy;, &#173;) is kept in the text pool as this
 * control byte; hyphens: manual (default; auto reads as manual) or none. */
#define WE_SHY '\x1f'
enum { WE_HYPHENS_MANUAL = 0, WE_HYPHENS_NONE = 1 };
/* Lot 64: one background-image layer after the first (see we_node_t). */
#define WE_BG_LAYERS 4
#define WE_COLUMNS_MAX 8    /* lot 64: multi-column count cap */
typedef struct {
    uint16_t off, len;
    uint8_t repeat, size_kind, pos_pct, space;
    int16_t pos[2], size[2];
} we_bg_layer_t;
enum { WE_BGR_PLAIN = 0, WE_BGR_SPACE = 1, WE_BGR_ROUND = 2 };
enum { WE_WM_HORIZONTAL = 0, WE_WM_VERTICAL_RL = 1, WE_WM_VERTICAL_LR = 2 };
enum { WE_BGS_AUTO = 0, WE_BGS_CONTAIN = 1, WE_BGS_COVER = 2, WE_BGS_EXPLICIT = 3 };
enum { WE_INSET_LEFT = 1, WE_INSET_TOP = 2, WE_INSET_RIGHT = 4, WE_INSET_BOTTOM = 8 };
enum { WE_AUTO_LEFT = 1, WE_AUTO_RIGHT = 2, WE_AUTO_TOP = 4, WE_AUTO_BOTTOM = 8 };
enum { WE_CLEAR_NONE = 0, WE_CLEAR_LEFT = 1, WE_CLEAR_RIGHT = 2, WE_CLEAR_BOTH = 3 };
enum { WE_VALIGN_TOP = 0, WE_VALIGN_MIDDLE = 1, WE_VALIGN_BOTTOM = 2, WE_VALIGN_BASELINE = 3 };
#define WE_Z_MAX 8
/* Lot 61 border styles; 0 = unset, painted and ranked as solid. */
#define WE_BS_NONE 1
#define WE_BS_HIDDEN 2
#define WE_BS_SOLID 3
#define WE_BS_WAVY 11
enum { WE_DECO_UNDER = 1, WE_DECO_OVER = 2, WE_DECO_THROUGH = 4 };
/* Lot 116: a line height in px is kept up to WE_LINE_H_MAX px (Lot 56:
 * 10..40), a unitless number up to WE_LH_NUMBER_MAX; the used line height
 * is at least 1 px and at most WE_LINE_H_MAX px */
#define WE_LINE_H_MAX 400
#define WE_LH_NUMBER_MAX 40
#define WE_INDENT_MAX 400
#define WE_LAYOUT_MAX 16000
/* One shared, non-reentrant image workspace in webeng.c. No heap.
 * Source and decoder scratch each occupy 64 KiB. Decoded dimensions and
 * output dimensions must fit 64x64. Pixel rectangles share the existing
 * 96-item display list; an image that cannot fit is refused atomically. */
#define WE_IMAGE_SOURCE_MAX 65536
#define WE_IMAGE_SCRATCH_MAX 65536
#define WE_IMAGE_MAX_W 64
#define WE_IMAGE_MAX_H 64
#define WE_IMAGE_WORKSPACE_MAX (WE_IMAGE_SOURCE_MAX + WE_IMAGE_SCRATCH_MAX + 8192 + 512 + WE_MAX_NODES)   /* Lot 72: + PNG tRNS table in imgdec_t, + atlas slot per node */

enum { WE_FLOAT_NONE, WE_FLOAT_LEFT, WE_FLOAT_RIGHT };
enum { WE_LIST_NONE, WE_LIST_DISC, WE_LIST_DECIMAL, WE_LIST_SQUARE,
       /* lot 62 */
       WE_LIST_CIRCLE, WE_LIST_LOWER_ALPHA, WE_LIST_UPPER_ALPHA, WE_LIST_LOWER_ROMAN, WE_LIST_UPPER_ROMAN,
       WE_LIST_LEADING_ZERO };

enum { WE_DISP_NONE = 0, WE_DISP_BLOCK = 1, WE_DISP_INLINE = 2, WE_DISP_FLEX = 3, WE_DISP_GRID = 4, WE_DISP_TABLE = 5, WE_DISP_ROW = 6, WE_DISP_CELL = 7, WE_DISP_INLINE_BLOCK = 8 };
enum { WE_ALIGN_LEFT = 0, WE_ALIGN_CENTER = 1, WE_ALIGN_RIGHT = 2, WE_ALIGN_JUSTIFY = 3 };
enum { WE_PACK_UNSET, WE_PACK_START, WE_PACK_END, WE_PACK_CENTER,
       WE_PACK_STRETCH, WE_PACK_BETWEEN, WE_PACK_AROUND, WE_PACK_EVENLY, WE_PACK_BASELINE,
       WE_PACK_LAST_BASELINE,
       /* Lot 125: flex-start / flex-end follow the flex axes; start / end
        * (WE_PACK_START / WE_PACK_END) follow the writing mode */
       WE_PACK_FLEX_START, WE_PACK_FLEX_END,
       /* Lot 127: self-start / self-end follow the item's direction; left /
        * right are physical (justify-* only), start off the inline axis */
       WE_PACK_SELF_START, WE_PACK_SELF_END, WE_PACK_LEFT, WE_PACK_RIGHT };
/* Lot 126: overflow position of an alignment property (CSS Box Alignment
 * 4.4), two bits per property in we_node_t.align_overflow, at the shift
 * 2 * WE_OVF_<property> */
enum { WE_OVF_NONE, WE_OVF_SAFE, WE_OVF_UNSAFE };
enum { WE_OVF_JC, WE_OVF_AC, WE_OVF_AI, WE_OVF_AS, WE_OVF_JI, WE_OVF_JS };
enum { WE_SIZE_AUTO, WE_SIZE_MIN_CONTENT, WE_SIZE_MAX_CONTENT, WE_SIZE_FIT_CONTENT, WE_SIZE_FIT_LIMIT };
enum { WE_WRAP_NORMAL, WE_WRAP_BREAK_WORD, WE_WRAP_ANYWHERE };

/* Lot 116: 32 nodes, 8 functions deep and 8 arguments a function (Lot
 * 82: 24, 4 and 4); a node packs its operator and dimension in one byte,
 * so we_length_t keeps its size (194 bytes) */
#define WE_MATH_NODES_MAX 32
#define WE_MATH_DEPTH_MAX 8
#define WE_MATH_ARGS_MAX 8
#define WE_MATH_LITERAL_MAX 2000
#define WE_MATH_VALUE_MAX 1000000
#define WE_TRACK_POOL_MAX 64
#define WE_SPACING_MATH (-30000)
#define WE_TRACK_POOLED (-32768)
#define WE_DOCUMENT_MAX (1024 * 1024)
enum { WE_LEN_WIDTH, WE_LEN_HEIGHT, WE_LEN_MIN_W, WE_LEN_MAX_W, WE_LEN_MIN_H, WE_LEN_MAX_H,
       WE_LEN_BASIS, WE_LEN_LEFT, WE_LEN_TOP, WE_LEN_RIGHT, WE_LEN_BOTTOM, WE_LEN_ROW_GAP, WE_LEN_COL_GAP,
       WE_LENGTH_PROPS };
typedef struct {
    int16_t value;
    uint8_t op : 7, dimension : 1;
    uint8_t a, b, c;
} we_math_node_t;
typedef struct {
    we_math_node_t node[WE_MATH_NODES_MAX];
    uint8_t count, percent;
} we_length_t;

/* Lot 62: paint-time transform functions. translate keeps px or percent
 * of the border box (pct bit 0 x, bit 1 y), scale keeps 1/1000 factors in
 * -8..8. Lot 63: rotate keeps whole degrees 0..359 in x, skew keeps the x
 * and y angles in -80..80 degrees; matrix() takes three slots (a b, then
 * c d as WE_TF_DATA in 1/1000, then e f px as WE_TF_DATA). */
#define WE_TF_MAX 4
enum { WE_TF_TRANSLATE = 1, WE_TF_SCALE, WE_TF_ROTATE, WE_TF_SKEW, WE_TF_MATRIX, WE_TF_DATA };
typedef struct { uint8_t kind, pct; int16_t x, y; } we_transform_t;

/* Lot 62: linear gradients, axis-aligned, up to 4 stops, at most
 * WE_GRAD_BANDS solid bands per box. Lot 94: a linear gradient at any
 * whole-degree angle or towards a corner (WE_GRAD_ANGLE) and a conic
 * gradient (WE_GRAD_CONIC) paint at most WE_GRAD_CELLS solid cells.
 * Lot 96: angles in 1/100 degree; repeating-* gradients (grad_repeat)
 * are all painted in cells. */
enum { WE_BOX_BORDER = 0, WE_BOX_PADDING = 1, WE_BOX_CONTENT = 2 };
enum { WE_TT_NONE = 0, WE_TT_UPPER = 1, WE_TT_LOWER = 2, WE_TT_CAPITALIZE = 3 };
#define WE_GRAD_STOPS 4
#define WE_GRAD_BANDS 8
#define WE_GRAD_CELLS 32
/* Lot 96: a repeating radial gradient is painted when both radii are at
 * most WE_GRAD_RADIUS_MAX px and every doubled cell offset from the
 * centre at most WE_GRAD_OFFSET_MAX ("repeating gradient too large"
 * otherwise; 64-bit bounds) */
#define WE_GRAD_RADIUS_MAX 8191
#define WE_GRAD_OFFSET_MAX 32767
enum { WE_GRAD_BOTTOM = 1, WE_GRAD_RIGHT = 2, WE_GRAD_TOP = 3, WE_GRAD_LEFT = 4, WE_GRAD_RADIAL = 5,
       WE_GRAD_ANGLE = 6, WE_GRAD_CONIC = 7 };
/* lot 62 round 2: radial ending shape, bit 0 circle, bits 1..2 extent */
enum { WE_EXT_FARTHEST_CORNER = 0, WE_EXT_CLOSEST_SIDE = 1, WE_EXT_FARTHEST_SIDE = 2, WE_EXT_CLOSEST_CORNER = 3 };

/* Lot 62: box-shadow entries (offsets and spread in px, blur 0..32). */
#define WE_SHADOWS_MAX 2
typedef struct { int8_t x, y, spread; uint8_t blur, inset, has_color; uint32_t color; } we_shadow_t;

typedef struct {
    uint8_t is_text, attr_flags, has_text;
    uint8_t glyph_page;         /* Lot 72: page of a text node's bytes 0x80..0xFF */
    we_length_t length[WE_LENGTH_PROPS];
    int16_t aspect_num, aspect_den;
    uint8_t lead_space, trail_space, html_space, pending_html_space;
    char tag[12];
    char id[16];
    char cls[32];
    int16_t parent, first, last, next;
    uint16_t text_off, text_len;   /* text node content in pool */
    uint16_t style_off, style_len; /* inline style attribute in pool */
    uint16_t alt_off, alt_len;     /* img alt */
    uint16_t title_off, title_len; /* Lot 76: title= (attr(title), abbr) */
    uint16_t href_off, href_len;   /* a href (UX4: desktop browser links) */
    uint16_t src_off, src_len;
    uint8_t span_refused, colspan;
    /* computed style */
    uint8_t display, bold, align, has_bg;
    uint8_t masonry_next;      /* lot 83: masonry-auto-flow next (0 pack) */
    uint8_t masonry_definite;  /* lot 84: masonry-auto-flow definite-first (two passes) */
    uint8_t height_intrinsic;  /* lot 84: height min-content (1) or max-content (2) */
    uint8_t inline_outer;      /* lot 81: inline-flex / inline-grid (display keeps FLEX/GRID) */
    uint8_t masonry;           /* lot 81: grid-template-rows: masonry */
    uint8_t flex_dir;          /* 0 row, 1 column (display:flex) */
    uint8_t grid_cols;         /* 1..8 when display:grid, else 0 */
    uint8_t flex_wrap, float_side, grid_rows, relative;
    uint8_t list_style;
    uint8_t list_inside;        /* lot 73: list-style-position inside (inherited) */
    uint16_t lsi_off, lsi_len;
    uint8_t own_edges;          /* lot 64: per-side borders painted on a box outside a collapsed table */
    /* Lot 64: multi-column layout: column-count (0 auto), column-width (-1
     * auto), column-fill auto (1) or balance, column-rule width (0: none),
     * style (WE_BS_*) and colour (set: 1; else currentColor). The gap is
     * col_gap (normal: 8 px, one glyph). */
    uint8_t col_count, col_fill_auto, rule_w, rule_style, rule_color_set;
    int16_t col_width;
    uint32_t rule_color;
    /* Lot 64: column-span all (1) on a block child of a multi-column box,
     * and the forced column breaks: bit 0 break-before, bit 1 break-after. */
    uint8_t col_span_all, col_break;
    /* Lot 73: break-inside avoid / avoid-column (1) keeps a block whole in
     * the columns; orphans and widows (inherited, 2) are the fewest lines
     * of a fragmented block at the bottom / top of a column. */
    uint8_t col_avoid_inside, orphans, widows;
    uint8_t justify_content, align_items, align_self, align_content;
    uint8_t justify_items, justify_self;
    uint16_t align_overflow;    /* lot 126: safe / unsafe per alignment property (WE_OVF_*) */
    uint8_t width_kind, basis_content, border_box;
    uint8_t min_width_kind, max_width_kind, basis_kind, break_all;
    uint8_t nowrap, break_word, visibility, overflow_hidden;
    uint8_t overflow_axes;     /* lot 63: bit 0 x, bit 1 y clip */
    uint8_t overflow_scroll;    /* lot 74: bit 0 x, bit 1 y: auto/scroll (scrollbar) */
    uint8_t grid_col_start, grid_row_start, grid_col_span, grid_row_span;
    we_grid_names_t line_names[2];
    /* Lot 61: one repeat(auto-fill|auto-fit, track) per axis. The template
     * keeps one repetition; layout expands it to 1..8 tracks in place. */
    uint8_t auto_mode[2], auto_at[2], auto_count[2], tpl_count[2];
    int16_t tpl_size[2][WE_TRACKS_MAX], tpl_floor[2][WE_TRACKS_MAX], tpl_cap[2][WE_TRACKS_MAX];
    /* Lot 61: grid-template-*: subgrid per axis. Layout copies the parent
     * tracks, gap (sub_gap - 1, 0 when none) and line names in place. */
    uint8_t subgrid[2];
    int16_t sub_gap[2];
    char sub_names[2][40];     /* lot 81: subgrid [a] [b] ... local line names, raw groups */
    int16_t track_base[2];     /* lot 80: px base for % tracks, -1 indefinite */
    int16_t track_calc[WE_TRACK_CALC_MAX][2]; /* lot 81: calc() tracks: px, pct * 100 */
    uint16_t gap_pct[2];       /* lot 80: 0x8000 | pct for column [0] / row [1] gap */
    uint8_t gap_set;           /* lot 61: bit 0 column, bit 1 row gap declared */
    we_grid_request_t grid_request[2];
    int16_t col_size[WE_TRACKS_MAX];
    int16_t col_floor[WE_TRACKS_MAX], col_cap[WE_TRACKS_MAX];
    int16_t row_floor[WE_TRACKS_MAX], row_cap[WE_TRACKS_MAX];
    int16_t auto_col, auto_row, auto_col_floor, auto_col_cap, auto_row_floor, auto_row_cap;
    uint8_t grid_dense, grid_column_flow, area_count, area_rows, area_cols;
    we_grid_area_t areas[WE_GRID_AREAS_MAX];
    char grid_area[WE_GRID_NAME_MAX];
    uint8_t object_fit, object_fit_set;
    int16_t object_x, object_y;
    int16_t object_dx, object_dy; /* lot 81: px offsets added to the percentage position */
    uint8_t aspect_auto;       /* lot 81: aspect-ratio auto && <ratio> (images keep natural ratio) */
    int16_t row_gap, col_gap;
    int16_t height_pct, min_height_pct, max_height_pct;
    uint8_t height_percent, min_height_percent, max_height_percent;
    int16_t min_content, max_content;
    int16_t flex_basis, basis_pct, flex_shrink;
    uint8_t basis_set;
    int16_t flex_grow;         /* -1: legacy equal flex slots, 0..1000 explicit */
    uint8_t grow_frac, shrink_frac; /* Lot 128: hundredths of flex-grow / flex-shrink (0.5 is 0 and 50) */
    int16_t row_size[WE_TRACKS_MAX]; /* -1: 1fr, otherwise pixels */
    int16_t min_width, max_width;   /* -1: unset, content-box px */
    int16_t min_height, max_height; /* -1: unset; percent values use flags */
    int16_t min_pct, max_pct;
    int16_t offset_x, offset_y;
    int16_t offset_r, offset_b; /* right / bottom, valid when inset_flags says so */
    int8_t item_order;         /* -8..8, source order when equal */
    uint8_t flex_reverse, absolute, rowspan, ws_mode, inset_flags, margin_auto, border_collapse;
    /* Lot 63: inherited tab-size in px (0..255, default 8 spaces). */
    uint8_t tab_px;
    uint8_t hyphens;           /* lot 63: WE_HYPHENS_*, inherited */
    /* Lot 64: inherited writing-mode (WE_WM_*), direction (1 rtl) and
     * text-orientation (1 upright; mixed paints upright too). */
    uint8_t wmode, dir_rtl, upright;
    uint8_t deco_clone;        /* lot 73: box-decoration-break: clone */
    /* lot 73: form controls (webeng_forms.inc): WE_FORM_* type, WE_FF_*
     * flags, size / rows / cols attributes, value and placeholder in the
     * pool, progress / meter value, min, max, low, high in hundredths */
    /* Lot 73: custom properties: names and values in pool */
    /* Lot 73: presentational hints (attribute kind, value in pool) */
    uint8_t nhints, hint_kind[WE_HINTS_MAX], hint_len[WE_HINTS_MAX];
    uint8_t caption_bottom;   /* lot 73: caption-side bottom (inherited) */
    int8_t vshift, vshift_own; /* lot 73: baseline shift down in px: total, own */
    uint16_t hint_off[WE_HINTS_MAX];
    uint8_t nvars, var_name_len[WE_VARS_MAX];
    uint16_t var_name_off[WE_VARS_MAX], var_off[WE_VARS_MAX], var_len[WE_VARS_MAX];
    uint8_t form_type, form_flags, form_size, form_rows, form_cols, meter_set;
    uint16_t fval_off, fval_len, fph_off, fph_len;
    int32_t meter[5];
    /* Lot 74: interactive forms (webeng_finput.inc): name in the pool,
     * control ordinal + 1 in we_forms_t (0: none), maxlength (0: none),
     * WE_FF2_* flags */
    uint16_t fname_off, fname_len;
    uint8_t form_ord, form_maxlen;
    uint32_t form_flags2;   /* lot 74: widened for LIST and more */
    uint8_t form_minlen;      /* lot 74: minlength (0: none) */
    int8_t tabindex;          /* lot 74: with WE_FF2_TABINDEX, -1..127 */
    /* fpat_*: see below with sticky */
    /* Lot 64: text-align / text-align-last given as start or end (bits 0-1
     * and 2-3: 1 start, 2 end), resolved against direction after the cascade. */
    uint8_t align_logical;
    int16_t border_spacing;    /* horizontal; separate borders; collapse forces 0 */
    int16_t border_spacing_y;  /* vertical; one value sets both */
    int16_t line_height;       /* 0 uses WE_LINE_H; glyphs stay at the top */
    /* Lot 69: computed font size in CSS px (16 = normal, 0 = unset) and the
     * parent size em and % resolve against; lh_unitless keeps a unitless
     * line-height relative to the font. Lot 116: line_height is whole px
     * and lh_frac its hundredths (0..99) when lh_unitless is 0; a unitless
     * number in hundredths when lh_unitless is 1 (used: number x font_px,
     * CSS Inline 3 4.2; it inherits as the number); lh_unitless 2 is an em
     * or percentage line height in hundredths of em until the element's
     * cascade ends (then px of its own font, which children inherit). */
    uint8_t font_px, font_parent_px, lh_unitless;
    uint8_t lh_frac;
    /* Lot 117: the font size in hundredths of a px (font_px is it rounded;
     * em, number line heights and the font-relative units use it), 0 on a
     * node never styled (font_px x 100 then) */
    uint16_t font100;
    int16_t text_indent;       /* first line only, after float shortening */
    int8_t z_index;            /* absolute paint order, -8..8 */
    uint8_t z_set, clear_side, valign;
    uint8_t fixed;             /* lot 61: position:fixed (absolute + viewport) */
    uint8_t sticky;            /* lot 74: position:sticky (relative + the scroll shift) */
    int16_t sticky_dy;         /* lot 74: the current shift of a sticky box */
    uint8_t table_fixed;       /* lot 74: table-layout:fixed */
    uint8_t accent_set, appearance; /* lot 74: accent-color, appearance:none */
    uint32_t accent;
    uint16_t fpat_off, fpat_len; /* lot 74: pattern= in the pool */
    uint16_t flist_off, flist_len; /* lot 74: list= datalist id */
    uint16_t fform_off, fform_len; /* lot 75: form= id association */
    uint16_t fac_off, fac_len;     /* Lot 76: autocomplete= token */
    uint16_t ftarget_off, ftarget_len; /* Lot 76: formtarget= */
    uint16_t faccept_off, faccept_len; /* Lot 77: accept= on type=file */
    int16_t box_scroll_y;      /* lot 74: overflow box scroll offset */
    int16_t box_scroll_x;      /* Lot 108: the same along x (overflow-x auto or scroll) */
    int16_t box_cw;            /* Lot 108: its content width (scroll_apply, before the display list is clipped) */
    /* Lot 75: caret-color, user-select, pointer-events, scroll-margin/padding */
    uint8_t caret_set, user_select, pointer_events, scroll_m_set, scroll_p_set;
    uint32_t caret;
    int16_t scroll_m[4], scroll_p[4];
    uint8_t collapse_w;        /* lot 61: shared cell border width, layout time */
    /* Lot 61 border edges, top right bottom left. edge_w -1 and style 0
     * mean "use border / border_style". Only collapsed tables read them. */
    int8_t edge_w[4];
    /* Lot 84: percentage or pooled math border widths, one bit per side.
     * border_spec is percent tenths, or WE_SPACING_MATH minus a pool index.
     * Resolved in spacing_node against the containing block width, then
     * clamped to the existing 0..8 paint cap. */
    uint8_t border_pct;
    int16_t border_spec[4];
    uint8_t edge_style[4], border_style, edge_color_set, collapse_cell;
    uint8_t transparency;       /* lot 61: 100 - opacity%, non-zero forms a stacking context */
    uint8_t cin[4];             /* lot 61: collapsed cell content insets, layout time */
    /* Lot 62: transform list and transform-origin (px, or percent when the
     * tf_origin_pct bit of the axis is set; default 50% 50%). */
    we_transform_t tf[WE_TF_MAX];
    uint8_t tf_count, tf_origin_pct;
    int16_t tf_origin[2];
    /* Lot 62: outline (style 0 none, width 0..64, offset -32..32, colour
     * currentColor unless set) and up to WE_SHADOWS_MAX box shadows. */
    uint8_t outline_style, outline_w, outline_color_set;
    int8_t outline_offset;
    uint32_t outline_color;
    we_shadow_t shadow[WE_SHADOWS_MAX];
    uint8_t shadow_count;
    /* Lot 62: text-decoration lines (WE_DECO_*), style (border style code,
     * 11 wavy), thickness 1..4 and colour (currentColor unless set). */
    uint8_t deco_line, deco_style, deco_thick, deco_color_set;
    uint32_t deco_color;
    /* Lot 62: percentage margins (mask bits 0..3) and paddings (bits 4..7),
     * top right bottom left, in percent of the containing block width.
     * margin[] / padding[] hold the value resolved at layout time; they read
     * 0 before resolution, which is what intrinsic sizes count. */
    uint8_t spacing_pct;
    int16_t spacing_value[8];
    /* Lot 62: linear-gradient background image, painted as bands over the
     * border box. grad_dir 0 none, else WE_GRAD_*; stop positions in
     * 1/10000 of the gradient line. */
    uint8_t grad_dir, grad_count, grad_shape;
    /* Lot 94: WE_GRAD_ANGLE: grad_angle in degrees 0..359, or grad_corner
     * 1..4 for "to" a corner (bit 0 of corner - 1: left, bit 1: bottom);
     * WE_GRAD_CONIC: grad_angle is the "from" angle, the centre is
     * grad_at (as radial) and stop positions are 1/10000 of a turn. */
    int16_t grad_angle;
    uint8_t grad_corner;
    /* Lot 96: the hundredths of grad_angle (the angle is grad_angle +
     * grad_frac / 100 degrees, 0..359.99), and 1 for a repeating-*
     * gradient (its first to last stop repeat; painted in cells). */
    uint8_t grad_frac, grad_repeat;
    /* Lot 63: radial centre (bit 0/1: x/y in percent) and explicit size
     * (-1: the extent keyword; bit 2/3 of grad_at_pct: rx/ry in percent). */
    int16_t grad_at[2], grad_size[2];
    uint8_t grad_at_pct;
    /* Lot 62: background-clip and the gradient's background-origin
     * (WE_BOX_BORDER / PADDING / CONTENT; origin defaults to padding). */
    uint8_t bg_clip, bg_origin;
    /* Lot 63: background-image url() of an image the initrd reader serves
     * (bgi_off/bgi_len: the url in the pool, 0 length: none), bit 0/1 of
     * bgi_repeat: tiles repeat along x/y, background-position (bit 0/1 of
     * bgi_pos_pct: percent) and background-size (WE_BGS_*; explicit sizes
     * -1 for auto, bit 2/3 of bgi_pos_pct: percent). */
    uint16_t bgi_off, bgi_len;
    uint8_t bgi_repeat, bgi_size_kind, bgi_pos_pct;
    int16_t bgi_pos[2], bgi_size[2];
    /* Lot 64: repeat style per axis (bits 0-1 x, 2-3 y: WE_BGR_*), and the
     * layers listed after the first one (painted under it, the last one
     * lowest): bgi_layers of them in bgi_more, same fields. */
    uint8_t bgi_space, bgi_layers;
    we_bg_layer_t bgi_more[WE_BG_LAYERS - 1];
    /* Lot 62: inherited text-transform (WE_TT_*) and text shadows. */
    uint8_t text_transform, tshadow_count;
    uint8_t small_caps;         /* lot 73: font-variant small-caps, painted uppercase (inherited) */
    int8_t underline_off;       /* lot 73: text-underline-offset px, 0 auto (inherited) */
    uint8_t text_overflow;      /* lot 62: 1 ellipsis (with overflow hidden) */
    uint8_t line_clamp;         /* lot 73: -webkit-line-clamp / line-clamp lines (0 none) */
    int8_t letter_spacing, word_spacing; /* lot 62: px added per glyph / per space, inherited */
    uint8_t align_last, justify_none;    /* lot 62: text-align-last (0 auto, else 1 + WE_ALIGN_*), text-justify none */
    /* Lot 63: generated content. pseudo_kind marks a ::before/::after box
     * (WE_PSEUDO_BEFORE/AFTER); the content, counter and quotes values
     * keep their source span in the pool, validated when declared. */
    uint8_t pseudo_kind, content_kind, quotes_kind;
    uint16_t content_off, content_len, quotes_off, quotes_len;
    uint16_t counter_off[3], counter_len[3];  /* counter-reset, -increment, -set */
    /* Lot 62: ol start / li value (list_value_set), ol reversed, ol type. */
    int16_t list_value;
    uint8_t list_value_set, list_reversed, list_type_attr;
    uint8_t dir_attr;               /* lot 64: dir= hint, 0 none, 1 ltr, 2 rtl */
    uint8_t contents;               /* Lot 131: display: contents (display is WE_DISP_NONE: no box; the children are the parent's) */
    /* Lot 62: border radii, corners top-left, top-right, bottom-right,
     * bottom-left; horizontal then vertical, px or percent of the border
     * box width / height (rad_pct bit c for x, bit 4 + c for y). */
    uint8_t rad_x[4], rad_y[4], rad_pct;
    we_shadow_t tshadow[WE_SHADOWS_MAX];
    uint16_t grad_pos[WE_GRAD_STOPS];
    uint32_t grad_color[WE_GRAD_STOPS];
    uint32_t edge_color[4];
    int16_t gap;               /* px between flex/grid items */
    uint32_t color, bg, border_color;
    int16_t margin[4], padding[4]; /* top right bottom left */
    int16_t border;
    int16_t width, height;         /* -1 auto */
    int16_t width_pct;             /* >0: percent of the containing block */
    /* layout box (border box, page pixels) */
    int16_t x, y, w, h;
    /* Lot 119: container queries (webeng_cq.inc). cq_type is the
     * container-type (WE_CQ_*), cq_name_off/len its container-name list in
     * the pool; cq_w/cq_h the content box of the last layout, cq_known
     * once a layout gave it (kept across we_style). */
    uint8_t cq_type, cq_name_len, cq_known;
    uint16_t cq_name_off;
    int16_t cq_w, cq_h;
} we_node_t;

#define WE_SELECTOR_PARTS_MAX 4
#define WE_SELECTOR_CLASSES_MAX 3
#define WE_SELECTOR_ATTRS_MAX 2
#define WE_SELECTOR_WORK_MAX 4096
enum { WE_SEL_DESC, WE_SEL_CHILD, WE_SEL_ADJACENT, WE_SEL_SIBLING };
enum { WE_PSEUDO_FIRST = 1, WE_PSEUDO_LAST, WE_PSEUDO_ONLY, WE_PSEUDO_EMPTY,
       WE_PSEUDO_ROOT, WE_PSEUDO_NTH, WE_PSEUDO_NTH_LAST, WE_PSEUDO_TYPE, WE_PSEUDO_TYPE_LAST,
       WE_PSEUDO_ONLY_TYPE };
/* Lot 73: :not/:is/:where arguments and state pseudo-classes */
enum { WE_LOGIC_NOT = 1, WE_LOGIC_IS, WE_LOGIC_WHERE, WE_LOGIC_HAS };
#define WE_STATE_LINK 1
#define WE_STATE_NEVER 2
#define WE_STATE_CHECKED 4
#define WE_STATE_DISABLED 8
#define WE_STATE_ENABLED 16
#define WE_STATE_PLACEHOLDER 32
#define WE_STATE_INDETERMINATE 64
#define WE_STATE_OPEN 128
/* Lot 74: live form state (we_forms_t) */
#define WE_STATE_FOCUS 256
#define WE_STATE_FOCUS_WITHIN 512
#define WE_STATE_REQUIRED 1024
#define WE_STATE_OPTIONAL 2048
#define WE_STATE_READ_ONLY 4096
#define WE_STATE_READ_WRITE 8192
#define WE_STATE_INVALID 16384
#define WE_STATE_VALID 32768
/* lot 74: the fragment of the page URL (we_set_target) */
#define WE_STATE_TARGET 65536
#define WE_STATE_TARGET_WITHIN 131072
/* Lot 63: generated content */
enum { WE_PSEUDO_BEFORE = 1, WE_PSEUDO_AFTER = 2 };
enum { WE_CONTENT_NONE, WE_CONTENT_LIST, WE_CONTENT_UA_OPEN, WE_CONTENT_UA_CLOSE };
enum { WE_QUOTES_AUTO, WE_QUOTES_NONE, WE_QUOTES_LIST };
#define WE_COUNTERS_MAX 16
#define WE_CONTENT_TEXT_MAX 96
enum { WE_ATTR_PRESENT, WE_ATTR_EQUAL, WE_ATTR_TOKEN, WE_ATTR_PREFIX, WE_ATTR_SUFFIX, WE_ATTR_CONTAINS };
typedef struct {
    char name[8], value[32];
    uint8_t op, insensitive;
} we_selector_attr_t;
typedef struct {
    char tag[32], id[32], cls[WE_SELECTOR_CLASSES_MAX][32];
    we_selector_attr_t attr[WE_SELECTOR_ATTRS_MAX];
    uint8_t classes, attrs, pseudo, combinator;
    int16_t nth_a, nth_b;
    uint32_t state;                     /* lot 73, lot 74: WE_STATE_* */
    uint8_t logic_kind[2];              /* lot 73 */
    uint16_t logic_off[2], logic_len[2]; /* lot 73: arguments in css[] */
} we_selector_part_t;
typedef struct {
    we_selector_part_t part[WE_SELECTOR_PARTS_MAX];
    uint8_t ncomp;
    uint16_t spec;
    uint16_t order;
    uint16_t decl_off, decl_len;
    uint8_t pseudo_el;  /* lot 63: 0 element, else WE_PSEUDO_BEFORE/AFTER */
    uint8_t layer;      /* lot 74: 0 unlayered, else cascade layer index + 1 */
    uint8_t cq;         /* Lot 119: 0, else the @container condition index + 1 */
} we_rule_t;

/* Lot 118: a registered custom property (@property): its name, its
 * syntax text (the components of webeng_prop.inc; syntax is
 * WE_PSYN_ANY for '*', else 0) and initial value in the pool, inherits */
#define WE_PROPS_MAX 16
typedef struct {
    uint16_t name_off, init_off, init_len, syn_off;
    uint8_t name_len, syntax, inherits, has_init, syn_len;
} we_prop_t;

/* Lot 119: an @container condition: the container name (none: 0) and
 * the condition text in css[], the axes its features need (WE_CQ_AXIS_*)
 * and the enclosing @container (-1: none) */
#define WE_CQ_MAX 16
#define WE_CQ_PASSES 3
enum { WE_CQ_NORMAL, WE_CQ_INLINE, WE_CQ_SIZE };
#define WE_CQ_AXIS_INLINE 1
#define WE_CQ_AXIS_BLOCK 2
typedef struct {
    uint16_t name_off, cond_off, cond_len;
    uint8_t name_len, axes;
    int8_t parent;
} we_cq_t;

typedef struct {
    uint32_t nodes, elements, text_nodes, scripts_skipped;
    uint32_t rules, decls_applied, unknown_props;
    uint32_t vars_used, media_skipped, table_captions;   /* lot 73 */
    uint32_t boxes, lines, items, items_dropped;
    uint32_t page_w, page_h;
    uint32_t flex_lines, grid_lines, floats, table_rows;
    uint32_t images, image_refused;
    uint32_t atlas_images;      /* Lot 72: fetched images painted as one atlas item */
} we_perf_t;

typedef struct {
    we_node_t nodes[WE_MAX_NODES];
    uint32_t nnodes;
    char pool[WE_POOL];
    uint32_t pool_used;
    char css[WE_CSS_MAX];
    uint32_t css_len;
    uint8_t css_parsed;
    we_rule_t rules[WE_MAX_RULES];
    uint32_t nrules;
    char layer_name[WE_LAYERS_MAX][WE_LAYER_NAME];   /* lot 74: "" = anonymous */
    int8_t layer_parent[WE_LAYERS_MAX];
    uint8_t layer_rank[WE_LAYERS_MAX], nlayers;
    os_fb_web_item_t items[WE_MAX_ITEMS];
    int16_t item_owner[WE_MAX_ITEMS];
    uint32_t nitems;
    char title[48];
    char diag[WE_MAX_DIAG][WE_DIAG_LEN];
    uint32_t ndiag, diag_dropped;
    we_perf_t perf;
    int16_t root;
    /* Lot 61: explicit viewport and the scroll offset fixed boxes follow. */
    int16_t viewport_w, viewport_h, scroll_y;
    /* Lot 73: the size @media queries see (0: the layout width, 640 x 480) */
    int16_t media_w, media_h;
    /* Lot 63: node and pool counts before generated content, so a second
     * we_style drops the generated boxes first. */
    uint16_t source_nodes, source_pool;
    /* Lot 74: live form state (0: the controls are painted static) and
     * the number of controls with an ordinal */
    we_forms_t *forms;
    uint16_t nform_ctl;
    /* Lot 82: non-linear min()/max()/clamp() track lengths with a
     * percentage, kept whole and evaluated against the track base. */
    we_length_t track_pool[WE_TRACK_POOL_MAX];
    uint8_t ntrack_pool;
    /* Lot 118: the viewport we_style resolved vw/vh/vi/vb/vmin/vmax
     * against, and whether a style used one (we_layout_viewport styles the
     * document again on another viewport) */
    int16_t style_vw, style_vh;
    uint8_t vp_used, vp_restyles;
    /* Lot 118: @property registrations (webeng_prop.inc) */
    we_prop_t props[WE_PROPS_MAX];
    uint8_t nprops;
    /* Lot 119: @container conditions; cq_used when a style evaluated one
     * or read a container unit (we_layout_viewport then styles and lays
     * the document out again while the container sizes change, at most
     * WE_CQ_PASSES times), cq_restyles counts those passes */
    we_cq_t cqs[WE_CQ_MAX];
    uint8_t ncq, cq_used, cq_restyles;
    uint32_t style_diag, style_dropped;   /* the diagnostics before the last we_style (its pass replaces them) */
    /* Lot 120: the root box and the initial containing block of the last
     * layout: root_html the html element (a child of the document; 0 when the
     * document has none: a fragment), canvas_from the element whose
     * background color paints the canvas (root, else its body; 0 none),
     * canvas_bg that color, painted by the first item */
    int16_t root_html, canvas_from;
    uint32_t canvas_bg;
    /* Lot 131: display: contents. After we_style the box tree has no
     * contents element in the way: its children hang from the nearest
     * ancestor with a box. dom_link keeps the DOM parent, first child and
     * next sibling of every node while spliced is 1; the next we_style
     * restores them first (the style pass reads the DOM: selectors,
     * inheritance). */
    int16_t dom_link[WE_MAX_NODES][3];
    uint8_t spliced;
} we_doc_t;
typedef char we_document_is_bounded[sizeof(we_doc_t) <= WE_DOCUMENT_MAX ? 1 : -1];

/* The reader returns the whole file size, or <0. Returning cap + 1
 * reports a larger/truncated file. Only absolute local paths are passed;
 * URLs and parent traversal are refused by the engine before the reader.
 * The callback and its context outlive a render. Passing 0 disables it.
 * Rendering is synchronous and non-reentrant, like the shared workspace. */
typedef int (*we_image_read_fn)(void *ctx, const char *path, unsigned char *dst, int cap);
void we_set_image_reader(we_image_read_fn read, void *ctx);

/* Lot 72: images fetched by the browser. An <img src="mohhdy-img:K">
 * names slot K of the web atlas (os_fb_webimg_t, decoded and scaled in
 * Ring 3 by wf_webimg); the engine asks its size and paints ONE display
 * item OS_FB_WEB_IMAGE (pad = K) that the compositor scales, instead of
 * runs of rectangles (local images stay as before). Returns 0 and the
 * slot size, or < 0 for an empty slot. Passing 0 disables it. */
#define WE_ATLAS_SCHEME "mohhdy-img:"
#define WE_ATLAS_MAX_W 1024
#define WE_ATLAS_MAX_H 1024
typedef int (*we_image_atlas_fn)(void *ctx, int slot, int *w, int *h);
void we_set_image_atlas(we_image_atlas_fn dims, void *ctx);

/* Each phase returns 0 or a negative error. we_render runs all three. */
int we_parse(we_doc_t* d, const char* html, int len);
int we_style(we_doc_t* d);
int we_layout(we_doc_t* d, int viewport_w);
/* Lot 61: layout against a viewport of viewport_w x viewport_h (fixed boxes,
 * scroll bound). we_layout uses WE_VIEWPORT_H_DEFAULT. */
#define WE_VIEWPORT_H_DEFAULT 480
int we_layout_viewport(we_doc_t* d, int viewport_w, int viewport_h);
/* Clamp y to [0, page_h - viewport_h], move fixed boxes, return the offset. */
int we_scroll(we_doc_t* d, int y);
int we_box_scroll_click(we_doc_t *d, int x, int y);
int we_render(we_doc_t* d, const char* html, int len, int viewport_w);
/* Lot 73: the media size of @media (call after we_parse, before we_style) */
void we_set_media(we_doc_t *d, int w, int h);
/* US-045 */
int we_find_id(const we_doc_t* d, const char* id);
/* Lot 104: the layout geometry of element node for the reader (wf_geom.h):
 * its border box along the block and inline axes of its nearest
 * scroller (the root element's writing mode for the root; vertical-rl
 * block offsets from the right edge) from that scroller's content start,
 * with its scrollport, scroll offset and range. 0 and g->ok 1, -1 (g->ok 0) for a text node, a node without
 * a box (display:none) or out of range. Read only. */
int we_geom(const we_doc_t *d, int node, wf_geom_box_t *g);
/* Lot 104: every element whose id is prefix followed by a reader index
 * (no leading zero, under WF_GEOM_MAX) into g->box[index] (the first one
 * wins), the root scrollport and range into g; g is cleared first.
 * Returns the boxes filled. */
int we_geom_feed(const we_doc_t *d, const char *prefix, wf_geom_t *g);
/* Lot 115: the padding box (border box without borders) of element node
 * for clientWidth / clientHeight; 0, or -1 for a text node. */
int we_client_box(const we_doc_t *d, int node, int *cw, int *ch);
typedef void (*we_out_fn)(void* ctx, const char* s);
void we_dump_dom(const we_doc_t* d, we_out_fn out, void* ctx);
void we_inspect(const we_doc_t* d, int node, we_out_fn out, void* ctx);
/* UX4: link under page point (x, y): copies the href of the nearest <a>
 * ancestor of the deepest laid-out node there; returns its length, 0 when
 * no link is there. */
int we_link_at(const we_doc_t* d, int x, int y, char* href, int max);
/* Lot 157: the nth link (0-based, in paint order) of the laid out page:
 * an <a href> with a painted text item that we_link_at finds again at
 * the returned point (x, y), so a click there follows it. href and the
 * item text (max and tmax bytes, NUL terminated). 1 found, 0 none. */
int we_link_nth(const we_doc_t* d, int nth, char* href, int max, int* x, int* y, char* text, int tmax);

/* Lot 74: interactive forms (webeng_finput.inc). we_set_forms keeps the
 * state pointer across we_parse; we_forms_init clears a state (new page).
 * After a WE_FACT_CHANGED result the caller renders the page again; after
 * WE_FACT_SUBMIT it calls we_form_request and fetches the answer.
 * we_form_at: control ordinal under page point (x, y), or -1. */
void we_forms_init(we_forms_t *f);
void we_set_forms(we_doc_t *d, we_forms_t *f);
int we_form_at(const we_doc_t *d, int x, int y);
int we_form_click(we_doc_t *d, int x, int y);
int we_form_key(we_doc_t *d, int key);
int we_form_set_text(we_doc_t *d, int ctl, const char *text);
/* Lot 75: bind a local VFS path to a type=file control (absolute path). */
int we_form_set_file(we_doc_t *d, int ctl, const char *path);
int we_form_clear_file(we_doc_t *d, int ctl);           /* Lot 77 */
int we_form_file_count(const we_doc_t *d, int ctl);     /* Lot 77 */
int we_form_file_at(const we_doc_t *d, int ctl, int i, char *out, int max); /* Lot 77 */
int we_form_request(const we_doc_t *d, we_form_req_t *req);
int we_form_value(const we_doc_t *d, int ctl, char *out, int max);
/* Lot 74: the fragment of the page URL ("#id" or "id", percent-decoded):
 * the element with that id matches :target after the next we_style.
 * 0 set, 1 cleared ("" or 0), -1 no forms state or too long. */
int we_set_target(we_doc_t *d, const char *frag);
/* the node of the current target, -1 none */
int we_target_node(const we_doc_t *d);
#endif
