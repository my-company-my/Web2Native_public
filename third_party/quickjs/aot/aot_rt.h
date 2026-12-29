/* Web2Native AOT: fast paths of the generated C code. Included after quickjs.c
   with W2N_AOT_DEFS. The meaning of every opcode is the one of JS_CallInternal():
   what is not here is executed by js_aot_step(). */
#ifndef W2N_AOT_RT_H
#define W2N_AOT_RT_H

int js_aot_step(JSContext *ctx, JSAotFrame *f, uint8_t *pc, JSValue *sp);
JSValue js_aot_call(JSContext *ctx, JSAotFrame *f, uint8_t *pc, JSValue *sp, int argc, int method);
void js_aot_free(JSContext *ctx, JSValue v);
int js_aot_poll(JSContext *ctx, JSAotFrame *f, uint8_t *pc, JSValue *sp);
int js_aot_to_bool(JSContext *ctx, JSValueConst v);
int js_aot_strict_eq(JSContext *ctx, JSValueConst a, JSValueConst b);
int js_aot_is_function(JSContext *ctx, JSValueConst v);
JSValue js_aot_atom(JSContext *ctx, JSAtom atom);
int js_aot_fast_element(JSContext *ctx, JSObject *p, uint32_t idx, JSValue *pval);
JSValue js_aot_get_field(JSContext *ctx, JSAotFrame *f, uint8_t *pc, JSValue *sp, JSAotIC *ic, JSAtom atom, JSValueConst obj);
int js_aot_put_field(JSContext *ctx, JSAotFrame *f, uint8_t *pc, JSValue *sp, JSAotIC *ic, JSAtom atom, JSValueConst obj, JSValue value);
int js_aot_define_field(JSContext *ctx, JSAotFrame *f, uint8_t *pc, JSValue *sp, JSAotIC *ic, JSAtom atom, JSValueConst obj, JSValue value);
int js_aot_put_element(JSContext *ctx, JSAotFrame *f, uint8_t *pc, JSValue *sp, JSValueConst obj, JSValue prop, JSValue value);
int js_aot_for_of_next(JSContext *ctx, JSAotFrame *f, uint8_t *pc, JSValue *sp, int offset);
JSValue js_aot_get_var(JSContext *ctx, JSAotFrame *f, uint8_t *pc, JSValue *sp, JSAotIC *ic, JSAtom atom, int throw_ref_error);

#define TAG(v) JS_VALUE_GET_TAG(v)
#define IVAL(v) JS_VALUE_GET_INT(v)
#define DVAL(v) JS_VALUE_GET_FLOAT64(v)
#define OVAL(v) JS_VALUE_GET_OBJ(v)
#define INT(i) js_int32(i)
#define DBL(d) js_float64(d)
#define BOOL_(c) js_bool(c)
/* functions, because the commas of JS_MKVAL() break the macros below */
static inline JSValue aot_val(int tag, int v) { return JS_MKVAL(tag, v); }
#define UND aot_val(JS_TAG_UNDEFINED, 0)
#define NUL aot_val(JS_TAG_NULL, 0)
#define UNI aot_val(JS_TAG_UNINITIALIZED, 0)
#define CATCHPOS(pos) aot_val(JS_TAG_CATCH_OFFSET, pos)
#define DUP(v) js_dup(v)
/* AOT_SMALL: for functions without loops. The fast paths are not repeated in
   every place, so the machine code is some times smaller */
#if defined(_MSC_VER) && !defined(__clang__)
#define AOT_INLINE static __forceinline
#define aot_unreachable() __assume(0)
#else
#define AOT_INLINE static inline __attribute__((always_inline))
#define aot_unreachable() __builtin_unreachable()
#endif
#ifdef AOT_SMALL
#define AOT_HOT static no_inline
#else
#define AOT_HOT AOT_INLINE
#endif
AOT_HOT void aot_free(JSContext *ctx, JSValue v)
{
    if (JS_VALUE_HAS_REF_COUNT(v)) {
        void *p = JS_VALUE_GET_PTR(v);
        if (JS_REF_COUNT_DEC(p) <= 0)
            js_aot_free(ctx, v);
    }
}
#ifdef AOT_SMALL
#define FREE(v) do { if (JS_VALUE_HAS_REF_COUNT(v)) aot_free(ctx, v); } while (0)
#else
#define FREE(v) aot_free(ctx, v)
#endif
/* FREEIF(own, v): own is known when the code is generated */
#define FREEIF(own, v) do { if (own) FREE(v); } while (0)
#define OWNED(own, v) ((own) ? (v) : DUP(v))
#define ATOM(pos) get_u32(bc + (pos) + 1)

