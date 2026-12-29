/* Web2Native AOT: part of quickjs.c. Slow paths that the machine code calls. */

static int js_aot_alloc_ic(JSContext *ctx, JSFunctionBytecode *b)
{
    b->aot_ic = js_mallocz(ctx, sizeof(b->aot_ic[0]) * max_int(b->aot_ic_count, 1));
    return b->aot_ic ? 0 : -1;
}

void js_aot_bind(JSRuntime *rt, const JSAotEntry *table, int len, const char *source)
{
    rt->aot_table = table;
    rt->aot_table_len = table ? len : 0;
    rt->aot_next = 0;
    rt->aot_source = source;
}

int js_aot_set_module_name(JSContext *ctx, JSModuleDef *m, const char *name)
{
    JSAtom atom = JS_NewAtom(ctx, name);
    if (atom == JS_ATOM_NULL)
        return -1;
    JS_FreeAtom(ctx, m->module_name);
    m->module_name = atom;
    return 0;
}

static void js_aot_function_read(JSContext *ctx, JSFunctionBytecode *b)
{
    JSRuntime *rt = ctx->rt;
    int i = rt->aot_next++;
    if (rt->aot_read_func)
        rt->aot_read_func(ctx, b, i, rt->aot_read_opaque);
    if (i < rt->aot_table_len) {
        const JSAotEntry *e = &rt->aot_table[i];
        b->aot_fn = e->fn;
        b->aot_ic_count = e->ic_count;
        if (rt->aot_source && e->source_len) {
            b->aot_source = rt->aot_source + e->source_pos;
            b->aot_source_len = e->source_len;
        }
    }
}

/* Runs one opcode with the code of the interpreter. pc is the address of the
   opcode. On exception, pc and sp of the frame are as in the interpreter. */
#undef SWITCH
#undef CASE
#undef DEFAULT
#undef BREAK
#define SWITCH(pc) switch(opcode = *pc++)
#define CASE(op) case op
#define DEFAULT default
#define BREAK goto step_done
#undef OP_CMP

no_inline int js_aot_step(JSContext *ctx, JSAotFrame *f, uint8_t *pc, JSValue *sp)
{
    JSRuntime *rt = ctx->rt;
    JSContext *caller_ctx = ctx;
    JSValueConst func_obj = f->sf->cur_func;
    JSStackFrame *sf = f->sf;
    JSFunctionBytecode *b = f->b;
    JSVarRef **var_refs = f->var_refs;
    JSValue *var_buf = f->var_buf, *arg_buf = f->arg_buf, *stack_buf = f->stack_buf;
    JSObject *p = f->p;
    JSValueConst this_obj = f->this_obj, new_target = f->new_target;
    int argc = f->argc;
    JSValueConst *argv = f->argv;
    JSValue ret_val;
    int opcode, i, call_argc;
    JSValue *call_argv;

    SWITCH(pc) {
#define W2N_AOT_STEP
#include "../quickjs.c"
#undef W2N_AOT_STEP
    }
 step_done:
    return 0;
 done:
 done_generator:
    /* the generator never asks for these opcodes */
    abort();
 exception:
    f->pc = pc;
    f->sp = sp;
    return -1;
}

