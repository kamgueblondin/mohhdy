/* Lot 156: bc (see shell_bc.h). A number is a sign, SHBC_DIGITS decimal
 * digits (least significant first) and a scale: the count of digits
 * after the point. Results are truncated, never rounded, as in bc. */
#include "shell_bc.h"

typedef struct { int neg, scale, n; unsigned char d[SHBC_DIGITS]; } bcn_t;   /* n: used digits */

static const char *g_err;
static int g_scale;
static bcn_t g_var[26];
static int g_steps;
static int g_skip;       /* parsing a branch or a loop body that does not run */
static int g_jump;       /* 1 break, 2 continue, 3 return: the rest is skipped */
static bcn_t g_retval;
/* define f(params) { auto locals; ... return (e) }: one letter names, the
 * body is parsed again at each call; params and autos are saved and
 * restored around the call (bc's dynamic scoping) */
#define SHBC_FUNCS 26
#define SHBC_FN_PARAMS 6
#define SHBC_DEPTH 24
#define SHBC_ARGSTK (SHBC_FN_PARAMS * 3 * SHBC_DEPTH)
typedef struct { const char *body; int np, na; char p[SHBC_FN_PARAMS]; char a[SHBC_FN_PARAMS]; } bcfn_t;
static bcfn_t g_fn[SHBC_FUNCS];
static int g_depth;
/* arrays: one-letter names, elements kept in a shared pool */
#define SHBC_ELEMS 128
#define SHBC_INDEX_MAX 2047
typedef struct { char nm; int idx; bcn_t v; } bcel_t;
static bcel_t g_el[SHBC_ELEMS];
static int g_nel;
static int g_ibase = 10, g_obase = 10;
/* the args and saved values of calls in progress (static: the Ring 3
 * stack stays small however deep the calls go) */
static bcn_t g_argstk[SHBC_ARGSTK];
static int g_argtop;
static int statement(void);

static void bz(bcn_t *a) { int i; a->neg = 0; a->scale = 0; a->n = 0; for (i = 0; i < SHBC_DIGITS; i++) a->d[i] = 0; }
static void norm(bcn_t *a) {
    while (a->n > a->scale && a->n > 0 && a->d[a->n - 1] == 0) a->n--;
    if (a->n < a->scale) a->n = a->scale;
    {
        int i, z = 1;
        for (i = 0; i < a->n; i++) if (a->d[i]) { z = 0; break; }
        if (z) a->neg = 0;
    }
}
static int is_zero(const bcn_t *a) { int i; for (i = 0; i < a->n; i++) if (a->d[i]) return 0; return 1; }

/* a with its scale changed to s (truncating or adding zeros) */
static int rescale(bcn_t *a, int s) {
    int i, sh = s - a->scale;
    if (sh > 0) {
        if (a->n + sh > SHBC_DIGITS) { g_err = "nombre trop long (200 chiffres)"; return -1; }
        for (i = a->n - 1; i >= 0; i--) a->d[i + sh] = a->d[i];
        for (i = 0; i < sh; i++) a->d[i] = 0;
        a->n += sh;
    } else if (sh < 0) {
        sh = -sh;
        for (i = 0; i + sh < a->n; i++) a->d[i] = a->d[i + sh];
        for (; i < a->n; i++) a->d[i] = 0;
        a->n = a->n > sh ? a->n - sh : 0;
    }
    a->scale = s;
    norm(a);
    return 0;
}