#define PROLOG \
    JSStackFrame *sf = f->sf; (void)sf; \
    JSFunctionBytecode *b = f->b; \
    uint8_t *const bc = b->byte_code_buf; (void)bc; \
    JSValue *const s = f->stack_buf, *const vb = f->var_buf, *const ab = f->arg_buf; (void)s; (void)vb; (void)ab; \
    JSVarRef **const vr = f->var_refs; (void)vr; \
    JSAotIC *const ics = b->aot_ic; (void)ics; \
    int rc = JS_AOT_EXCEPTION;

/* one opcode in the interpreter. The operands are already in s[] */
#define STEP(pos, d, X) if (unlikely(js_aot_step(ctx, f, bc + (pos), s + (d)))) goto X;

#define TOBOOL(v) ((uint32_t)TAG(v) <= JS_TAG_UNDEFINED ? IVAL(v) : js_aot_to_bool(ctx, v))
#define POLL(pos, d, X) if (unlikely(--ctx->interrupt_counter <= 0) && js_aot_poll(ctx, f, bc + (pos), s + (d))) goto X;

AOT_INLINE int aot_num(JSValueConst v, double *d)
{
    if (JS_TAG_IS_FLOAT64(TAG(v))) { *d = DVAL(v); return 1; }
    if (TAG(v) == JS_TAG_INT) { *d = IVAL(v); return 1; }
    return 0;
}
AOT_INLINE JSValue aot_mul(int32_t a, int32_t b)
{
    int64_t r = (int64_t)a * b;
    if (unlikely((int32_t)r != r)) return DBL((double)r);
    if (unlikely(r == 0 && (a | b) < 0)) return DBL(-0.0);
    return INT((int32_t)r);
}
AOT_INLINE JSValue aot_i64(int64_t r)
{
    return likely((int32_t)r == r) ? INT((int32_t)r) : DBL((double)r);
}
#define BOTHINT(x, y) (TAG(x) == JS_TAG_INT && TAG(y) == JS_TAG_INT)
#ifdef AOT_SMALL
enum { AOT_ADD, AOT_SUB, AOT_MUL, AOT_DIV, AOT_LT, AOT_LE, AOT_GT, AOT_GE, AOT_EQ, AOT_NE };
static no_inline int aot_arith(JSValue *t, JSValueConst x, JSValueConst y, int op)
{
    double a, b;
    if (BOTHINT(x, y)) {
        int32_t i = IVAL(x), j = IVAL(y);
        switch(op) {
        case AOT_ADD: *t = aot_i64((int64_t)i + j); break;
        case AOT_SUB: *t = aot_i64((int64_t)i - j); break;
        case AOT_MUL: *t = aot_mul(i, j); break;
        case AOT_DIV: *t = js_number((double)i / (double)j); break;
        case AOT_LT: *t = BOOL_(i < j); break;
        case AOT_LE: *t = BOOL_(i <= j); break;
        case AOT_GT: *t = BOOL_(i > j); break;
        case AOT_GE: *t = BOOL_(i >= j); break;
        case AOT_EQ: *t = BOOL_(i == j); break;
        default: *t = BOOL_(i != j); break;
        }
        return 1;
    }
    if (!aot_num(x, &a) || !aot_num(y, &b))
        return 0;
    switch(op) {
    case AOT_ADD: *t = DBL(a + b); break;
    case AOT_SUB: *t = DBL(a - b); break;
    case AOT_MUL: *t = DBL(a * b); break;
    case AOT_DIV: *t = js_number(a / b); break;
    case AOT_LT: *t = BOOL_(a < b); break;
    case AOT_LE: *t = BOOL_(a <= b); break;
    case AOT_GT: *t = BOOL_(a > b); break;
    case AOT_GE: *t = BOOL_(a >= b); break;
    case AOT_EQ: *t = BOOL_(a == b); break;
    default: *t = BOOL_(a != b); break;
    }
    return 1;
}
#endif

/* binary operators: t = x op y. SLOW: puts the operands in s[] and does the step */
#define SLOW2(t, x, ox, y, oy, pos, d, X) { s[(d) - 2] = OWNED(ox, x); s[(d) - 1] = OWNED(oy, y); STEP(pos, d, X); t = s[(d) - 2]; }
#define ARITH(t, x, ox, y, oy, pos, d, X, IEXPR, DEXPR) { double d1, d2; \
    if (likely(BOTHINT(x, y))) { int32_t i1 = IVAL(x), i2 = IVAL(y); t = IEXPR; } \
    else if (likely(aot_num(x, &d1) && aot_num(y, &d2))) t = DEXPR; \
    else SLOW2(t, x, ox, y, oy, pos, d, X) }