/* JS_CallInternal() for a function with machine code that is not a generator */
static JSValue js_aot_invoke(JSContext *caller_ctx, JSObject *p, JSFunctionBytecode *b,
                             JSValueConst func_obj, JSValueConst this_obj,
                             int argc, JSValueConst *argv)
{
    JSRuntime *rt = caller_ctx->rt;
    JSContext *ctx = b->realm;
    JSStackFrame sf_s, *sf = &sf_s;
    JSAotFrame f;
    JSValue *local_buf, *pval;
    size_t alloca_size;
    int i, n, arg_allocated;

    if (js_poll_interrupts(caller_ctx))
        return JS_EXCEPTION;
    arg_allocated = argc < b->arg_count ? b->arg_count : 0;
    alloca_size = sizeof(JSValue) * (arg_allocated + b->var_count + b->stack_size) +
        sizeof(JSVarRef *) * b->var_ref_count;
    if (js_check_stack_overflow(rt, alloca_size))
        return JS_ThrowStackOverflow(caller_ctx);
    if (unlikely(!b->aot_ic) && js_aot_alloc_ic(ctx, b))
        return JS_EXCEPTION;

    local_buf = alloca(alloca_size);
    f.arg_buf = (JSValue *)(uintptr_t)argv;
    sf->arg_count = argc;
    if (unlikely(arg_allocated)) {
        for(i = 0; i < argc; i++)
            local_buf[i] = js_dup(argv[i]);
        for(; i < arg_allocated; i++)
            local_buf[i] = JS_UNDEFINED;
        f.arg_buf = local_buf;
        sf->arg_count = arg_allocated;
    }
    f.local_buf = local_buf;
    f.var_buf = local_buf + arg_allocated;
    n = b->var_count;
    for(i = 0; i < n; i++)
        f.var_buf[i] = JS_UNDEFINED;
    f.stack_buf = f.var_buf + n;
    sf->var_refs = (JSVarRef **)(f.stack_buf + b->stack_size);
    n = b->var_ref_count;
    sf->var_ref_count = n;
    for(i = 0; i < n; i++)
        sf->var_refs[i] = NULL;
    sf->is_strict_mode = b->is_strict_mode;
    sf->is_constructor = false;
    sf->cur_func = unsafe_unconst(func_obj);
    sf->arg_buf = f.arg_buf;
    sf->var_buf = f.var_buf;
    sf->cur_gc_obj = NULL;
    sf->cur_pc = NULL;
    sf->cur_sp = NULL;
    sf->prev_frame = rt->current_stack_frame;
    rt->current_stack_frame = sf;

    f.sf = sf;
    f.b = b;
    f.var_refs = p->u.func.var_refs;
    f.sp = f.stack_buf;
    f.pc = b->byte_code_buf;
    f.p = p;
    f.this_obj = this_obj;
    f.new_target = JS_UNDEFINED;
    f.argc = argc;
    f.argv = argv;
    f.code = b->aot_fn(ctx, &f);
    if (unlikely(f.code != JS_AOT_DONE))
        return JS_CallInternal(ctx, JS_MKPTR(JS_TAG_UNINITIALIZED, &f), this_obj,
                               JS_UNDEFINED, argc, argv, JS_CALL_FLAG_AOT);
    if (unlikely(sf->var_ref_count != 0))
        close_var_refs(rt, sf);
    for(pval = local_buf; pval < f.sp; pval++)
        JS_FreeValue(ctx, *pval);
    rt->current_stack_frame = sf->prev_frame;
    return f.ret_val;
}

/* Calls sp[-argc - 1] with 'this' = sp[-argc - 2] if method. Removes them
   from the stack unless there is an exception. */
no_inline JSValue js_aot_call(JSContext *ctx, JSAotFrame *f, uint8_t *pc,
                              JSValue *sp, int argc, int method)
{
    JSValue *argv = sp - argc, ret;
    JSValueConst func = argv[-1], this_obj = method ? argv[-2] : JS_UNDEFINED;
    JSObject *p;
    int i;
    f->sf->cur_pc = pc;
    if (likely(JS_VALUE_GET_TAG(func) == JS_TAG_OBJECT)) {
        p = JS_VALUE_GET_OBJ(func);
        if (likely(p->class_id == JS_CLASS_BYTECODE_FUNCTION && p->u.func.function_bytecode->aot_fn)) {
            ret = js_aot_invoke(ctx, p, p->u.func.function_bytecode, func, this_obj, argc, vc(argv));
            goto called;
        }
        if (p->class_id == JS_CLASS_C_FUNCTION) {
            double a, b;
            /* Math functions with numbers */
            if (p->u.cfunc.cproto == JS_CFUNC_f_f && argc == 1 && js_arith_to_float64(argv[0], &a)) {
                ret = js_number(p->u.cfunc.c_function.f_f(a));
                goto called;
            }
            if (p->u.cfunc.cproto == JS_CFUNC_generic_magic &&
                p->u.cfunc.c_function.generic_magic == js_math_min_max && argc == 2 &&
                js_arith_to_float64(argv[0], &a) && js_arith_to_float64(argv[1], &b)) {
                ret = js_math_min_max(ctx, JS_UNDEFINED, 2, vc(argv), p->u.cfunc.magic);
                goto called;
            }
        }
    }
    ret = JS_CallInternal(ctx, func, this_obj, JS_UNDEFINED, argc, vc(argv), 0);
 called:
    if (unlikely(JS_IsException(ret))) {
        f->pc = pc;
        f->sp = sp;
        return ret;
    }
    for(i = -1 - method; i < argc; i++)
        JS_FreeValue(ctx, argv[i]);
    return ret;
}