/* |a| vs |b| at the same scale */
static int cmp_mag(const bcn_t *a, const bcn_t *b) {
    int i, n = a->n > b->n ? a->n : b->n;
    for (i = n - 1; i >= 0; i--) {
        int x = i < a->n ? a->d[i] : 0, y = i < b->n ? b->d[i] : 0;
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

static int add_mag(const bcn_t *a, const bcn_t *b, bcn_t *r) {
    int i, c = 0, n = a->n > b->n ? a->n : b->n;
    for (i = 0; i < n; i++) {
        int s = (i < a->n ? a->d[i] : 0) + (i < b->n ? b->d[i] : 0) + c;
        r->d[i] = (unsigned char)(s % 10);
        c = s / 10;
    }
    if (c) { if (n >= SHBC_DIGITS) { g_err = "nombre trop long (200 chiffres)"; return -1; } r->d[n++] = (unsigned char)c; }
    r->n = n;
    return 0;
}
static void sub_mag(const bcn_t *a, const bcn_t *b, bcn_t *r) {   /* |a| >= |b| */
    int i, br = 0;
    for (i = 0; i < a->n; i++) {
        int s = a->d[i] - (i < b->n ? b->d[i] : 0) - br;
        br = s < 0;
        r->d[i] = (unsigned char)(s + (br ? 10 : 0));
    }
    r->n = a->n;
}

static int add(const bcn_t *x, const bcn_t *y, bcn_t *r, int negate_y) {
    bcn_t a = *x, b = *y, t;
    int s = a.scale > b.scale ? a.scale : b.scale, yn = b.neg ^ negate_y;
    if (rescale(&a, s) < 0 || rescale(&b, s) < 0) return -1;
    bz(&t);
    t.scale = s;
    if (a.neg == yn) { if (add_mag(&a, &b, &t) < 0) return -1; t.neg = a.neg; }
    else if (cmp_mag(&a, &b) >= 0) { sub_mag(&a, &b, &t); t.neg = a.neg; }
    else { sub_mag(&b, &a, &t); t.neg = yn; }
    norm(&t);
    *r = t;
    return 0;
}

static int mul(const bcn_t *a, const bcn_t *b, bcn_t *r) {
    static unsigned int acc[2 * SHBC_DIGITS + 2];
    bcn_t t;
    int i, j, n = a->n + b->n, full = a->scale + b->scale, want;
    int mx = a->scale > b->scale ? a->scale : b->scale;
    if (mx < g_scale) mx = g_scale;
    want = full < mx ? full : mx;
    for (i = 0; i < n + 1; i++) acc[i] = 0;
    for (i = 0; i < a->n; i++) for (j = 0; j < b->n; j++) acc[i + j] += (unsigned int)a->d[i] * b->d[j];
    for (i = 0; i < n; i++) { acc[i + 1] += acc[i] / 10; acc[i] %= 10; }
    /* drop the fraction digits beyond want, then check the length */
    bz(&t);
    {
        int drop = full - want, k = 0;
        for (i = drop; i < n; i++) {
            if (k >= SHBC_DIGITS) { if (acc[i]) { g_err = "nombre trop long (200 chiffres)"; return -1; } continue; }
            t.d[k++] = (unsigned char)acc[i];
        }
        t.n = k;
    }
    t.scale = want;
    t.neg = a->neg ^ b->neg;
    norm(&t);
    *r = t;
    return 0;
}

/* a / b with the quotient at scale s, truncated (long division on the
 * integers a * 10^k and b) */
static int divs(const bcn_t *x, const bcn_t *y, bcn_t *r, int s) {
    bcn_t a = *x, b = *y, rem, q;
    int i, shift;
    if (is_zero(&b)) { g_err = "division par zero"; return -1; }
    /* make b an integer: shift both by b's scale; a then gets scale s */
    shift = b.scale;
    b.scale = 0;
    a.scale -= shift;                 /* same quotient */
    if (a.scale < 0) { int k = -a.scale; a.scale = 0; if (rescale(&a, 0) < 0) return -1; 
        if (a.n + k > SHBC_DIGITS) { g_err = "nombre trop long (200 chiffres)"; return -1; }
        for (i = a.n - 1; i >= 0; i--) a.d[i + k] = a.d[i];
        for (i = 0; i < k; i++) a.d[i] = 0;
        a.n += k; }
    if (rescale(&a, s) < 0) return -1;   /* a: integer digits with s fraction digits */
    bz(&q); bz(&rem);
    for (i = a.n - 1; i >= 0; i--) {
        int dgt = 0, k;
        /* rem = rem * 10 + a.d[i] */
        if (rem.n >= SHBC_DIGITS) { g_err = "nombre trop long (200 chiffres)"; return -1; }
        for (k = rem.n; k > 0; k--) rem.d[k] = rem.d[k - 1];
        rem.d[0] = a.d[i];
        rem.n++;
        while (rem.n > 0 && rem.d[rem.n - 1] == 0) rem.n--;
        while (cmp_mag(&rem, &b) >= 0) { bcn_t t2; bz(&t2); sub_mag(&rem, &b, &t2); rem = t2; while (rem.n > 0 && rem.d[rem.n - 1] == 0) rem.n--; dgt++; }
        q.d[i] = (unsigned char)dgt;
        if (++g_steps > SHBC_STEPS_MAX * 50) { g_err = "calcul trop long"; return -1; }
    }
    q.n = a.n;
    q.scale = s;
    q.neg = x->neg ^ y->neg;
    norm(&q);
    *r = q;
    return 0;
}

static int bc_div(const bcn_t *a, const bcn_t *b, bcn_t *r) { return divs(a, b, r, g_scale); }

/* a % b: a - (a / b) * b, the quotient at scale, the product at
 * max(scale + b.scale, a.scale) (bc) */
static int bc_mod(const bcn_t *a, const bcn_t *b, bcn_t *r) {
    bcn_t q, p;
    int sv = g_scale, s = g_scale + b->scale;
    if (a->scale > s) s = a->scale;
    if (divs(a, b, &q, g_scale) < 0) return -1;
    g_scale = s;
    if (mul(&q, b, &p) < 0) { g_scale = sv; return -1; }
    g_scale = sv;
    if (add(a, &p, r, 1) < 0) return -1;
    return rescale(r, s);
}

static int to_long(const bcn_t *a, long *v) {
    long x = 0;
    int i;
    for (i = a->n - 1; i >= a->scale; i--) { x = x * 10 + a->d[i]; if (x > 100000000L) { g_err = "exposant trop grand"; return -1; } }
    *v = a->neg ? -x : x;
    return 0;
}

static void from_long(long v, bcn_t *a) {
    int neg = v < 0;
    bz(a);
    if (neg) v = -v;
    while (v) { a->d[a->n++] = (unsigned char)(v % 10); v /= 10; }
    a->neg = neg;
}

static bcel_t *elem(char nm, int idx, int make) {
    int i;
    for (i = 0; i < g_nel; i++) if (g_el[i].nm == nm && g_el[i].idx == idx) return &g_el[i];
    if (!make) return 0;
    if (g_nel >= SHBC_ELEMS) { g_err = "trop d'elements de tableau (128)"; return 0; }
    g_el[g_nel].nm = nm;
    g_el[g_nel].idx = idx;
    bz(&g_el[g_nel].v);
    return &g_el[g_nel++];
}

static int index_of(const bcn_t *v, int *idx) {
    long k;
    if (to_long(v, &k) < 0) return -1;
    if (k < 0 || k > SHBC_INDEX_MAX) { g_err = "indice hors bornes (0 a 2047)"; return -1; }
    *idx = (int)k;
    return 0;
}

/* a ^ e (integer e): the result scale is min(a.scale * |e|,
 * max(scale, a.scale)); a negative e is 1 / a^|e| at scale */
static int bc_pow(const bcn_t *a, const bcn_t *e, bcn_t *r) {
    long k;
    bcn_t base = *a, acc;
    int neg, want, sv = g_scale, full;
    if (e->scale > 0) {
        int i;
        for (i = 0; i < e->scale; i++) if (e->d[i]) { g_err = "exposant non entier"; return -1; }
    }
    if (to_long(e, &k) < 0) return -1;
    neg = k < 0;
    if (neg) k = -k;
    full = (int)(a->scale * k > 1000 ? 1000 : a->scale * k);
    want = a->scale > g_scale ? a->scale : g_scale;
    if (full < want) want = full;
    from_long(1, &acc);
    g_scale = SHBC_SCALE_MAX;          /* exact products, truncated at the end */
    while (k > 0) {
        if (k & 1) { if (mul(&acc, &base, &acc) < 0) { g_scale = sv; return -1; } }
        k >>= 1;
        if (k && mul(&base, &base, &base) < 0) { g_scale = sv; return -1; }
        if (++g_steps > SHBC_STEPS_MAX) { g_scale = sv; g_err = "calcul trop long"; return -1; }
    }
    g_scale = sv;
    if (neg) {
        bcn_t one;
        from_long(1, &one);
        return divs(&one, &acc, r, g_scale);
    }
    if (acc.scale > want && rescale(&acc, want) < 0) return -1;
    *r = acc;
    return 0;
}

/* sqrt at scale max(scale, a.scale): Newton steps on x = (x + a/x) / 2 */
static int bc_sqrt(const bcn_t *a, bcn_t *r) {
    bcn_t x, y, two, t;
    int s = a->scale > g_scale ? a->scale : g_scale, sv = g_scale, it;
    if (a->neg) { g_err = "racine d'un nombre negatif"; return -1; }
    if (is_zero(a)) { bz(r); r->scale = s; r->n = s; return 0; }
    g_scale = s + 2;
    from_long(2, &two);
    /* start above the root: 10^(digits/2 + 1) */
    from_long(1, &x);
    { int k = (a->n - a->scale) / 2 + 1; while (k-- > 0) { bcn_t ten; from_long(10, &ten); if (mul(&x, &ten, &x) < 0) { g_scale = sv; return -1; } } }
    for (it = 0; it < 400; it++) {
        if (divs(a, &x, &t, g_scale) < 0 || add(&x, &t, &t, 0) < 0 || divs(&t, &two, &y, g_scale) < 0) { g_scale = sv; return -1; }
        if (cmp_mag(&y, &x) >= 0 && it > 0) break;
        x = y;
    }
    g_scale = sv;
    if (rescale(&x, s) < 0) return -1;
    *r = x;
    return 0;
}

/* ---- bc -l: the math library s c a l e j (Lot 156) ----
 * Each function works at a wider scale W (the scale plus guard digits
 * and the digits that the argument reduction or the result size can
 * cost), then truncates to the scale, as bc's library does with r / 1.
 * Algorithms (written for this shell, not bc's libmath.b):
 *   a(x)  arctangent: a(x) = pi/2 - a(1/x) above 1, halvings
 *         x / (1 + sqrt(1 + x^2)) down to 0.2, then the alternating series
 *   s(x)  sine: x reduced by 2 pi into [-pi, pi], then the Taylor series
 *   c(x)  cosine: s(x + pi / 2)
 *   e(x)  exponential: halvings down to 0.5, the series, then squarings;
 *         e(-x) is 1 / e(x)
 *   l(x)  natural log: l(x) = -l(1/x) below 1, square roots down to 2,
 *         then 2 atanh((x - 1) / (x + 1)); l(x <= 0) is 1 - 10^scale (bc)
 *   j(n,x) Bessel function of integer order n: the power series
 * Bounds: W stays at most SHBC_ML_WORK_MAX and a result must fit in
 * SHBC_DIGITS digits, else "argument trop grand (bibliotheque -l)". */
#define SHBC_ML_WORK_MAX 170
#define SHBC_ML_TERMS 4000
static int g_mathlib;
static bcn_t g_ml_pi;
static int g_ml_pi_w = -1;

static int ml_big(void) { g_err = "argument trop grand (bibliotheque -l)"; return -1; }
static int ml_tick(void) {
    if (++g_steps > SHBC_STEPS_MAX) { g_err = "calcul trop long"; return -1; }
    return 0;
}
static int ml_intdigits(const bcn_t *a) {
    int k = a->n - a->scale;
    while (k > 0 && a->d[a->scale + k - 1] == 0) k--;
    return k > 0 ? k : 0;
}
/* a > b (any scales) */
static int ml_gt(const bcn_t *a, const bcn_t *b) {
    bcn_t t;
    if (add(a, b, &t, 1) < 0) return 0;
    return !t.neg && !is_zero(&t);
}
/* a small fraction n / d at scale g_scale */
static int ml_frac(long n, long d, bcn_t *r) {
    bcn_t a, b;
    from_long(n, &a);
    from_long(d, &b);
    return divs(&a, &b, r, g_scale);
}
static int ml_mul_long(const bcn_t *a, long k, bcn_t *r) {
    bcn_t b;
    from_long(k, &b);
    return mul(a, &b, r);
}
static int ml_div_long(const bcn_t *a, long k, bcn_t *r) {
    bcn_t b;
    from_long(k, &b);
    return divs(a, &b, r, g_scale);
}

/* atan(x) by its series, for |x| <= 0.2, at scale g_scale */
static int ml_atan_series(const bcn_t *x, bcn_t *r) {
    bcn_t x2, p, t, sum;
    long n = 1;
    int it;
    if (mul(x, x, &x2) < 0) return -1;
    p = *x;
    sum = *x;
    for (it = 0; it < SHBC_ML_TERMS; it++) {
        n += 2;
        if (mul(&p, &x2, &p) < 0) return -1;
        p.neg ^= 1;
        if (ml_div_long(&p, n, &t) < 0) return -1;
        if (is_zero(&t)) break;
        if (add(&sum, &t, &sum, 0) < 0) return -1;
        if (ml_tick() < 0) return -1;
    }
    *r = sum;
    return 0;
}

/* pi = 16 atan(1/5) - 4 atan(1/239) (Machin), kept for the last W */
static int ml_pi(bcn_t *r) {
    bcn_t a, b, x;
    if (g_ml_pi_w == g_scale) { *r = g_ml_pi; return 0; }
    if (ml_frac(1, 5, &x) < 0 || ml_atan_series(&x, &a) < 0) return -1;
    if (ml_frac(1, 239, &x) < 0 || ml_atan_series(&x, &b) < 0) return -1;
    if (ml_mul_long(&a, 16, &a) < 0 || ml_mul_long(&b, 4, &b) < 0) return -1;
    if (add(&a, &b, &a, 1) < 0) return -1;
    g_ml_pi = a;
    g_ml_pi_w = g_scale;
    *r = a;
    return 0;
}

static int ml_atan(const bcn_t *xin, bcn_t *r) {
    bcn_t x = *xin, one, lim, t, half_pi;
    int neg = x.neg, k = 0, inv = 0;
    x.neg = 0;
    from_long(1, &one);
    if (ml_gt(&x, &one)) {
        if (divs(&one, &x, &x, g_scale) < 0) return -1;
        inv = 1;
    }
    if (ml_frac(1, 5, &lim) < 0) return -1;
    while (ml_gt(&x, &lim)) {
        /* x / (1 + sqrt(1 + x^2)) */
        if (mul(&x, &x, &t) < 0 || add(&t, &one, &t, 0) < 0 || bc_sqrt(&t, &t) < 0) return -1;
        if (add(&t, &one, &t, 0) < 0 || divs(&x, &t, &x, g_scale) < 0) return -1;
        k++;
        if (ml_tick() < 0) return -1;
    }
    if (ml_atan_series(&x, &t) < 0) return -1;
    while (k-- > 0) if (ml_mul_long(&t, 2, &t) < 0) return -1;
    if (inv) {
        if (ml_pi(&half_pi) < 0 || ml_div_long(&half_pi, 2, &half_pi) < 0) return -1;
        if (add(&half_pi, &t, &t, 1) < 0) return -1;
    }
    t.neg = neg && !is_zero(&t);
    *r = t;
    return 0;
}

static int ml_sin(const bcn_t *xin, bcn_t *r) {
    bcn_t x = *xin, pi, twopi, q, t, x2, term, sum;
    long n = 1;
    int it, sv = g_scale;
    if (ml_pi(&pi) < 0 || ml_mul_long(&pi, 2, &twopi) < 0) return -1;
    /* x - trunc(x / 2pi) * 2pi, then into [-pi, pi] */
    if (divs(&x, &twopi, &q, 0) < 0) return -1;
    if (mul(&q, &twopi, &t) < 0 || add(&x, &t, &x, 1) < 0) return -1;
    if (ml_gt(&x, &pi)) { if (add(&x, &twopi, &x, 1) < 0) return -1; }
    else { bcn_t mp = pi; mp.neg = 1; if (ml_gt(&mp, &x) && add(&x, &twopi, &x, 0) < 0) return -1; }
    (void)sv;
    if (mul(&x, &x, &x2) < 0) return -1;
    term = x;
    sum = x;
    for (it = 0; it < SHBC_ML_TERMS; it++) {
        if (mul(&term, &x2, &term) < 0) return -1;
        if (ml_div_long(&term, (n + 1) * (n + 2), &term) < 0) return -1;
        term.neg ^= 1;
        n += 2;
        if (is_zero(&term)) break;
        if (add(&sum, &term, &sum, 0) < 0) return -1;
        if (ml_tick() < 0) return -1;
    }
    *r = sum;
    return 0;
}

static int ml_cos(const bcn_t *x, bcn_t *r) {
    bcn_t pi, t;
    if (ml_pi(&pi) < 0 || ml_div_long(&pi, 2, &pi) < 0) return -1;
    if (add(x, &pi, &t, 0) < 0) return -1;
    return ml_sin(&t, r);
}

/* e^x for x >= 0 */
static int ml_exp_pos(const bcn_t *xin, bcn_t *r) {
    bcn_t x = *xin, half, term, sum, one;
    long n = 0;
    int k = 0, it;
    if (ml_frac(1, 2, &half) < 0) return -1;
    while (ml_gt(&x, &half)) {
        if (ml_div_long(&x, 2, &x) < 0) return -1;
        k++;
    }
    from_long(1, &one);
    term = one;
    sum = one;
    for (it = 0; it < SHBC_ML_TERMS; it++) {
        n++;
        if (mul(&term, &x, &term) < 0 || ml_div_long(&term, n, &term) < 0) return -1;
        if (is_zero(&term)) break;
        if (add(&sum, &term, &sum, 0) < 0) return -1;
        if (ml_tick() < 0) return -1;
    }
    while (k-- > 0) if (mul(&sum, &sum, &sum) < 0) return -1;
    *r = sum;
    return 0;
}

/* l(x) for x > 0 */
static int ml_ln(const bcn_t *xin, bcn_t *r) {
    bcn_t x = *xin, one, two, u, d, u2, p, t, sum;
    long n = 1;
    int k = 0, it, neg = 0;
    from_long(1, &one);
    from_long(2, &two);
    if (ml_gt(&one, &x)) {                   /* l(x) = -l(1/x) */
        if (divs(&one, &x, &x, g_scale) < 0) return -1;
        neg = 1;
    }
    while (ml_gt(&x, &two)) {
        if (bc_sqrt(&x, &x) < 0) return -1;
        k++;
        if (ml_tick() < 0) return -1;
    }
    /* 2 (u + u^3/3 + u^5/5 ...), u = (x - 1) / (x + 1) */
    if (add(&x, &one, &u, 1) < 0 || add(&x, &one, &d, 0) < 0 || divs(&u, &d, &u, g_scale) < 0) return -1;
    if (mul(&u, &u, &u2) < 0) return -1;
    p = u;
    sum = u;
    for (it = 0; it < SHBC_ML_TERMS; it++) {
        n += 2;
        if (mul(&p, &u2, &p) < 0 || ml_div_long(&p, n, &t) < 0) return -1;
        if (is_zero(&t)) break;
        if (add(&sum, &t, &sum, 0) < 0) return -1;
        if (ml_tick() < 0) return -1;
    }
    k++;                                     /* the factor 2 */
    while (k-- > 0) if (ml_mul_long(&sum, 2, &sum) < 0) return -1;
    sum.neg = neg && !is_zero(&sum);
    *r = sum;
    return 0;
}

/* j(n, x) = sum (-1)^m (x/2)^(2m+n) / (m! (m+n)!) */
static int ml_bessel(long nn, const bcn_t *x, bcn_t *r) {
    bcn_t h, h2, term, sum;
    long m, n = nn < 0 ? -nn : nn;
    int it;
    if (ml_div_long(x, 2, &h) < 0 || mul(&h, &h, &h2) < 0) return -1;
    from_long(1, &term);
    for (m = 1; m <= n; m++) {
        if (mul(&term, &h, &term) < 0 || ml_div_long(&term, m, &term) < 0) return -1;
        if (ml_tick() < 0) return -1;
    }
    sum = term;
    for (it = 1; it < SHBC_ML_TERMS; it++) {
        if (mul(&term, &h2, &term) < 0) return -1;
        if (ml_div_long(&term, (long)it * (it + n), &term) < 0) return -1;
        term.neg ^= 1;
        if (is_zero(&term)) break;
        if (add(&sum, &term, &sum, 0) < 0) return -1;
        if (ml_tick() < 0) return -1;
    }
    if (nn < 0 && (n & 1)) sum.neg ^= 1;
    norm(&sum);
    *r = sum;
    return 0;
}

/* ---- output: bc's form (.5, -.5, 0), lines cut at 70 characters ---- */
typedef struct { char *p; int cap, len, over; } ob_t;
static ob_t g_ob;
static void oc(char c) { if (g_ob.len >= g_ob.cap - 1) { g_ob.over = 1; return; } g_ob.p[g_ob.len++] = c; g_ob.p[g_ob.len] = 0; }

static void print_num_nl(const bcn_t *a, int nl);
static void print_num(const bcn_t *a) { print_num_nl(a, 1); }
/* a in base obase (2 to 16): the integer digits by division, then as many
 * fraction digits as obase needs to show 10^-scale (bc's rule) */
static void print_obase(const bcn_t *a, int nl) {
    static const char hx[] = "0123456789ABCDEF";
    char t[SHBC_DIGITS * 4 + 8];
    bcn_t ip = *a, fp, base, q, r;
    int k = 0, i, col = 0, nd = 0, sv = g_scale;
    from_long(g_obase, &base);
    ip.neg = 0;
    rescale(&ip, 0);
    fp = *a;
    fp.neg = 0;
    add(&fp, &ip, &fp, 1);
    if (a->neg) t[k++] = '-';
    {
        char rev[SHBC_DIGITS * 4];
        int m = 0;
        g_scale = 0;
        while (!is_zero(&ip) && m < (int)sizeof(rev)) {
            long d;
            divs(&ip, &base, &q, 0);
            mul(&q, &base, &r);
            add(&ip, &r, &r, 1);
            to_long(&r, &d);
            rev[m++] = hx[d];
            ip = q;
        }
        if (!m && a->scale == 0) rev[m++] = '0';      /* .5, not 0.5, as bc */
        while (m > 0) t[k++] = rev[--m];
    }
    if (a->scale > 0) {
        bcn_t pw, lim;
        from_long(1, &pw);
        from_long(10, &lim);
        g_scale = 0;
        {   /* nd: the smallest count with obase^nd >= 10^scale */
            bcn_t ten = lim;
            int j;
            from_long(1, &lim);
            for (j = 0; j < a->scale; j++) mul(&lim, &ten, &lim);
            while (cmp_mag(&pw, &lim) < 0 && nd < SHBC_DIGITS) { mul(&pw, &base, &pw); nd++; }
        }
        t[k++] = '.';
        g_scale = a->scale * 2 + 4;
        for (i = 0; i < nd && k < (int)sizeof(t) - 2; i++) {
            bcn_t di;
            long d;
            mul(&fp, &base, &fp);
            di = fp;
            rescale(&di, 0);
            to_long(&di, &d);
            t[k++] = hx[d];
            add(&fp, &di, &fp, 1);
        }
    }
    g_scale = sv;
    t[k] = 0;
    for (i = 0; t[i]; i++) {
        if (col == 68) { oc('\\'); oc('\n'); col = 0; }
        oc(t[i]);
        col++;
    }
    if (nl) oc('\n');
}

static void print_num_nl(const bcn_t *a, int nl) {
    char t[SHBC_DIGITS + 4];
    int k = 0, i, col = 0;
    if (is_zero(a)) { oc('0'); if (nl) oc('\n'); return; }     /* bc prints any zero as 0 */
    if (g_obase != 10) { print_obase(a, nl); return; }
    if (a->neg) t[k++] = '-';
    if (a->n == a->scale) { if (a->scale == 0) t[k++] = '0'; }
    for (i = a->n - 1; i >= 0; i--) {
        if (i == a->scale - 1) t[k++] = '.';
        t[k++] = (char)('0' + a->d[i]);
    }
    t[k] = 0;
    for (i = 0; t[i]; i++) {
        if (col == 68) { oc('\\'); oc('\n'); col = 0; }
        oc(t[i]);
        col++;
    }
    if (nl) oc('\n');
}

/* ---- parser and evaluator (recursive descent, evaluated as parsed) ---- */
static const char *g_p;

static void skip_sp(void) {
    for (;;) {
        while (*g_p == ' ' || *g_p == '\t' || (*g_p == '\\' && g_p[1] == '\n')) g_p += *g_p == '\\' ? 2 : 1;
        if (g_p[0] == '/' && g_p[1] == '*') {
            const char *e = g_p + 2;
            while (*e && !(e[0] == '*' && e[1] == '/')) e++;
            if (!*e) { g_err = "commentaire non ferme"; return; }
            g_p = e + 2;
            continue;
        }
        if (*g_p == '#') { while (*g_p && *g_p != '\n') g_p++; }
        return;
    }
}

static int expr(bcn_t *r);
static int rel(bcn_t *r);
static int expect_c(char c, const char *m);
static void skip_nl(void);
static int keyword(const char *w);
static int word_is(const char *s, int len, const char *w) {
    int i;
    for (i = 0; i < len; i++) if (s[i] != w[i]) return 0;
    return w[len] == 0;
}

static int number(bcn_t *r) {
    char dg[SHBC_DIGITS + 1];
    int n = 0, sc = 0, dot = 0, i;
    bz(r);
    if (g_ibase != 10 || (*g_p >= 'A' && *g_p <= 'F')) {
        /* bc: digits 0-9 and A-F in base ibase (integers here); a digit
         * at or above the base counts as base - 1, as in GNU bc */
        bcn_t base, dgt;
        from_long(g_ibase, &base);
        if (!((*g_p >= '0' && *g_p <= '9') || (*g_p >= 'A' && *g_p <= 'F'))) { g_err = "nombre attendu"; return -1; }
        {
            /* POSIX bc: a single-digit constant keeps its value whatever
             * ibase is (ibase = 2; 7 is 7, F is 15) */
            char nx = g_p[1];
            if (!((nx >= '0' && nx <= '9') || (nx >= 'A' && nx <= 'F') || nx == '.')) {
                from_long(*g_p <= '9' ? *g_p - '0' : *g_p - 'A' + 10, r);
                g_p++;
                return 0;
            }
        }
        while ((*g_p >= '0' && *g_p <= '9') || (*g_p >= 'A' && *g_p <= 'F')) {
            int v = *g_p <= '9' ? *g_p - '0' : *g_p - 'A' + 10;
            if (v >= g_ibase) v = g_ibase - 1;
            if (mul(r, &base, r) < 0) return -1;
            from_long(v, &dgt);
            if (add(r, &dgt, r, 0) < 0) return -1;
            g_p++;
        }
        if (*g_p == '.') { g_err = "fraction hors de la base 10 non disponible"; return -1; }
        return 0;
    }
    while ((*g_p >= '0' && *g_p <= '9') || (*g_p == '.' && !dot)) {
        if (*g_p == '.') { dot = 1; g_p++; continue; }
        if (n >= SHBC_DIGITS) { g_err = "nombre trop long (200 chiffres)"; return -1; }
        dg[n++] = *g_p++;
        if (dot) sc++;
    }
    if (n == 0) { g_err = "nombre attendu"; return -1; }
    for (i = 0; i < n; i++) r->d[i] = (unsigned char)(dg[n - 1 - i] - '0');
    r->n = n;
    r->scale = sc;
    norm(r);
    return 0;
}

static int call_body(char nm, bcfn_t *f, bcn_t *args, bcn_t *save, int *pn, int old, bcn_t *r);
/* f(args): the body runs with the params and autos bound, then they get
 * their old values back */
static int call(char nm, bcn_t *r) {
    bcfn_t *f = &g_fn[nm - 'a'];
    bcn_t *args, *save;
    int n = 0, old = g_skip, base = g_argtop, rc;
    if (base + 3 * SHBC_FN_PARAMS > SHBC_ARGSTK) { g_err = "appels trop profonds (24)"; return -1; }
    args = &g_argstk[base];
    save = &g_argstk[base + SHBC_FN_PARAMS];
    g_argtop += 3 * SHBC_FN_PARAMS;
    rc = call_body(nm, f, args, save, &n, old, r);
    g_argtop = base;
    return rc;
}

static int call_body(char nm, bcfn_t *f, bcn_t *args, bcn_t *save, int *pn, int old, bcn_t *r) {
    const char *back;
    int n = 0, i;
    (void)nm; (void)pn;
    g_p += 2;                                     /* the name and ( */
    for (;;) {
        skip_sp();
        if (*g_p == ')') { g_p++; break; }
        if (n >= SHBC_FN_PARAMS) { g_err = "trop d'arguments"; return -1; }
        if (rel(&args[n]) < 0) return -1;
        n++;
        skip_sp();
        if (*g_p == ',') g_p++;
        else if (*g_p != ')') { g_err = "')' attendu"; return -1; }
    }
    bz(r);
    if (g_skip) return 0;
    if (!f->body) { g_err = "fonction non definie"; return -1; }
    if (n != f->np) { g_err = "nombre d'arguments invalide"; return -1; }
    if (g_depth >= SHBC_DEPTH) { g_err = "appels trop profonds (24)"; return -1; }
    for (i = 0; i < f->np; i++) save[i] = g_var[f->p[i] - 'a'];
    for (i = 0; i < f->na; i++) save[SHBC_FN_PARAMS + i] = g_var[f->a[i] - 'a'];
    for (i = 0; i < f->np; i++) g_var[f->p[i] - 'a'] = args[i];
    for (i = 0; i < f->na; i++) bz(&g_var[f->a[i] - 'a']);
    back = g_p;
    g_p = f->body;
    g_depth++;
    for (;;) {
        skip_nl();
        if (g_err) break;
        if (*g_p == '}' || !*g_p) break;
        if (statement() < 0) break;
    }
    g_depth--;
    if (g_jump == 3) { *r = g_retval; }
    g_jump = 0;
    g_skip = old;
    for (i = 0; i < f->np; i++) g_var[f->p[i] - 'a'] = save[i];
    for (i = 0; i < f->na; i++) g_var[f->a[i] - 'a'] = save[SHBC_FN_PARAMS + i];
    g_p = back;
    return g_err ? -1 : 0;
}

/* name(args) with the library on: parses the arguments, picks W, runs,
 * truncates to the scale */
static int ml_call(char nm, bcn_t *r) {
    bcn_t a[2], v;
    int na = 0, want = nm == 'j' ? 2 : 1, s = g_scale, w, id, rc = 0;
    long order = 0;
    g_p += 2;
    for (;;) {
        skip_sp();
        if (*g_p == ')') { g_p++; break; }
        if (na >= 2) { g_err = "trop d'arguments"; return -1; }
        if (rel(&a[na]) < 0) return -1;
        na++;
        skip_sp();
        if (*g_p == ',') g_p++;
        else if (*g_p != ')') { g_err = "')' attendu"; return -1; }
    }
    bz(r);
    if (g_skip) return 0;
    if (na != want) { g_err = "nombre d'arguments invalide"; return -1; }
    if (nm == 'l' && (a[0].neg || is_zero(&a[0]))) {
        /* bc: l(x <= 0) returns 1 - 10^scale */
        bcn_t one, p = a[0];
        long k;
        from_long(1, &one);
        from_long(10, &p);
        bz(&v);
        from_long(1, &v);
        for (k = 0; k < s; k++) if (mul(&v, &p, &v) < 0) return -1;
        if (add(&one, &v, r, 1) < 0) return -1;
        return rescale(r, s);
    }
    if (nm == 'j') {
        bcn_t t = a[0];
        if (rescale(&t, 0) < 0 || to_long(&t, &order) < 0) return -1;
        if (order > 1000 || order < -1000) return ml_big();
        a[0] = a[1];
    }
    id = ml_intdigits(&a[0]);
    w = s + 12 + id;                         /* s c a: the reduction by 2 pi or 1/x */
    if (nm == 'l') {
        /* square roots bring a large x down, 1/x a small one: the guard
         * covers the k roots; x itself must fit at scale w */
        w = s + 20;
        if (id + w + 2 > SHBC_DIGITS) return ml_big();
    }
    if (nm == 'e' || nm == 'j') {
        /* e(x) has about 0.4343 x integer digits; the halvings (about
         * 3.3 per digit of x) and the squarings cost guard digits */
        long xi = 0;
        bcn_t t = a[0];
        t.neg = 0;
        if (id > 4) return ml_big();
        if (rescale(&t, 0) < 0 || to_long(&t, &xi) < 0) return -1;
        w = s + 10 + 4 * id + (int)(xi * 44 / 100);
        if (nm == 'e' && a[0].neg) {
            /* e(-x) = 1 / e(x) needs e(x) to s + 10 digits of relative
             * precision only; below 10^-(s+1) it truncates to 0 */
            if (xi * 43 / 100 > s + 1) { bz(r); return 0; }
            w = s + 10 + 4 * id;
        }
        if (nm == 'e' && (a[0].neg ? 0 : (int)(xi * 44 / 100)) + w + 2 > SHBC_DIGITS) return ml_big();
    }
    if (w > SHBC_ML_WORK_MAX) return ml_big();
    g_scale = w;
    if (a[0].scale > w && rescale(&a[0], w) < 0) { g_scale = s; return -1; }
    switch (nm) {
    case 's': rc = ml_sin(&a[0], &v); break;
    case 'c': rc = ml_cos(&a[0], &v); break;
    case 'a': rc = ml_atan(&a[0], &v); break;
    case 'l': rc = ml_ln(&a[0], &v); break;
    case 'j': rc = ml_bessel(order, &a[0], &v); break;
    default: {
        bcn_t ax = a[0];
        ax.neg = 0;
        rc = ml_exp_pos(&ax, &v);
        if (rc == 0 && a[0].neg) {
            bcn_t one;
            from_long(1, &one);
            rc = divs(&one, &v, &v, w);
        }
    } }
    g_scale = s;
    if (rc < 0) return -1;
    if (rescale(&v, s) < 0) return -1;
    *r = v;
    return 0;
}

static int primary(bcn_t *r) {
    skip_sp();
    if (g_err) return -1;
    if (*g_p == '(') {
        g_p++;
        if (expr(r) < 0) return -1;
        skip_sp();
        if (*g_p != ')') { g_err = "')' attendu"; return -1; }
        g_p++;
        return 0;
    }
    if ((*g_p >= '0' && *g_p <= '9') || *g_p == '.' || (*g_p >= 'A' && *g_p <= 'F')) return number(r);
    if (*g_p >= 'a' && *g_p <= 'z') {
        const char *s = g_p, *q;
        int len = 0;
        while (s[len] >= 'a' && s[len] <= 'z') len++;
        q = s + len;
        while (*q == ' ' || *q == '\t') q++;
        if (word_is(s, len, "sqrt") || word_is(s, len, "length") || (word_is(s, len, "scale") && *q == '(')) {
            int which = s[0] == 's' && s[1] == 'q' ? 0 : s[0] == 'l' ? 1 : 2;
            bcn_t a;
            g_p += len;
            skip_sp();
            if (*g_p != '(') { g_err = "'(' attendu"; return -1; }
            g_p++;
            if (expr(&a) < 0) return -1;
            skip_sp();
            if (*g_p != ')') { g_err = "')' attendu"; return -1; }
            g_p++;
            if (g_skip) { bz(r); return 0; }
            if (which == 0) return bc_sqrt(&a, r);
            if (which == 1) { int d = a.n; if (d == 0) d = 1; from_long(d, r); return 0; }
            from_long(a.scale, r);
            return 0;
        }
        if (word_is(s, len, "scale")) {
            g_p += 5;
            from_long(g_scale, r);
            return 0;
        }
        if (word_is(s, len, "ibase") || word_is(s, len, "obase")) {
            from_long(s[0] == 'i' ? g_ibase : g_obase, r);
            g_p += 5;
            return 0;
        }
        if (len == 1 && q[0] == '[') {
            bcn_t iv;
            bcel_t *e;
            int idx;
            g_p = q + 1;
            if (rel(&iv) < 0) return -1;
            if (expect_c(']', "']' attendu") < 0) return -1;
            bz(r);
            if (g_skip) return 0;
            if (index_of(&iv, &idx) < 0) return -1;
            e = elem(s[0], idx, 0);
            if (e) *r = e->v;
            return 0;
        }
        if (len != 1) { g_err = "nom inconnu (variables: une lettre)"; return -1; }
        if (q[0] == '(' && g_mathlib && !g_fn[s[0] - 'a'].body &&
            (s[0] == 's' || s[0] == 'c' || s[0] == 'a' || s[0] == 'l' || s[0] == 'e' || s[0] == 'j'))
            return ml_call(s[0], r);
        if (q[0] == '(') return call(s[0], r);
        g_p++;
        *r = g_var[s[0] - 'a'];
        return 0;
    }
    g_err = "expression attendue";
    return -1;
}

static int unary(bcn_t *r);
static int power(bcn_t *r) {
    bcn_t e;
    if (primary(r) < 0) return -1;
    skip_sp();
    if (*g_p == '^') {
        g_p++;
        if (unary(&e) < 0) return -1;      /* right associative, -x allowed */
        if (g_skip) return 0;
        return bc_pow(r, &e, r);
    }
    return 0;
}
static int unary(bcn_t *r) {
    skip_sp();
    if (*g_p == '-') {
        g_p++;
        if (unary(r) < 0) return -1;
        if (!is_zero(r)) r->neg ^= 1;
        return 0;
    }
    return power(r);
}
static int term(bcn_t *r) {
    if (unary(r) < 0) return -1;
    for (;;) {
        char op;
        bcn_t b;
        skip_sp();
        op = *g_p;
        if ((op != '*' && op != '/' && op != '%') || g_p[1] == '=') return 0;
        g_p++;
        if (unary(&b) < 0) return -1;
        if (g_skip) continue;
        if ((op == '*' ? mul(r, &b, r) : op == '/' ? bc_div(r, &b, r) : bc_mod(r, &b, r)) < 0) return -1;
    }
}
static int expr(bcn_t *r) {
    if (++g_steps > SHBC_STEPS_MAX) { g_err = "calcul trop long"; return -1; }
    if (term(r) < 0) return -1;
    for (;;) {
        char op;
        bcn_t b;
        skip_sp();
        op = *g_p;
        if ((op != '+' && op != '-') || g_p[1] == '=') return 0;
        g_p++;
        if (term(&b) < 0) return -1;
        if (g_skip) continue;
        if (add(r, &b, r, op == '-') < 0) return -1;
    }
}

/* relational: expr [op expr], 1 or 0 (bc allows them anywhere GNU
 * bc does: conditions and printed expressions) */
static int rel(bcn_t *r) {
    bcn_t b, d;
    int op = 0, c;
    if (expr(r) < 0) return -1;
    skip_sp();
    if (g_p[0] == '<' && g_p[1] == '=') op = 1;
    else if (g_p[0] == '>' && g_p[1] == '=') op = 2;
    else if (g_p[0] == '=' && g_p[1] == '=') op = 3;
    else if (g_p[0] == '!' && g_p[1] == '=') op = 4;
    else if (g_p[0] == '<') op = 5;
    else if (g_p[0] == '>') op = 6;
    if (!op) return 0;
    g_p += op <= 4 ? 2 : 1;
    if (expr(&b) < 0) return -1;
    if (g_skip) { bz(r); return 0; }
    if (add(r, &b, &d, 1) < 0) return -1;
    c = is_zero(&d) ? 0 : d.neg ? -1 : 1;
    from_long(op == 1 ? c <= 0 : op == 2 ? c >= 0 : op == 3 ? c == 0 : op == 4 ? c != 0 : op == 5 ? c < 0 : c > 0, r);
    return 0;
}

static int g_noprint;    /* the init and step of for: not printed */
static int statement(void);

static int keyword(const char *w) {
    int i;
    for (i = 0; w[i]; i++) if (g_p[i] != w[i]) return 0;
    if (g_p[i] >= 'a' && g_p[i] <= 'z') return 0;
    g_p += i;
    return 1;
}

static int expect_c(char c, const char *m) {
    skip_sp();
    if (*g_p != c) { if (!g_err) g_err = m; return -1; }
    g_p++;
    return 0;
}

/* a condition in parentheses: 1 when it holds (0 while skipping) */
static int cond(int *ok) {
    bcn_t v;
    if (expect_c('(', "'(' attendu") < 0) return -1;
    if (rel(&v) < 0) return -1;
    if (expect_c(')', "')' attendu") < 0) return -1;
    *ok = !g_skip && !is_zero(&v);
    return 0;
}

static void skip_nl(void) { for (;;) { skip_sp(); if (*g_p == '\n' || *g_p == ';') g_p++; else return; } }

/* the text of a string, with bc's escapes in print */
static int string_lit(int print_esc) {
    g_p++;
    while (*g_p && *g_p != '"') {
        char c = *g_p++;
        if (print_esc && c == '\\' && *g_p) {
            char e = *g_p++;
            c = e == 'n' ? '\n' : e == 't' ? '\t' : e == 'q' ? '"' : e;
        }
        if (!g_skip) oc(c);
    }
    if (*g_p != '"') { g_err = "chaine non fermee"; return -1; }
    g_p++;
    return 0;
}

static int simple_statement(void);

/* { ... }, if, while, for, print, a string, or a simple statement */
static int statement(void) {
    int old = g_skip, ok = 0;
    skip_sp();
    if (g_err) return -1;
    if (++g_steps > SHBC_STEPS_MAX) { g_err = "calcul trop long"; return -1; }
    if (*g_p == '{') {
        g_p++;
        for (;;) {
            skip_nl();
            if (g_err) return -1;
            if (*g_p == '}') { g_p++; return 0; }
            if (!*g_p) { g_err = "'}' attendu"; return -1; }
            if (statement() < 0) return -1;
        }
    }
    if (*g_p == '"') return string_lit(0);
    if (keyword("if")) {
        const char *save;
        if (cond(&ok) < 0) return -1;
        g_skip = old || !ok;
        if (statement() < 0) return -1;
        g_skip = old || g_jump;
        save = g_p;
        skip_nl();
        if (keyword("else")) {
            g_skip = old || ok;
            if (statement() < 0) return -1;
            g_skip = old || g_jump;
        } else g_p = save;
        return 0;
    }
    if (keyword("while")) {
        const char *p0 = g_p, *end = 0;
        for (;;) {
            g_p = p0;
            if (cond(&ok) < 0) return -1;
            g_skip = old || !ok;
            if (statement() < 0) return -1;
            if (g_jump == 1 || g_jump == 2) { if (g_jump == 1) ok = 0; g_jump = 0; }
            g_skip = old || g_jump;
            end = g_p;
            if (!ok || g_jump) break;
            if (++g_steps > SHBC_STEPS_MAX) { g_err = "calcul trop long"; return -1; }
        }
        g_p = end;
        return 0;
    }
    if (keyword("for")) {
        const char *pc, *pi, *pb, *end;
        bcn_t v;
        if (expect_c('(', "'(' attendu") < 0) return -1;
        skip_sp();
        g_noprint++;
        if (*g_p != ';' && simple_statement() < 0) { g_noprint--; return -1; }
        g_noprint--;
        if (expect_c(';', "';' attendu") < 0) return -1;
        pc = g_p;
        for (;;) {
            g_p = pc;
            skip_sp();
            if (*g_p == ';') ok = !old;
            else { if (rel(&v) < 0) return -1; ok = !old && !is_zero(&v); }
            if (expect_c(';', "';' attendu") < 0) return -1;
            pi = g_p;
            g_skip = 1;
            g_noprint++;
            skip_sp();
            if (*g_p != ')' && simple_statement() < 0) { g_noprint--; return -1; }
            g_noprint--;
            g_skip = old || g_jump;
            if (expect_c(')', "')' attendu") < 0) return -1;
            pb = g_p;
            g_skip = old || !ok;
            if (statement() < 0) return -1;
            if (g_jump == 1 || g_jump == 2) { if (g_jump == 1) ok = 0; g_jump = 0; }
            g_skip = old || g_jump;
            end = g_p;
            if (!ok || g_jump) break;
            g_p = pi;
            g_noprint++;
            skip_sp();
            if (*g_p != ')' && simple_statement() < 0) { g_noprint--; return -1; }
            g_noprint--;
            if (++g_steps > SHBC_STEPS_MAX) { g_err = "calcul trop long"; return -1; }
            (void)pb;
        }
        g_p = end;
        return 0;
    }
    if (keyword("break") || keyword("continue")) {
        if (!g_skip) { g_jump = g_p[-1] == 'k' ? 1 : 2; g_skip = 1; }
        return 0;
    }
    if (keyword("return")) {
        bcn_t v;
        bz(&v);
        skip_sp();
        if (*g_p == '(') { g_p++; if (rel(&v) < 0) return -1; if (expect_c(')', "')' attendu") < 0) return -1; }
        else if (*g_p && *g_p != '\n' && *g_p != ';' && *g_p != '}') { if (rel(&v) < 0) return -1; }
        if (!g_skip) {
            if (!g_depth) { g_err = "return hors d'une fonction"; return -1; }
            g_retval = v; g_jump = 3; g_skip = 1;
        }
        return 0;
    }
    if (keyword("define")) {
        bcfn_t f;
        char nm;
        int depth = 0;
        skip_sp();
        nm = *g_p;
        if (nm < 'a' || nm > 'z' || (g_p[1] >= 'a' && g_p[1] <= 'z')) { g_err = "nom de fonction: une lettre"; return -1; }
        g_p++;
        f.np = f.na = 0;
        if (expect_c('(', "'(' attendu") < 0) return -1;
        for (;;) {
            skip_sp();
            if (*g_p == ')') { g_p++; break; }
            if (*g_p < 'a' || *g_p > 'z' || f.np >= SHBC_FN_PARAMS) { g_err = "parametre invalide"; return -1; }
            f.p[f.np++] = *g_p++;
            skip_sp();
            if (*g_p == ',') g_p++;
        }
        skip_nl();
        if (*g_p != '{') { g_err = "'{' attendu"; return -1; }
        g_p++;
        skip_nl();
        if (keyword("auto")) {
            for (;;) {
                skip_sp();
                if (*g_p < 'a' || *g_p > 'z' || f.na >= SHBC_FN_PARAMS) { g_err = "auto invalide"; return -1; }
                f.a[f.na++] = *g_p++;
                skip_sp();
                if (*g_p != ',') break;
                g_p++;
            }
        }
        f.body = g_p;
        /* find the closing brace (strings and comments kept whole) */
        for (; *g_p; g_p++) {
            if (*g_p == '"') { g_p++; while (*g_p && *g_p != '"') g_p++; if (!*g_p) break; continue; }
            if (*g_p == '{') depth++;
            if (*g_p == '}') { if (!depth) break; depth--; }
        }
        if (*g_p != '}') { g_err = "'}' attendu"; return -1; }
        g_p++;
        if (!g_skip) g_fn[nm - 'a'] = f;
        return 0;
    }
    if (keyword("print")) {
        for (;;) {
            skip_sp();
            if (*g_p == '"') { if (string_lit(1) < 0) return -1; }
            else {
                bcn_t v;
                if (rel(&v) < 0) return -1;
                if (!g_skip) print_num_nl(&v, 0);
            }
            skip_sp();
            if (*g_p != ',') break;
            g_p++;
        }
        return 0;
    }
    return simple_statement();
}

/* one statement: var op= expr, var++ / var-- / ++var / --var,
 * scale = expr, or an expression (printed) */
static int simple_statement(void) {
    const char *s;
    skip_sp();
    if (g_err) return -1;
    s = g_p;
    if ((s[0] == '+' && s[1] == '+') || (s[0] == '-' && s[1] == '-') ||
        (s[0] >= 'a' && s[0] <= 'z' && !(s[1] >= 'a' && s[1] <= 'z') &&
         ((s[1] == '+' && s[2] == '+') || (s[1] == '-' && s[2] == '-')))) {
        int pre = s[0] == '+' || s[0] == '-', v = pre ? s[2] : s[0], dec = pre ? s[0] == '-' : s[1] == '-';
        bcn_t one;
        if (v < 'a' || v > 'z' || (pre && s[3] >= 'a' && s[3] <= 'z')) { g_err = "variable attendue"; return -1; }
        g_p = s + 3;
        if (g_skip) return 0;
        from_long(1, &one);
        {
            /* as a statement, x++ prints the old value and ++x the new
             * one (bc prints them: they are expressions, not assignments) */
            bcn_t old = g_var[v - 'a'];
            if (add(&g_var[v - 'a'], &one, &g_var[v - 'a'], dec) < 0) return -1;
            if (!g_noprint) print_num(pre ? &g_var[v - 'a'] : &old);
            return 0;
        }
    }
    if (*s >= 'a' && *s <= 'z') {
        /* the target: a variable, a[i], scale, ibase or obase */
        int len = 0, kind = 0, idx = 0;
        const char *q;
        bcn_t iv;
        while (s[len] >= 'a' && s[len] <= 'z') len++;
        if (word_is(s, len, "scale")) kind = 1;
        else if (word_is(s, len, "ibase")) kind = 2;
        else if (word_is(s, len, "obase")) kind = 3;
        else if (len != 1) kind = -1;
        q = s + len;
        while (*q == ' ' || *q == '\t') q++;
        if (kind == 0 && *q == '[') {
            g_p = q + 1;
            if (rel(&iv) < 0) return -1;
            if (expect_c(']', "']' attendu") < 0) return -1;
            kind = 4;
            q = g_p;
            while (*q == ' ' || *q == '\t') q++;
        }
        if (kind >= 0 && (q[0] == '=' && q[1] != '=' ? 1 :
            ((q[0] == '+' || q[0] == '-' || q[0] == '*' || q[0] == '/' || q[0] == '%' || q[0] == '^') && q[1] == '='))) {
            char op = q[0] == '=' ? 0 : q[0];
            bcn_t v, cur;
            bcel_t *e = 0;
            g_p = q + (op ? 2 : 1);
            if (expr(&v) < 0) return -1;
            if (g_skip) return 0;
            if (kind == 4) {
                if (index_of(&iv, &idx) < 0) return -1;
                e = elem(s[0], idx, 1);
                if (!e) return -1;
                cur = e->v;
            } else if (kind == 1) from_long(g_scale, &cur);
            else if (kind == 2) from_long(g_ibase, &cur);
            else if (kind == 3) from_long(g_obase, &cur);
            else cur = g_var[s[0] - 'a'];
            if (op) {
                int rc = op == '+' ? add(&cur, &v, &v, 0) : op == '-' ? add(&cur, &v, &v, 1) :
                         op == '*' ? mul(&cur, &v, &v) : op == '/' ? bc_div(&cur, &v, &v) :
                         op == '%' ? bc_mod(&cur, &v, &v) : bc_pow(&cur, &v, &v);
                if (rc < 0) return -1;
            }
            if (kind >= 1 && kind <= 3) {
                long k;
                if (to_long(&v, &k) < 0) return -1;
                if (kind == 1) {
                    if (k < 0 || k > SHBC_SCALE_MAX) { g_err = "scale hors bornes (0 a 100)"; return -1; }
                    g_scale = (int)k;
                } else {
                    if (k < 2 || k > 16) { g_err = "base hors bornes (2 a 16)"; return -1; }
                    if (kind == 2) g_ibase = (int)k; else g_obase = (int)k;
                }
            } else if (kind == 4) e->v = v;
            else g_var[s[0] - 'a'] = v;
            return 0;
        }
        g_p = s;
    }
    {
        bcn_t v;
        if (rel(&v) < 0) return -1;
        if (!g_skip && !g_noprint) print_num(&v);
    }
    return 0;
}

int shbc_exec(const char *prog, char *out, int cap, const char **msg) {
    return shbc_exec_lib(prog, out, cap, msg, 0);
}

int shbc_exec_lib(const char *prog, char *out, int cap, const char **msg, int mathlib) {
    int i, line_mark;
    g_err = 0; g_scale = mathlib ? 20 : 0; g_mathlib = mathlib; g_ml_pi_w = -1; g_steps = 0; g_skip = 0; g_noprint = 0; g_jump = 0; g_depth = 0; g_argtop = 0;
    g_nel = 0; g_ibase = 10; g_obase = 10;
    for (i = 0; i < SHBC_FUNCS; i++) g_fn[i].body = 0;
    for (i = 0; i < 26; i++) bz(&g_var[i]);
    g_ob.p = out; g_ob.cap = cap; g_ob.len = 0; g_ob.over = 0;
    if (cap > 0) out[0] = 0;
    g_p = prog;
    line_mark = 0;
    *msg = 0;
    for (;;) {
        skip_sp();
        if (g_err) break;
        if (!*g_p) break;
        if (*g_p == '\n') { g_p++; line_mark = g_ob.len; continue; }
        if (*g_p == ';') { g_p++; continue; }
        if (g_p[0] == 'q' && g_p[1] == 'u' && g_p[2] == 'i' && g_p[3] == 't') {
            /* bc quits when it reads quit: the statements before it on the
             * same line never run, so their output is dropped */
            g_ob.len = line_mark;
            if (cap > 0) out[line_mark] = 0;
            break;
        }
        if (statement() < 0) break;
        skip_sp();
        if (!g_err && *g_p && *g_p != '\n' && *g_p != ';') g_err = "fin d'instruction attendue";
        if (g_err) break;
    }
    if (!g_err && g_ob.over) g_err = "sortie trop longue";
    if (g_err) { *msg = g_err; return -1; }
    return 0;
}

static char g_bc_in[FSOPS_FILE_MAX + 1];
static char g_bc_out[SHBC_OUT_MAX];

int shbc_run(const fsops_io_t *io, const char *cwd, char args[][128], int argc, shbc_out_fn out, shbc_out_fn err) {
    char path[FSOPS_PATH_MAX], m[200];
    const char *msg;
    int n, k = 0, j, lib = 0, a0 = 0;
    if (argc >= 1 && args[0][0] == '-' && args[0][1] == 'l' && !args[0][2]) { lib = 1; a0 = 1; }
    else if (argc >= 1 && args[0][0] == '-' && args[0][1]) { err("bc: option inconnue (seule -l existe)"); return 1; }
    if (argc - a0 != 1) { err("bc: usage: bc [-l] FICHIER (ou cmd | bc [-l])"); return 1; }
    fsops_resolve(cwd, args[a0], path, FSOPS_PATH_MAX);
    n = fsops_read(io, path, g_bc_in, FSOPS_FILE_MAX);
    if (n < 0) { err("bc: fichier introuvable"); return 1; }
    g_bc_in[n] = 0;
    if (shbc_exec_lib(g_bc_in, g_bc_out, (int)sizeof(g_bc_out), &msg, lib) < 0) {
        out(g_bc_out);
        for (j = 0; "bc: "[j]; j++) m[k++] = "bc: "[j];
        for (j = 0; msg[j] && k < 196; j++) m[k++] = msg[j];
        m[k] = 0;
        err(m);
        return 1;
    }
    out(g_bc_out);
    return 0;
}