#ifdef AOT_SMALL
#define ARITH_(t, x, ox, y, oy, pos, d, X, op) { JSValue v_; if (likely(aot_arith(&v_, x, y, op))) t = v_; \
    else SLOW2(t, x, ox, y, oy, pos, d, X) }
#define ADD(...) ARITH_(__VA_ARGS__, AOT_ADD)
#define SUB(...) ARITH_(__VA_ARGS__, AOT_SUB)
#define MUL(...) ARITH_(__VA_ARGS__, AOT_MUL)
#define DIV(...) ARITH_(__VA_ARGS__, AOT_DIV)
#else
#define ADD(...) ARITH(__VA_ARGS__, aot_i64((int64_t)i1 + i2), DBL(d1 + d2))
#define SUB(...) ARITH(__VA_ARGS__, aot_i64((int64_t)i1 - i2), DBL(d1 - d2))
#define MUL(...) ARITH(__VA_ARGS__, aot_mul(i1, i2), DBL(d1 * d2))
#define DIV(...) ARITH(__VA_ARGS__, js_number((double)i1 / (double)i2), js_number(d1 / d2))
#endif
#define MOD(t, x, ox, y, oy, pos, d, X) { \
    if (likely(BOTHINT(x, y) && IVAL(x) >= 0 && IVAL(y) > 0)) t = INT(IVAL(x) % IVAL(y)); \
    else SLOW2(t, x, ox, y, oy, pos, d, X) }
#define LOGIC(t, x, ox, y, oy, pos, d, X, EXPR) { \
    if (likely(BOTHINT(x, y))) { uint32_t i1 = IVAL(x), i2 = IVAL(y); t = EXPR; } \
    else SLOW2(t, x, ox, y, oy, pos, d, X) }
#define SHL(...) LOGIC(__VA_ARGS__, INT((int32_t)(i1 << (i2 & 31))))
#define SAR(...) LOGIC(__VA_ARGS__, INT((int32_t)i1 >> (i2 & 31)))
#define SHR(...) LOGIC(__VA_ARGS__, js_uint32(i1 >> (i2 & 31)))
#define AND(...) LOGIC(__VA_ARGS__, INT((int32_t)(i1 & i2)))
#define OR(...) LOGIC(__VA_ARGS__, INT((int32_t)(i1 | i2)))
#define XOR(...) LOGIC(__VA_ARGS__, INT((int32_t)(i1 ^ i2)))
#ifdef AOT_SMALL
#define CMP(op, t, x, ox, y, oy, pos, d, X) ARITH_(t, x, ox, y, oy, pos, d, X, (1 op 2 ? (1 op 1 ? AOT_LE : AOT_LT) : (1 op 1 ? AOT_GE : AOT_GT)))
static no_inline int aot_seq(JSContext *ctx, JSValueConst x, JSValueConst y)
{
    double d1, d2;
    if (aot_num(x, &d1) && aot_num(y, &d2))
        return d1 == d2;
    return js_aot_strict_eq(ctx, x, y);
}
#define STRICTEQ(neg, t, x, ox, y, oy) { int r_ = aot_seq(ctx, x, y); FREEIF(ox, x); FREEIF(oy, y); t = BOOL_(r_ ^ (neg)); }
#define EQ(neg, t, x, ox, y, oy, pos, d, X) ARITH_(t, x, ox, y, oy, pos, d, X, (neg) ? AOT_NE : AOT_EQ)
#else
#define CMP(op, t, x, ox, y, oy, pos, d, X) ARITH(t, x, ox, y, oy, pos, d, X, BOOL_(i1 op i2), BOOL_(d1 op d2))
/* neg: 0 or 1 */
#define STRICTEQ(neg, t, x, ox, y, oy) { double d1, d2; int r_; \
    if (likely(BOTHINT(x, y))) r_ = IVAL(x) == IVAL(y); \
    else if (aot_num(x, &d1) && aot_num(y, &d2)) r_ = d1 == d2; \
    else { r_ = js_aot_strict_eq(ctx, x, y); FREEIF(ox, x); FREEIF(oy, y); } \
    t = BOOL_(r_ ^ (neg)); }