/* for_of_next with a shortcut for arrays */
no_inline int js_aot_for_of_next(JSContext *ctx, JSAotFrame *f, uint8_t *pc,
                                 JSValue *sp, int offset)
{
    if (likely(JS_VALUE_GET_TAG(sp[offset]) == JS_TAG_OBJECT &&
               JS_VALUE_GET_TAG(sp[offset + 1]) == JS_TAG_OBJECT)) {
        JSObject *q = JS_VALUE_GET_OBJ(sp[offset]), *m = JS_VALUE_GET_OBJ(sp[offset + 1]);
        if (q->class_id == JS_CLASS_ARRAY_ITERATOR && m->class_id == JS_CLASS_C_FUNCTION &&
            m->u.cfunc.cproto == JS_CFUNC_iterator_next &&
            m->u.cfunc.c_function.iterator_next == js_array_iterator_next) {
            JSArrayIteratorData *it = q->u.array_iterator_data;
            if (it && it->kind == JS_ITERATOR_KIND_VALUE && JS_VALUE_GET_TAG(it->obj) == JS_TAG_OBJECT) {
                JSObject *a = JS_VALUE_GET_OBJ(it->obj);
                /* the length of an array is never less than count */
                if (a->class_id == JS_CLASS_ARRAY && it->idx < a->u.array.count) {
                    sp[0] = js_dup(a->u.array.u.values[it->idx++]);
                    sp[1] = JS_FALSE;
                    return 0;
                }
            }
        }
    }
    f->sf->cur_pc = pc;
    if (js_for_of_next(ctx, sp, offset)) {
        f->pc = pc;
        f->sp = sp;
        return -1;
    }
    return 0;
}

no_inline void js_aot_free(JSContext *ctx, JSValue v)
{
    js_free_value_rt(ctx->rt, v);
}

no_inline int js_aot_poll(JSContext *ctx, JSAotFrame *f, uint8_t *pc, JSValue *sp)
{
    if (__js_poll_interrupts(ctx)) {
        f->pc = pc;
        f->sp = sp;
        return -1;
    }
    return 0;
}

/* does not free v */
no_inline int js_aot_to_bool(JSContext *ctx, JSValueConst v)
{
    return JS_ToBoolFree(ctx, js_dup(v));
}

no_inline int js_aot_strict_eq(JSContext *ctx, JSValueConst a, JSValueConst b)
{
    return js_strict_eq(ctx, a, b);
}

no_inline int js_aot_is_function(JSContext *ctx, JSValueConst v)
{
    return JS_IsFunction(ctx, v);
}

JSValue js_aot_atom(JSContext *ctx, JSAtom atom)
{
    return JS_AtomToValue(ctx, atom);
}

int js_aot_fast_element(JSContext *ctx, JSObject *p, uint32_t idx, JSValue *pval)
{
    return js_get_fast_array_element(ctx, p, idx, pval);
}

/* put_array_el without the opcode. Uses prop and value */
no_inline int js_aot_put_element(JSContext *ctx, JSAotFrame *f, uint8_t *pc, JSValue *sp,
                                 JSValueConst obj, JSValue prop, JSValue value)
{
    f->sf->cur_pc = pc;
    if (unlikely(JS_SetPropertyValue(ctx, obj, prop, value, JS_PROP_THROW_STRICT) < 0)) {
        f->pc = pc;
        f->sp = sp;
        return -1;
    }
    return 0;
}

#define JS_AOT_IC_MAX_MISSES 16

static void js_aot_ic_set(JSContext *ctx, JSAotIC *ic, JSShape *sh, JSShape *nshape,
                          JSObject *holder, uint32_t idx, int class_id)
{
    JSAotIC old = *ic;
    ic->shape = js_dup_shape(sh);
    ic->nshape = nshape ? js_dup_shape(nshape) : NULL;
    ic->holder = holder;
    ic->epoch = ctx->rt->aot_epoch;
    ic->idx = idx;
    ic->class_id = class_id;
    if (old.shape != sh)
        ic->misses++;
    js_free_shape_null(ctx->rt, old.shape);
    js_free_shape_null(ctx->rt, old.nshape);
}

/* Reads a property. The caller already looked for an own property in the
   cache. Returns JS_EXCEPTION with pc and sp set */