#define EQ(neg, t, x, ox, y, oy, pos, d, X) ARITH(t, x, ox, y, oy, pos, d, X, BOOL_((i1 == i2) ^ (neg)), BOOL_((d1 == d2) ^ (neg)))
#endif
/* x == null with a constant null or undefined */
#define EQNULL(neg, t, x, ox) { int r_ = TAG(x) == JS_TAG_NULL || TAG(x) == JS_TAG_UNDEFINED || \
    (TAG(x) == JS_TAG_OBJECT && OVAL(x)->is_HTMLDDA); FREEIF(ox, x); t = BOOL_(r_ ^ (neg)); }

/* unary: x is in t or in a local variable */
#define SLOW1(t, x, ox, pos, d, X) { s[(d) - 1] = OWNED(ox, x); STEP(pos, d, X); t = s[(d) - 1]; }
#define INCDEC(t, x, ox, pos, d, X, lim, add) { \
    if (likely(TAG(x) == JS_TAG_INT && IVAL(x) != (lim))) t = INT(IVAL(x) + (add)); \
    else if (JS_TAG_IS_FLOAT64(TAG(x))) t = DBL(DVAL(x) + (add)); \
    else SLOW1(t, x, ox, pos, d, X) }
#define NEG(t, x, ox, pos, d, X) { \
    if (likely(TAG(x) == JS_TAG_INT && IVAL(x) != 0 && IVAL(x) != INT32_MIN)) t = INT(-IVAL(x)); \
    else if (JS_TAG_IS_FLOAT64(TAG(x))) t = DBL(-DVAL(x)); \
    else SLOW1(t, x, ox, pos, d, X) }
#define PLUS(t, x, ox, pos, d, X) { \
    if (likely(TAG(x) == JS_TAG_INT || JS_TAG_IS_FLOAT64(TAG(x)))) t = x; \
    else SLOW1(t, x, ox, pos, d, X) }
#define NOT(t, x, ox, pos, d, X) { \
    if (likely(TAG(x) == JS_TAG_INT)) t = INT(~IVAL(x)); \
    else SLOW1(t, x, ox, pos, d, X) }
/* t: old value, u: new value */
#define POSTINC(t, u, x, ox, pos, d, X, lim, add) { \
    if (likely(TAG(x) == JS_TAG_INT && IVAL(x) != (lim))) { int32_t i1 = IVAL(x); t = INT(i1); u = INT(i1 + (add)); } \
    else { s[(d) - 1] = OWNED(ox, x); STEP(pos, d, X); t = s[(d) - 1]; u = s[d]; } }
/* the local variable is in memory during the step */
#define LOCINC(l, i, pos, d, X, lim, add) { \
    if (likely(TAG(l) == JS_TAG_INT && IVAL(l) != (lim))) l = INT(IVAL(l) + (add)); \
    else if (JS_TAG_IS_FLOAT64(TAG(l))) l = DBL(DVAL(l) + (add)); \
    else { int e_; vb[i] = l; e_ = js_aot_step(ctx, f, bc + (pos), s + (d)); l = vb[i]; if (unlikely(e_)) goto X; } }
#define LOCADD(l, i, y, oy, pos, d, X) { double d1, d2; \
    if (likely(BOTHINT(l, y))) l = aot_i64((int64_t)IVAL(l) + IVAL(y)); \
    else if (likely(aot_num(l, &d1) && aot_num(y, &d2))) l = DBL(d1 + d2); \
    else { int e_; s[(d) - 1] = OWNED(oy, y); vb[i] = l; e_ = js_aot_step(ctx, f, bc + (pos), s + (d)); l = vb[i]; if (unlikely(e_)) goto X; } }

/* properties. t can be the same variable as x */
#define GETPROP(v, x, n, atom, pos, npc, d, X) \
    JSAotIC *ic = &ics[n]; JSObject *p_; \
    if (likely(TAG(x) == JS_TAG_OBJECT && (p_ = OVAL(x), ic->shape == p_->shape) && !ic->holder && ic->idx != JS_AOT_ABSENT)) \
        v = DUP(p_->prop[ic->idx].u.value); \
    else { v = js_aot_get_field(ctx, f, bc + (npc), s + (d), ic, atom, x);
#ifdef AOT_SMALL
static no_inline JSValue aot_getprop(JSContext *ctx, JSAotFrame *f, uint8_t *pc, JSValue *sp, JSAotIC *ic, JSAtom atom, JSValueConst x)
{
    JSObject *p;
    if (likely(TAG(x) == JS_TAG_OBJECT && (p = OVAL(x), ic->shape == p->shape) && !ic->holder && ic->idx != JS_AOT_ABSENT))
        return DUP(p->prop[ic->idx].u.value);
    return js_aot_get_field(ctx, f, pc, sp, ic, atom, x);
}
#undef GETPROP
#define GETPROP(v, x, n, atom, pos, npc, d, X) { v = aot_getprop(ctx, f, bc + (npc), s + (d), &ics[n], atom, x);
#endif
#define GETFIELD(t, x, ox, n, atom, pos, npc, d, X) { JSValue v_; \
    GETPROP(v_, x, n, atom, pos, npc, d, X) if (unlikely(JS_IsException(v_))) { s[(d) - 1] = OWNED(ox, x); goto X; } } \
    FREEIF(ox, x); t = v_; }
#define GETFIELD2(t, x, ox, n, atom, pos, npc, d, X) { JSValue v_; \
    GETPROP(v_, x, n, atom, pos, npc, d, X) if (unlikely(JS_IsException(v_))) { s[(d) - 1] = OWNED(ox, x); goto X; } } \
    t = v_; }
#define GETLENGTH(t, x, ox, n, atom, pos, npc, d, X) { \
    if (TAG(x) == JS_TAG_STRING) { int32_t n_ = JS_VALUE_GET_STRING(x)->len; FREEIF(ox, x); t = INT(n_); } \
    else GETFIELD(t, x, ox, n, atom, pos, npc, d, X) }
/* the interpreter frees the object before the exception: s + d - 2 */
#ifdef AOT_SMALL
static no_inline int aot_putprop(JSContext *ctx, JSAotFrame *f, uint8_t *pc, JSValue *sp, JSAotIC *ic, JSAtom atom, JSValueConst x, JSValue y)
{
    JSObject *p;
    if (likely(TAG(x) == JS_TAG_OBJECT && (p = OVAL(x), ic->shape == p->shape) && !ic->nshape)) {
        JSValue *q = &p->prop[ic->idx].u.value, o = *q;
        *q = y;
        aot_free(ctx, o);
        return 0;
    }
    return js_aot_put_field(ctx, f, pc, sp, ic, atom, x, y);
}
#define PUTFIELD(x, ox, y, oy, n, pos, npc, d, X) { \
    int e_ = aot_putprop(ctx, f, bc + (npc), s + (d) - 2, &ics[n], ATOM(pos), x, OWNED(oy, y)); FREEIF(ox, x); if (unlikely(e_)) goto X; }
#else
#define PUTFIELD(x, ox, y, oy, n, pos, npc, d, X) { JSAotIC *ic = &ics[n]; JSObject *p_; \
    if (likely(TAG(x) == JS_TAG_OBJECT && (p_ = OVAL(x), ic->shape == p_->shape) && !ic->nshape)) { \
        JSValue *q_ = &p_->prop[ic->idx].u.value, o_ = *q_; *q_ = OWNED(oy, y); FREE(o_); FREEIF(ox, x); } \
    else { int e_ = js_aot_put_field(ctx, f, bc + (npc), s + (d) - 2, ic, ATOM(pos), x, OWNED(oy, y)); FREEIF(ox, x); if (unlikely(e_)) goto X; } }
#endif
/* the object stays in the stack */
#define DEFFIELD(x, ox, y, oy, n, pos, npc, d, X) { \
    if (unlikely(js_aot_define_field(ctx, f, bc + (npc), s + (d) - 1, &ics[n], ATOM(pos), x, OWNED(oy, y)))) { s[(d) - 2] = OWNED(ox, x); goto X; } }
#ifdef AOT_SMALL
static no_inline int aot_element(JSContext *ctx, JSValue *pv, JSValueConst x, JSValueConst y)
{
    return TAG(x) == JS_TAG_OBJECT && TAG(y) == JS_TAG_INT && js_aot_fast_element(ctx, OVAL(x), IVAL(y), pv);
}
#define ELEMENT(v, x, y) aot_element(ctx, &v, x, y)
#else
#define ELEMENT(v, x, y) \
    (likely(TAG(x) == JS_TAG_OBJECT && TAG(y) == JS_TAG_INT) && \
     (likely(OVAL(x)->class_id == JS_CLASS_ARRAY && (uint32_t)IVAL(y) < OVAL(x)->u.array.count) ? \
      (v = DUP(OVAL(x)->u.array.u.values[(uint32_t)IVAL(y)]), 1) : js_aot_fast_element(ctx, OVAL(x), IVAL(y), &v)))