no_inline JSValue js_aot_get_field(JSContext *ctx, JSAotFrame *f, uint8_t *pc,
                                   JSValue *sp, JSAotIC *ic, JSAtom atom,
                                   JSValueConst obj)
{
    JSValue val;
    JSObject *p, *q;
    JSProperty *pr;
    JSShapeProperty *prs;

    if (likely(JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT)) {
        p = JS_VALUE_GET_OBJ(obj);
        if (likely(ic->shape == p->shape && ic->epoch == ctx->rt->aot_epoch && ic->class_id == p->class_id)) {
            if (ic->holder)
                return js_dup(ic->holder->prop[ic->idx].u.value);
            if (ic->idx == JS_AOT_ABSENT)
                return JS_UNDEFINED;
        }
        for(q = p;;) {
            prs = find_own_property(&pr, q, atom);
            if (prs) {
                if (unlikely(prs->flags & JS_PROP_TMASK))
                    goto slow;
                if (ic->misses < JS_AOT_IC_MAX_MISSES)
                    js_aot_ic_set(ctx, ic, p->shape, NULL, q == p ? NULL : q, pr - q->prop, p->class_id);
                return js_dup(pr->u.value);
            }
            /* an array has exotic elements, not names */
            if (unlikely(q->is_exotic) &&
                (q->class_id != JS_CLASS_ARRAY || __JS_AtomIsTaggedInt(atom)))
                goto slow;
            q = q->shape->proto;
            if (!q) {
                if (ic->misses < JS_AOT_IC_MAX_MISSES)
                    js_aot_ic_set(ctx, ic, p->shape, NULL, NULL, JS_AOT_ABSENT, p->class_id);
                return JS_UNDEFINED;
            }
        }
    } else if (JS_VALUE_GET_TAG(obj) == JS_TAG_STRING && atom != JS_ATOM_length &&
               !__JS_AtomIsTaggedInt(atom)) {
        q = JS_VALUE_GET_OBJ(ctx->class_proto[JS_CLASS_STRING]);
        if (likely(ic->shape == q->shape && !ic->holder && ic->idx != JS_AOT_ABSENT))
            return js_dup(q->prop[ic->idx].u.value);
        prs = find_own_property(&pr, q, atom);
        if (prs && !(prs->flags & JS_PROP_TMASK)) {
            if (ic->misses < JS_AOT_IC_MAX_MISSES)
                js_aot_ic_set(ctx, ic, q->shape, NULL, NULL, pr - q->prop, 0);
            return js_dup(pr->u.value);
        }
    }
 slow:
    f->sf->cur_pc = pc;
    val = JS_GetPropertyInternal(ctx, obj, atom, obj, false);
    if (unlikely(JS_IsException(val))) {
        f->pc = pc;
        f->sp = sp;
    }
    return val;
}

/* adds the property that ic knows. Returns NULL if it is another case */
static inline JSProperty *js_aot_ic_add(JSContext *ctx, JSAotIC *ic, JSObject *p)
{
    JSShape *sh = p->shape, *nsh = ic->nshape;
    if (sh != ic->shape || !nsh || !p->extensible || p->class_id != JS_CLASS_OBJECT ||
        p->is_prototype || !sh->is_hashed || !nsh->is_hashed)
        return NULL;
    if (nsh->prop_size != sh->prop_size) {
        JSProperty *new_prop = js_realloc(ctx, p->prop, sizeof(p->prop[0]) * nsh->prop_size);
        if (!new_prop)
            return NULL;
        p->prop = new_prop;
    }
    p->shape = js_dup_shape(nsh);
    js_free_shape(ctx->rt, sh);
    return &p->prop[ic->idx];
}

/* ic learns the property that p got. sh: shape before, the caller has a reference */
static void js_aot_ic_learn_add(JSContext *ctx, JSAotIC *ic, JSObject *p, JSShape *sh, JSAtom atom)
{
    JSShape *nsh = p->shape;
    JSShapeProperty *prs;
    if (nsh == sh || !nsh->is_hashed || !sh->is_hashed || nsh->proto != sh->proto ||
        nsh->prop_count != sh->prop_count + 1 || nsh->deleted_prop_count || sh->deleted_prop_count)
        return;
    prs = &get_shape_prop(nsh)[nsh->prop_count - 1];
    if (prs->atom != atom || prs->flags != JS_PROP_C_W_E)
        return;
    js_aot_ic_set(ctx, ic, sh, nsh, NULL, nsh->prop_count - 1, JS_CLASS_OBJECT);
}

/* define_field: a property of an object literal or of a class. Uses value.
   Returns -1 with pc and sp set */