#endif
#define GETELEM(t, x, ox, y, oy, pos, d, X) { JSValue v_; \
    if (likely(ELEMENT(v_, x, y))) { FREEIF(ox, x); t = v_; } \
    else SLOW2(t, x, ox, y, oy, pos, d, X) }
/* keeps the object: t is the object, u is the value */
#define GETELEM2(t, u, x, ox, y, oy, pos, d, X) { JSValue v_; \
    if (likely(ELEMENT(v_, x, y))) { t = OWNED(ox, x); u = v_; } \
    else { s[(d) - 2] = OWNED(ox, x); s[(d) - 1] = OWNED(oy, y); STEP(pos, d, X); t = s[(d) - 2]; u = s[(d) - 1]; } }
#define PUTELEM(x, ox, y, oy, z, oz, pos, d, X) { JSObject *p_; \
    if (likely(TAG(x) == JS_TAG_OBJECT && TAG(y) == JS_TAG_INT && (p_ = OVAL(x))->class_id == JS_CLASS_ARRAY && \
               (uint32_t)IVAL(y) < p_->u.array.count)) { \
        JSValue *q_ = &p_->u.array.u.values[(uint32_t)IVAL(y)], o_ = *q_; *q_ = OWNED(oz, z); FREE(o_); FREEIF(ox, x); } \
    else { int e_ = js_aot_put_element(ctx, f, bc + (pos) + 1, s + (d) - 3, x, OWNED(oy, y), OWNED(oz, z)); FREEIF(ox, x); if (unlikely(e_)) goto X; } }
#ifdef AOT_SMALL
static no_inline JSValue aot_getvar(JSContext *ctx, JSAotFrame *f, uint8_t *pc, JSValue *sp, JSAotIC *ic, JSAtom atom, int thr)
{
    JSObject *p = OVAL(ctx->global_var_obj);
    if (likely(ic->shape == p->shape && (!ic->nshape || (p = OVAL(ctx->global_obj), ic->nshape == p->shape)) &&
               TAG(p->prop[ic->idx].u.value) != JS_TAG_UNINITIALIZED))
        return DUP(p->prop[ic->idx].u.value);
    return js_aot_get_var(ctx, f, pc, sp, ic, atom, thr);
}
#define GETVAR(t, n, pos, d, X, thr) { JSValue v_ = aot_getvar(ctx, f, bc + (pos) + 5, s + (d), &ics[n], ATOM(pos), thr); \
    if (unlikely(JS_IsException(v_))) goto X; t = v_; }
#else
#define GETVAR(t, n, pos, d, X, thr) { JSAotIC *ic = &ics[n]; JSObject *p_ = OVAL(ctx->global_var_obj), *g_; JSValue v_; \
    if (likely(ic->shape == p_->shape && (!ic->nshape || (g_ = OVAL(ctx->global_obj), p_ = g_, ic->nshape == g_->shape)) && \
               TAG(p_->prop[ic->idx].u.value) != JS_TAG_UNINITIALIZED)) v_ = DUP(p_->prop[ic->idx].u.value); \
    else { v_ = js_aot_get_var(ctx, f, bc + (pos) + 5, s + (d), ic, ATOM(pos), thr); if (unlikely(JS_IsException(v_))) goto X; } \
    t = v_; }
#endif
#define CALL(t, pos, npc, d, argc, method, X) { JSValue v_ = js_aot_call(ctx, f, bc + (npc), s + (d), argc, method); \
    if (unlikely(JS_IsException(v_))) goto X; t = v_; }
#define SETV(p, v) { JSValue *q_ = (p), o_ = *q_; *q_ = (v); FREE(o_); }
/* the old value has no reference count */
#define SETN(l, v) l = (v);
/* known types */
#ifdef AOT_SMALL
#define ASM(c)
#else
#define ASM(c) if (!(c)) aot_unreachable();
#endif
#define AI(x) ASM(TAG(x) == JS_TAG_INT)
#define AF(x) ASM(JS_TAG_IS_FLOAT64(TAG(x)))
#define AN(x) ASM(TAG(x) == JS_TAG_INT || JS_TAG_IS_FLOAT64(TAG(x)))
#define AB(x) ASM(TAG(x) == JS_TAG_BOOL)
#define AR(x) ASM(!JS_VALUE_HAS_REF_COUNT(x))
#define SETL(l, v) { JSValue o_ = l; l = (v); FREE(o_); }
#endif