no_inline int js_aot_define_field(JSContext *ctx, JSAotFrame *f, uint8_t *pc,
                                  JSValue *sp, JSAotIC *ic, JSAtom atom,
                                  JSValueConst obj, JSValue value)
{
    JSObject *p = JS_VALUE_GET_OBJ(obj);
    JSProperty *pr;
    JSShape *sh = NULL;
    int ret;
    if (likely(JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT)) {
        pr = js_aot_ic_add(ctx, ic, p);
        if (likely(pr)) {
            pr->u.value = value;
            return 0;
        }
        if (ic->misses < JS_AOT_IC_MAX_MISSES && p->class_id == JS_CLASS_OBJECT)
            sh = js_dup_shape(p->shape);
    }
    f->sf->cur_pc = pc;
    ret = JS_DefinePropertyValue(ctx, obj, atom, value, JS_PROP_C_W_E | JS_PROP_THROW);
    if (sh) {
        if (ret >= 0)
            js_aot_ic_learn_add(ctx, ic, p, sh, atom);
        js_free_shape(ctx->rt, sh);
    }
    if (unlikely(ret < 0)) {
        f->pc = pc;
        f->sp = sp;
        return -1;
    }
    return 0;
}

/* put_field when the own property is not in the cache. Uses value */
no_inline int js_aot_put_field(JSContext *ctx, JSAotFrame *f, uint8_t *pc,
                               JSValue *sp, JSAotIC *ic, JSAtom atom,
                               JSValueConst obj, JSValue value)
{
    JSObject *p, *q;
    JSProperty *pr;
    JSShapeProperty *prs;
    JSShape *sh = NULL;
    int ret;

    if (likely(JS_VALUE_GET_TAG(obj) == JS_TAG_OBJECT)) {
        p = JS_VALUE_GET_OBJ(obj);
        if (ic->epoch == ctx->rt->aot_epoch && (pr = js_aot_ic_add(ctx, ic, p))) {
            pr->u.value = value;
            return 0;
        }
        prs = find_own_property(&pr, p, atom);
        if (prs) {
            if ((prs->flags & (JS_PROP_TMASK | JS_PROP_WRITABLE | JS_PROP_LENGTH)) == JS_PROP_WRITABLE) {
                if (ic->misses < JS_AOT_IC_MAX_MISSES)
                    js_aot_ic_set(ctx, ic, p->shape, NULL, NULL, pr - p->prop, 0);
                set_value(ctx, &pr->u.value, value);
                return 0;
            }
        } else if (p->class_id == JS_CLASS_OBJECT && ic->misses < JS_AOT_IC_MAX_MISSES) {
            /* a new property: it can be in the cache if no prototype has a
               setter or a read-only property with the same name */
            for(q = p->shape->proto; q; q = q->shape->proto)
                if (q->is_exotic || find_own_property(&pr, q, atom))
                    break;
            if (!q)
                sh = js_dup_shape(p->shape);
        }
    }
    f->sf->cur_pc = pc;
    ret = JS_SetPropertyInternal2(ctx, obj, atom, value, obj, JS_PROP_THROW_STRICT);
    if (sh) {
        if (ret >= 0)
            js_aot_ic_learn_add(ctx, ic, JS_VALUE_GET_OBJ(obj), sh, atom);
        js_free_shape(ctx->rt, sh);
    }
    if (unlikely(ret < 0)) {
        f->pc = pc;
        f->sp = sp;
        return -1;
    }
    return 0;
}

/* Reads a global variable. shape: global_var_obj, nshape: global_obj or
   NULL if the variable is in global_var_obj */
no_inline JSValue js_aot_get_var(JSContext *ctx, JSAotFrame *f, uint8_t *pc,
                                 JSValue *sp, JSAotIC *ic, JSAtom atom, int throw_ref_error)
{
    JSObject *p = JS_VALUE_GET_OBJ(ctx->global_var_obj);
    JSObject *g = JS_VALUE_GET_OBJ(ctx->global_obj);
    JSProperty *pr;
    JSShapeProperty *prs;
    JSValue val;

    if (ic->misses < JS_AOT_IC_MAX_MISSES) {
        prs = find_own_property(&pr, p, atom);
        if (prs) {
            if (!(prs->flags & JS_PROP_TMASK))
                js_aot_ic_set(ctx, ic, p->shape, NULL, NULL, pr - p->prop, 0);
        } else {
            prs = find_own_property(&pr, g, atom);
            if (prs && !(prs->flags & JS_PROP_TMASK))
                js_aot_ic_set(ctx, ic, p->shape, g->shape, NULL, pr - g->prop, 0);
        }
    }
    f->sf->cur_pc = pc;
    val = JS_GetGlobalVar(ctx, atom, throw_ref_error);
    if (unlikely(JS_IsException(val))) {
        f->pc = pc;
        f->sp = sp;
    }
    return val;
}

#ifdef W2N_AOT_GEN
#include "aot_gen.inc"
#endif
