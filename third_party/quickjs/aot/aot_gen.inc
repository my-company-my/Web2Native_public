/* Web2Native AOT: C code generator. Part of quickjs.c (only in w2n, not in the apps).

   The JS stack is C variables t0, t1... A slot can also be 'borrowed': it is a
   constant or a local variable that nobody changed yet, so no reference count
   is necessary. In that case the C variable is JS_UNDEFINED.
   Local variables that no closure uses are C variables too (l0, a0...).
   The types of the values are followed through the function to remove checks.
   When the function stops (exception, return, yield), everything goes back to the
   frame of the interpreter, and JS_CallInternal() continues as usual. */

/* possible types of a value */
enum { TY_INT = 1, TY_FLT = 2, TY_BOOL = 4, TY_NUL = 8 /* null or undefined */, TY_UNI = 16, TY_REF = 32 /* the rest */,
       TY_NUM = TY_INT | TY_FLT, TY_VAL = 63 - TY_UNI, TY_ALL = 63 };
enum { AK_OWN, AK_LOC, AK_ARG, AK_CST, AK_NULL /* constant null or undefined */ };

/* functions with a loop and more bytecode than this are also small */
#define JS_AOT_FAST_MAX 2000
/* a function with less bytecode is probably called from the loop of another one */
#define JS_AOT_TINY_MAX 64
/* C compilers need too much time (or crash) with bigger functions: they are interpreted */
#define JS_AOT_MAX 25000

enum { AT_NONE, AT_STR, AT_GLOBAL, AT_FUNCTION, AT_EVAL, AT_TIMER };
typedef struct {
    uint8_t kind;
    uint8_t ty;
    uint8_t tag; /* AT_x: to find JavaScript that compiles text */
    bool stale; /* small: borrowed, and s[k] does not have a value yet */
    int idx;
    char txt[40];
} AotSlot;

typedef struct {
    JSContext *ctx;
    const JSAotOptions *opt;
    JSFunctionBytecode *b;
    DynBuf o;
    AotSlot *sl;
    int d; /* current depth */
    int n_ic;
    uint8_t *lv, *av; /* 1: C variable, 2: used */
    uint8_t *xu; /* used exits */
    uint8_t *lt, *at; /* types of lv and av */
    uint8_t *st; /* types at every label: st_size bytes at sti[pos] */
    int *sti;
    int st_size;
    bool dead, dry, changed;
    bool is_small; /* the stack and the variables stay in memory: less machine code */
} AotGen;

typedef struct {
    const JSAotOptions *o;
    int *pos; /* pairs: position and length in the source */
    int pos_size;
    int *ics;
    int count, size;
    bool error;
} AotAll;

#define P(...) do { if (!g->dry) dbuf_printf(&g->o, __VA_ARGS__); } while (0)

static const char *aot_txt(AotGen *g, int k, char *buf)
{
    AotSlot *s = &g->sl[k];
    switch(s->kind) {
    case AK_OWN: snprintf(buf, 40, "t%d", k); break;
    case AK_LOC: snprintf(buf, 40, "l%d", s->idx); break;
    case AK_ARG: snprintf(buf, 40, "a%d", s->idx); break;
    default: snprintf(buf, 40, "%s", s->txt); break;
    }
    return buf;
}
static int aot_ty(AotGen *g, int k)
{
    AotSlot *s = &g->sl[k];
    return s->kind == AK_LOC ? g->lt[s->idx] : s->kind == AK_ARG ? g->at[s->idx] : s->ty;
}
static bool aot_own(AotGen *g, int k) { return g->sl[k].kind == AK_OWN && (g->sl[k].ty & TY_REF); }
/* the slot k is the C variable, with these types */
static void aot_def(AotGen *g, int k, int ty) { g->sl[k].kind = AK_OWN; g->sl[k].ty = ty; g->sl[k].tag = 0; g->sl[k].stale = false; }
/* tells the C compiler what is known about the operand */
static void aot_assume(AotGen *g, int k)
{
    char x[40];
    int ty = aot_ty(g, k);
    const char *m = ty == TY_INT ? "AI" : ty == TY_FLT ? "AF" : ty == TY_NUM ? "AN" : ty == TY_BOOL ? "AB" :
        !(ty & TY_REF) ? "AR" : NULL;
    if (m && g->sl[k].kind != AK_CST && g->sl[k].kind != AK_NULL)
        P("%s(%s)", m, aot_txt(g, k, x));
}
/* joins the current types with the ones of the label pos */
static void aot_merge(AotGen *g, int pos)
{
    uint8_t *q = g->st + (size_t)g->sti[pos] * g->st_size;
    JSFunctionBytecode *b = g->b;
    int i, k, v;
#define J(e) do { v = (e); if ((*q | v) != *q) { *q |= v; g->changed = true; } q++; } while (0)
    for(i = 0; i < b->arg_count; i++)
        J(g->at[i]);
    for(i = 0; i < b->var_count; i++)
        J(g->lt[i]);
    for(k = 0; k < g->d; k++)
        J(aot_ty(g, k));
#undef J
}

/* the function compiles text when it runs. It needs the parser */
static void aot_dynamic(AotGen *g, int pos, const char *what)
{
    char file[ATOM_GET_STR_BUF_SIZE];
    int line, col = 0;
    if (g->dry || !g->opt->dynamic)
        return;
    line = find_line_num(g->ctx, g->b, pos, &col);
    g->opt->dynamic(g->opt->opaque, what, JS_AtomGetStr(g->ctx, file, sizeof(file), g->b->filename), line, col);
}
static int aot_global_tag(JSContext *ctx, JSAtom atom)
{
    static const struct { const char *name; uint8_t tag; } t[] = {
        { "eval", AT_EVAL }, { "Function", AT_FUNCTION }, { "setTimeout", AT_TIMER }, { "setInterval", AT_TIMER },
        { "window", AT_GLOBAL }, { "globalThis", AT_GLOBAL }, { "self", AT_GLOBAL },
    };
    char buf[ATOM_GET_STR_BUF_SIZE];
    int i;
    JS_AtomGetStr(ctx, buf, sizeof(buf), atom);
    for(i = 0; i < countof(t); i++)
        if (!strcmp(buf, t[i].name))
            return t[i].tag;
    return AT_NONE;
}
/* func is a slot, and its arguments start at arg */
static void aot_check_call(AotGen *g, int pos, int func, int arg, int argc)
{
    int tag = g->sl[func].tag;
    if (tag == AT_FUNCTION)
        aot_dynamic(g, pos, "Function");
    else if (tag == AT_EVAL)
        aot_dynamic(g, pos, "eval");
    else if (tag == AT_TIMER && argc > 0 && g->sl[arg].tag == AT_STR)
        aot_dynamic(g, pos, "setTimeout / setInterval");
}

/* prints an expression that gives a new reference and empties the slot */
static void aot_take(AotGen *g, int k)
{
    char x[40];
    int kd = g->sl[k].kind;
    aot_txt(g, k, x);
    P((kd == AK_LOC || kd == AK_ARG) && (aot_ty(g, k) & TY_REF) ? "DUP(%s)" : "%s", x);
}
static void aot_mat(AotGen *g, int k)
{
    if (g->sl[k].kind == AK_OWN)
        return;
    P("t%d=", k); aot_take(g, k); P(";");
    aot_def(g, k, aot_ty(g, k));
}
static void aot_mat_all(AotGen *g, int n)
{
    int k;
    for(k = 0; k < n; k++)
        aot_mat(g, k);
}
static void aot_borrow(AotGen *g, int k, int kind, int idx, const char *txt)
{
    g->sl[k].kind = kind;
    g->sl[k].idx = idx;
    if (txt)
        snprintf(g->sl[k].txt, sizeof(g->sl[k].txt), "%s", txt);
    g->sl[k].stale = true;
    g->sl[k].tag = 0;
    if (!g->is_small)
        P("t%d=UND;", k);
}
static void aot_push_cst(AotGen *g, int kind, const char *fmt, ...)
{
    char buf[40];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    aot_borrow(g, g->d, kind, 0, buf);
    g->sl[g->d++].ty = kind == AK_NULL ? TY_NUL : buf[0] == 'I' ? TY_INT : buf[0] == 'D' ? TY_FLT : buf[0] == 'B' ? TY_BOOL : TY_UNI;
}
/* exit with k values in the C stack. It can print: call it before the start of a conditional statement */
static int aot_x(AotGen *g, int k)
{
    int i;
    g->xu[k] = 1;
    for(i = 0; i < k && g->is_small; i++)
        if (g->sl[i].kind != AK_OWN && g->sl[i].stale) {
            P("t%d=UND;", i);
            g->sl[i].stale = false;
        }
    return k;
}

static void aot_perm(AotGen *g, int n, int m, const uint8_t *map)
{
    AotSlot old[8];
    uint8_t used[8] = { 0 };
    int base = g->d - n, i, j;
    memcpy(old, g->sl + base, n * sizeof(old[0]));
    P("{");
    for(i = 0; i < n; i++)
        if (old[i].kind == AK_OWN)
            P("JSValue x%d=t%d;", i, base + i);
    for(j = 0; j < m; j++) {
        i = map[j];
        g->sl[base + j] = old[i];
        if (old[i].kind == AK_OWN)
            P(used[i] && (old[i].ty & TY_REF) ? "t%d=DUP(x%d);" : "t%d=x%d;", base + j, i);
        else if (g->is_small)
            g->sl[base + j].stale = true;
        else
            P("t%d=UND;", base + j);
        used[i] = 1;
    }
    for(i = 0; i < n; i++)
        if (old[i].kind == AK_OWN && !used[i] && (old[i].ty & TY_REF))
            P("FREE(x%d);", i);
    P("}");
    g->d = base + m;
}

/* local variables. arg: 0 or 1 */
static bool aot_is_var(AotGen *g, int i, int arg) { return (arg ? g->av : g->lv)[i] != 0; }

static void aot_get(AotGen *g, int i, int arg)
{
    if (aot_is_var(g, i, arg)) {
        aot_borrow(g, g->d, arg ? AK_ARG : AK_LOC, i, NULL);
    } else {
        P("t%d=DUP(%cb[%d]);", g->d, arg ? 'a' : 'v', i);
        aot_def(g, g->d, TY_ALL);
    }
    g->d++;
}
/* nobody can have the variable borrowed when it changes */
static void aot_unborrow(AotGen *g, int i, int arg, int n)
{
    int k;
    for(k = 0; k < n; k++)
        if (g->sl[k].kind == (arg ? AK_ARG : AK_LOC) && g->sl[k].idx == i)
            aot_mat(g, k);
}
static void aot_set(AotGen *g, int i, int arg, bool keep)
{
    int k = g->d - 1;
    char c = arg ? 'a' : 'l';
    if (aot_is_var(g, i, arg)) {
        aot_unborrow(g, i, arg, k);
        if (g->sl[k].kind == (arg ? AK_ARG : AK_LOC) && g->sl[k].idx == i) {
            /* x = x */
        } else {
            bool own = aot_own(g, k);
            uint8_t *lt = &(arg ? g->at : g->lt)[i];
            int ty = aot_ty(g, k);
            P(*lt & TY_REF ? "SETL(%c%d," : "SETN(%c%d,", c, i); aot_take(g, k); P(")");
            *lt = ty;
            if (keep && own)
                aot_borrow(g, k, arg ? AK_ARG : AK_LOC, i, NULL);
        }
    } else {
        if (keep)
            aot_mat(g, k);
        P("SETV(&%cb[%d],", arg ? 'a' : 'v', i);
        if (keep)
            P("DUP(t%d)", k);
        else
            aot_take(g, k);
        P(")");
    }
    if (!keep)
        g->d--;
}
static void aot_set_ref(AotGen *g, int i, bool keep)
{
    int k = g->d - 1;
    if (keep)
        aot_mat(g, k);
    P("SETV(vr[%d]->pvalue,", i);
    if (keep)
        P("DUP(t%d)", k);
    else
        aot_take(g, k);
    P(")");
    if (!keep)
        g->d--;
}
/* puts the slots from k in the memory stack */
static void aot_spill(AotGen *g, int k)
{
    for(; k < g->d; k++) {
        P("s[%d]=", k); aot_take(g, k); P(";");
    }
}
/* opcode without a fast path */
static void aot_step(AotGen *g, int pos, int n_pop, int n_push)
{
    int base = g->d - n_pop, k;
    aot_spill(g, base);
    P("STEP(%d,%d,X%d)", pos, g->d, aot_x(g, base));
    for(k = 0; k < n_push; k++) {
        P("t%d=s[%d];", base + k, base + k);
        aot_def(g, base + k, TY_ALL);
    }
    g->d = base + n_push;
}
static void aot_return(AotGen *g)
{
    P("f->ret_val="); aot_take(g, g->d - 1); P(";");
    g->d--;
    aot_mat_all(g, g->d);
    P("rc=JS_AOT_DONE;f->sp=s+%d;goto X%d;", g->d, aot_x(g, g->d));
}
static void aot_suspend(AotGen *g, int pos, int ret)
{
    aot_mat_all(g, g->d);
    P(ret < 0 ? "f->ret_val=UND;" : "f->ret_val=INT(%d);", ret);
    P("rc=JS_AOT_GENERATOR;f->pc=bc+%d;f->sp=s+%d;goto X%d;", pos, g->d, aot_x(g, g->d));
}

static int aot_op_len(const uint8_t *bc, int pos) { return short_opcode_info(bc[pos]).size; }

/* target of a jump or -1 */
static int aot_target(const uint8_t *bc, int pos)
{
    switch(bc[pos]) {
    case OP_goto: case OP_if_true: case OP_if_false: case OP_gosub: case OP_catch:
        return pos + 1 + (int32_t)get_u32(bc + pos + 1);
    case OP_goto16:
        return pos + 1 + (int16_t)get_u16(bc + pos + 1);
    case OP_goto8: case OP_if_true8: case OP_if_false8:
        return pos + 1 + (int8_t)bc[pos + 1];
    default:
        return -1;
    }
}

/* depth of the stack at every opcode (0xffff: never executed), like
   compute_stack_size(). Returns false if the function can not be compiled. */
static bool aot_levels(JSFunctionBytecode *b, uint16_t *lev, int32_t *ctab, int *stk)
{
    const uint8_t *bc = b->byte_code_buf;
    int n = 0, pos, op, len, cpos, np, next, t, i, level, clevel;
    const JSOpCode *oi;
    for(i = 0; i < b->byte_code_len; i++)
        lev[i] = 0xffff;
#define VISIT(p_, l_, c_) do { int pp = (p_); if (pp < 0 || pp >= b->byte_code_len) return false; \
        if (lev[pp] == 0xffff) { lev[pp] = (l_); ctab[pp] = (c_); stk[n++] = pp; } \
        else if (lev[pp] != (l_)) return false; } while (0)
    VISIT(0, 0, -1);
    while (n > 0) {
        pos = stk[--n];
        len = lev[pos];
        cpos = ctab[pos];
        op = bc[pos];
        if (op == 0 || op >= OP_COUNT)
            return false;
        oi = &short_opcode_info(op);
        next = pos + oi->size;
        np = oi->n_pop;
        if (oi->fmt == OP_FMT_npop || oi->fmt == OP_FMT_npop_u16)
            np += get_u16(bc + pos + 1);
        else if (oi->fmt == OP_FMT_npopx)
            np += op - OP_call0;
        if (len < np)
            return false;
        len += oi->n_push - np;
        t = aot_target(bc, pos);
        switch(op) {
        case OP_with_get_var: case OP_with_put_var: case OP_with_delete_var:
        case OP_with_make_ref: case OP_with_get_ref: case OP_with_get_ref_undef:
        case OP_eval: case OP_apply_eval:
            return false;
        case OP_tail_call: case OP_tail_call_method: case OP_return: case OP_return_undef:
        case OP_return_async: case OP_throw: case OP_throw_error: case OP_ret:
            continue;
        case OP_goto: case OP_goto8: case OP_goto16:
            VISIT(t, len, cpos);
            continue;
        case OP_if_true: case OP_if_false: case OP_if_true8: case OP_if_false8:
            VISIT(t, len, cpos);
            break;
        case OP_gosub:
            VISIT(t, len + 1, cpos);
            break;
        case OP_catch:
            VISIT(t, len, cpos);
            cpos = pos;
            break;
        case OP_for_of_start: case OP_for_await_of_start:
            cpos = pos;
            break;
        case OP_drop:
            clevel = len;
            goto check_catch;
        case OP_nip: case OP_nip1:
            clevel = len - 1;
            goto check_catch;
        case OP_iterator_close:
            clevel = len + 2;
        check_catch:
            if (cpos >= 0) {
                level = lev[cpos] + (bc[cpos] != OP_catch);
                if (clevel == level)
                    cpos = ctab[cpos];
            }
            break;
        case OP_nip_catch:
            if (cpos < 0)
                return false;
            len = lev[cpos] + (bc[cpos] != OP_catch) + 1;
            cpos = ctab[cpos];
            break;
        }
        VISIT(next, len, cpos);
    }
#undef VISIT
    return true;
}

static void aot_bin(AotGen *g, int pos, const char *mac, const char *arg0, int ty)
{
    char x[40], y[40];
    int d = g->d, a = d - 2, c = d - 1;
    aot_assume(g, a);
    aot_assume(g, c);
    P("%s(%st%d,%s,%d,%s,%d,%d,%d,X%d)", mac, arg0, a, aot_txt(g, a, x), aot_own(g, a),
      aot_txt(g, c, y), aot_own(g, c), pos, d, aot_x(g, a));
    aot_def(g, a, ty);
    g->d--;
}
/* types of the result of + - * (op: 0 1 1), / % (2) and of the operators on integers (3) */
static int aot_arith_ty(AotGen *g, int x, int y, int op)
{
    if (op == 3)
        return x == TY_INT && y == TY_INT ? TY_INT : TY_INT | TY_REF;
    if ((x | y) & ~TY_NUM)
        return TY_NUM | (((x | y) & TY_REF) ? TY_REF : 0);
    return op < 2 && (x == TY_FLT || y == TY_FLT) ? TY_FLT : TY_NUM;
}
static int aot_ty2(AotGen *g, int op) { return aot_arith_ty(g, aot_ty(g, g->d - 2), aot_ty(g, g->d - 1), op); }
static void aot_un(AotGen *g, int pos, const char *mac, const char *tail, int op)
{
    char x[40];
    int a = g->d - 1, ty = aot_ty(g, a);
    ty = aot_arith_ty(g, ty, ty, op);
    aot_assume(g, a);
    P("%s(t%d,%s,%d,%d,%d,X%d%s)", mac, a, aot_txt(g, a, x), aot_own(g, a), pos, g->d, aot_x(g, a), tail);
    aot_def(g, a, ty);
}
static void aot_field(AotGen *g, int pos, int next, const char *mac, bool len, bool keep)
{
    char x[40], at[40];
    int a = g->d - 1, tag = g->sl[a].tag;
    snprintf(at, sizeof(at), len ? "JS_ATOM_length" : "ATOM(%d)", pos);
    P("%s(t%d,%s,%d,%d,%s,%d,%d,%d,X%d)", mac, a + keep, aot_txt(g, a, x), aot_own(g, a), g->n_ic++, at, pos, next, g->d, aot_x(g, a));
    aot_def(g, a + keep, TY_VAL);
    if (tag == AT_GLOBAL && !len)
        g->sl[a + keep].tag = aot_global_tag(g->ctx, get_u32(g->b->byte_code_buf + pos + 1));
    g->d += keep;
}
/* condition of the slot k as an int expression */
static void aot_test(AotGen *g, int k, const char *expr)
{
    char x[40];
    aot_assume(g, k);
    aot_txt(g, k, x);
    P("{int c_=");
    P(expr, x, x, x, x);
    P(";");
    if (aot_own(g, k))
        P("FREE(%s);", x);
}
static void aot_check_uninit(AotGen *g, int pos, const char *v, int i, bool var, const char *neg)
{
    aot_x(g, g->d);
    P("if(unlikely(%sJS_IsUninitialized(%s))){", neg, v);
    if (var)
        P("vb[%d]=%s;", i, v);
    P("STEP(%d,%d,X%d)}", pos, g->d, aot_x(g, g->d));
}

/* compiles the opcode at pos */
static void aot_op(AotGen *g, int pos, const uint16_t *lev, const int32_t *ctab)
{
    const uint8_t *bc = g->b->byte_code_buf, *a = bc + pos + 1;
    int op = bc[pos], next = pos + aot_op_len(bc, pos), d = g->d, i, k, n, t = aot_target(bc, pos);
    const JSOpCode *oi = &short_opcode_info(op);
    char x[40], y[40], z[40];

    if (op == OP_call_constructor)
        aot_check_call(g, pos, d - get_u16(a) - 2, d - get_u16(a), get_u16(a));
    switch(op) {
    case OP_nop: break;
    case OP_push_i32: aot_push_cst(g, AK_CST, "INT(%d)", (int32_t)get_u32(a)); break;
    case OP_push_i8: aot_push_cst(g, AK_CST, "INT(%d)", (int8_t)*a); break;
    case OP_push_i16: aot_push_cst(g, AK_CST, "INT(%d)", (int16_t)get_u16(a)); break;
    case OP_push_minus1: case OP_push_0: case OP_push_1: case OP_push_2: case OP_push_3:
    case OP_push_4: case OP_push_5: case OP_push_6: case OP_push_7:
        aot_push_cst(g, AK_CST, "INT(%d)", op - OP_push_0); break;
    case OP_push_const: case OP_push_const8:
        i = op == OP_push_const ? get_u32(a) : *a;
        {
            JSValue v = g->b->cpool[i];
            if (JS_TAG_IS_FLOAT64(JS_VALUE_GET_TAG(v)) && isfinite(JS_VALUE_GET_FLOAT64(v))) {
                aot_push_cst(g, AK_CST, "DBL(%a)", JS_VALUE_GET_FLOAT64(v));
            } else {
                P("t%d=DUP(b->cpool[%d]);", d, i);
                aot_def(g, g->d++, TY_VAL);
                if (JS_VALUE_GET_TAG(v) == JS_TAG_STRING)
                    g->sl[d].tag = AT_STR;
            }
        }
        break;
    case OP_push_atom_value:
        P("t%d=js_aot_atom(ctx,ATOM(%d));", d, pos);
        aot_def(g, g->d++, TY_REF);
        g->sl[d].tag = AT_STR;
        break;
    case OP_undefined: aot_push_cst(g, AK_NULL, "UND"); break;
    case OP_null: aot_push_cst(g, AK_NULL, "NUL"); break;
    case OP_push_false: aot_push_cst(g, AK_CST, "BOOL_(0)"); break;
    case OP_push_true: aot_push_cst(g, AK_CST, "BOOL_(1)"); break;
    case OP_push_this:
        P("if(likely(%sTAG(f->this_obj)==JS_TAG_OBJECT))t%d=DUP(f->this_obj);else{STEP(%d,%d,X%d)t%d=s[%d];}",
          g->b->is_strict_mode ? "1||" : "", d, pos, d, aot_x(g, d), d, d);
        aot_def(g, g->d++, TY_VAL);
        break;

    case OP_drop: aot_perm(g, 1, 0, NULL); break;
    case OP_nip: aot_perm(g, 2, 1, (const uint8_t[]){1}); break;
    case OP_nip1: aot_perm(g, 3, 2, (const uint8_t[]){1,2}); break;
    case OP_dup: aot_perm(g, 1, 2, (const uint8_t[]){0,0}); break;
    case OP_dup1: aot_perm(g, 2, 3, (const uint8_t[]){0,0,1}); break;
    case OP_dup2: aot_perm(g, 2, 4, (const uint8_t[]){0,1,0,1}); break;
    case OP_dup3: aot_perm(g, 3, 6, (const uint8_t[]){0,1,2,0,1,2}); break;
    case OP_insert2: aot_perm(g, 2, 3, (const uint8_t[]){1,0,1}); break;
    case OP_insert3: aot_perm(g, 3, 4, (const uint8_t[]){2,0,1,2}); break;
    case OP_insert4: aot_perm(g, 4, 5, (const uint8_t[]){3,0,1,2,3}); break;
    case OP_perm3: aot_perm(g, 3, 3, (const uint8_t[]){1,0,2}); break;
    case OP_perm4: aot_perm(g, 4, 4, (const uint8_t[]){2,0,1,3}); break;
    case OP_perm5: aot_perm(g, 5, 5, (const uint8_t[]){3,0,1,2,4}); break;
    case OP_rot3l: aot_perm(g, 3, 3, (const uint8_t[]){1,2,0}); break;
    case OP_rot3r: aot_perm(g, 3, 3, (const uint8_t[]){2,0,1}); break;
    case OP_rot4l: aot_perm(g, 4, 4, (const uint8_t[]){1,2,3,0}); break;
    case OP_rot5l: aot_perm(g, 5, 5, (const uint8_t[]){1,2,3,4,0}); break;
    case OP_swap: aot_perm(g, 2, 2, (const uint8_t[]){1,0}); break;
    case OP_swap2: aot_perm(g, 4, 4, (const uint8_t[]){2,3,0,1}); break;

    case OP_get_loc: aot_get(g, get_u16(a), 0); break;
    case OP_get_loc8: aot_get(g, *a, 0); break;
    case OP_get_loc0: case OP_get_loc1: case OP_get_loc2: case OP_get_loc3: aot_get(g, op - OP_get_loc0, 0); break;
    case OP_get_loc0_loc1: aot_get(g, 0, 0); aot_get(g, 1, 0); break;
    case OP_put_loc: aot_set(g, get_u16(a), 0, false); break;
    case OP_put_loc8: aot_set(g, *a, 0, false); break;
    case OP_put_loc0: case OP_put_loc1: case OP_put_loc2: case OP_put_loc3: aot_set(g, op - OP_put_loc0, 0, false); break;
    case OP_set_loc: aot_set(g, get_u16(a), 0, true); break;
    case OP_set_loc8: aot_set(g, *a, 0, true); break;
    case OP_set_loc0: case OP_set_loc1: case OP_set_loc2: case OP_set_loc3: aot_set(g, op - OP_set_loc0, 0, true); break;
    case OP_get_arg: aot_get(g, get_u16(a), 1); break;
    case OP_get_arg0: case OP_get_arg1: case OP_get_arg2: case OP_get_arg3: aot_get(g, op - OP_get_arg0, 1); break;
    case OP_put_arg: aot_set(g, get_u16(a), 1, false); break;
    case OP_put_arg0: case OP_put_arg1: case OP_put_arg2: case OP_put_arg3: aot_set(g, op - OP_put_arg0, 1, false); break;
    case OP_set_arg: aot_set(g, get_u16(a), 1, true); break;
    case OP_set_arg0: case OP_set_arg1: case OP_set_arg2: case OP_set_arg3: aot_set(g, op - OP_set_arg0, 1, true); break;
    case OP_set_loc_uninitialized:
        i = get_u16(a);
        aot_push_cst(g, AK_CST, "UNI");
        aot_set(g, i, 0, false);
        break;
    case OP_get_loc_check: case OP_put_loc_check: case OP_put_loc_check_init:
        i = get_u16(a);
        {
            bool var = aot_is_var(g, i, 0), get = op == OP_get_loc_check;
            snprintf(x, sizeof(x), var ? "l%d" : "vb[%d]", i);
            if (!var || op == OP_put_loc_check_init || (g->lt[i] & TY_UNI)) {
                if (!get)  /* the slow path reads the value: it stays in the C stack */
                    aot_mat(g, d - 1);
                aot_check_uninit(g, pos, x, i, var, op == OP_put_loc_check_init ? "!" : "");
                if (var && op != OP_put_loc_check_init)
                    g->lt[i] &= ~TY_UNI;
            }
            if (get)
                aot_get(g, i, 0);
            else
                aot_set(g, i, 0, false);
        }
        break;
    case OP_get_var_ref_check: case OP_put_var_ref_check: case OP_put_var_ref_check_init:
        i = get_u16(a);
        snprintf(x, sizeof(x), "*vr[%d]->pvalue", i);
        if (op != OP_get_var_ref_check)
            aot_mat(g, d - 1);
        aot_check_uninit(g, pos, x, i, false, op == OP_put_var_ref_check_init ? "!" : "");
        if (op == OP_get_var_ref_check)
            goto get_ref;
        aot_set_ref(g, i, false);
        break;
    case OP_get_var_ref: i = get_u16(a); goto get_ref;
    case OP_get_var_ref0: case OP_get_var_ref1: case OP_get_var_ref2: case OP_get_var_ref3:
        i = op - OP_get_var_ref0;
    get_ref:
        P("t%d=DUP(*vr[%d]->pvalue);", d, i);
        aot_def(g, g->d++, op == OP_get_var_ref_check ? TY_VAL : TY_ALL);
        break;
    case OP_put_var_ref: aot_set_ref(g, get_u16(a), false); break;
    case OP_put_var_ref0: case OP_put_var_ref1: case OP_put_var_ref2: case OP_put_var_ref3: aot_set_ref(g, op - OP_put_var_ref0, false); break;
    case OP_set_var_ref: aot_set_ref(g, get_u16(a), true); break;
    case OP_set_var_ref0: case OP_set_var_ref1: case OP_set_var_ref2: case OP_set_var_ref3: aot_set_ref(g, op - OP_set_var_ref0, true); break;

    case OP_get_var: case OP_get_var_undef:
        P("GETVAR(t%d,%d,%d,%d,X%d,%d)", d, g->n_ic++, pos, d, aot_x(g, d), op - OP_get_var_undef);
        aot_def(g, g->d++, TY_VAL);
        g->sl[d].tag = aot_global_tag(g->ctx, get_u32(a));
        break;
    case OP_get_field: aot_field(g, pos, next, "GETFIELD", false, false); break;
    case OP_get_field2: aot_field(g, pos, next, "GETFIELD2", false, true); break;
    case OP_get_length: aot_field(g, pos, next, "GETLENGTH", true, false); break;
    case OP_put_field:
        P("PUTFIELD(%s,%d,%s,%d,%d,%d,%d,%d,X%d)", aot_txt(g, d - 2, x), aot_own(g, d - 2), aot_txt(g, d - 1, y), aot_own(g, d - 1),
          g->n_ic++, pos, next, d, aot_x(g, d - 2));
        g->d -= 2;
        break;
    case OP_define_field:
        P("DEFFIELD(%s,%d,%s,%d,%d,%d,%d,%d,X%d)", aot_txt(g, d - 2, x), aot_own(g, d - 2), aot_txt(g, d - 1, y), aot_own(g, d - 1),
          g->n_ic++, pos, next, d, aot_x(g, d - 2));
        g->d--;
        break;
    case OP_get_array_el: aot_bin(g, pos, "GETELEM", "", TY_VAL); break;
    case OP_get_array_el2:
        aot_assume(g, d - 1);
        P("GETELEM2(t%d,t%d,%s,%d,%s,%d,%d,%d,X%d)", d - 2, d - 1, aot_txt(g, d - 2, x), aot_own(g, d - 2),
          aot_txt(g, d - 1, y), aot_own(g, d - 1), pos, d, aot_x(g, d - 2));
        aot_def(g, d - 2, TY_VAL);
        aot_def(g, d - 1, TY_VAL);
        break;
    case OP_put_array_el:
        aot_assume(g, d - 2);
        P("PUTELEM(%s,%d,%s,%d,%s,%d,%d,%d,X%d)", aot_txt(g, d - 3, x), aot_own(g, d - 3), aot_txt(g, d - 2, y), aot_own(g, d - 2),
          aot_txt(g, d - 1, z), aot_own(g, d - 1), pos, d, aot_x(g, d - 3));
        g->d -= 3;
        break;

    case OP_add:
        i = g->sl[d - 2].tag == AT_STR || g->sl[d - 1].tag == AT_STR;
        aot_bin(g, pos, "ADD", "", aot_ty2(g, 0));
        if (i)
            g->sl[d - 2].tag = AT_STR;
        break;
    case OP_sub: aot_bin(g, pos, "SUB", "", aot_ty2(g, 1)); break;
    case OP_mul: aot_bin(g, pos, "MUL", "", aot_ty2(g, 1)); break;
    case OP_div: aot_bin(g, pos, "DIV", "", aot_ty2(g, 2)); break;
    case OP_mod: aot_bin(g, pos, "MOD", "", aot_ty2(g, 2)); break;
    case OP_shl: aot_bin(g, pos, "SHL", "", aot_ty2(g, 3)); break;
    case OP_sar: aot_bin(g, pos, "SAR", "", aot_ty2(g, 3)); break;
    case OP_shr: aot_bin(g, pos, "SHR", "", TY_NUM); break;
    case OP_and: aot_bin(g, pos, "AND", "", aot_ty2(g, 3)); break;
    case OP_or: aot_bin(g, pos, "OR", "", aot_ty2(g, 3)); break;
    case OP_xor: aot_bin(g, pos, "XOR", "", aot_ty2(g, 3)); break;
    case OP_lt: aot_bin(g, pos, "CMP", "<,", TY_BOOL); break;
    case OP_lte: aot_bin(g, pos, "CMP", "<=,", TY_BOOL); break;
    case OP_gt: aot_bin(g, pos, "CMP", ">,", TY_BOOL); break;
    case OP_gte: aot_bin(g, pos, "CMP", ">=,", TY_BOOL); break;
    case OP_eq: case OP_neq:
        if (g->sl[d - 1].kind == AK_NULL) {
            P("EQNULL(%d,t%d,%s,%d)", op == OP_neq, d - 2, aot_txt(g, d - 2, x), aot_own(g, d - 2));
            aot_def(g, d - 2, TY_BOOL);
            g->d--;
        } else {
            aot_bin(g, pos, "EQ", op == OP_neq ? "1," : "0,", TY_BOOL);
        }
        break;
    case OP_strict_eq: case OP_strict_neq:
        aot_assume(g, d - 2);
        aot_assume(g, d - 1);
        P("STRICTEQ(%d,t%d,%s,%d,%s,%d)", op == OP_strict_neq, d - 2, aot_txt(g, d - 2, x), aot_own(g, d - 2),
          aot_txt(g, d - 1, y), aot_own(g, d - 1));
        aot_def(g, d - 2, TY_BOOL);
        g->d--;
        break;
    case OP_inc: aot_un(g, pos, "INCDEC", ",INT32_MAX,1", 0); break;
    case OP_dec: aot_un(g, pos, "INCDEC", ",INT32_MIN,-1", 0); break;
    case OP_neg: aot_un(g, pos, "NEG", "", 0); break;
    case OP_plus: aot_un(g, pos, "PLUS", "", 0); break;
    case OP_not: aot_un(g, pos, "NOT", "", 3); break;
    case OP_post_inc: case OP_post_dec:
        i = aot_ty(g, d - 1);
        k = aot_arith_ty(g, i, i, 0);
        aot_assume(g, d - 1);
        P("POSTINC(t%d,t%d,%s,%d,%d,%d,X%d,%s)", d - 1, d, aot_txt(g, d - 1, x), aot_own(g, d - 1), pos, d, aot_x(g, d - 1),
          op == OP_post_inc ? "INT32_MAX,1" : "INT32_MIN,-1");
        aot_def(g, d - 1, i == TY_INT ? TY_INT : k);
        aot_def(g, d, k);
        g->d++;
        break;
    case OP_inc_loc: case OP_dec_loc:
        aot_unborrow(g, *a, 0, d);
        if (aot_is_var(g, *a, 0)) {
            aot_borrow(g, d, AK_LOC, *a, NULL);
            aot_assume(g, d);
            g->lt[*a] = aot_arith_ty(g, g->lt[*a], g->lt[*a], 0);
        }
        P(aot_is_var(g, *a, 0) ? "LOCINC(l%d,%d,%d,%d,X%d,%s)" : "LOCINC(vb[%d],%d,%d,%d,X%d,%s)", *a, *a, pos, d, aot_x(g, d),
          op == OP_inc_loc ? "INT32_MAX,1" : "INT32_MIN,-1");
        break;
    case OP_add_loc:
        aot_unborrow(g, *a, 0, d);
        i = aot_is_var(g, *a, 0);
        if (i) {
            aot_borrow(g, d, AK_LOC, *a, NULL);
            aot_assume(g, d);
            k = aot_arith_ty(g, g->lt[*a], aot_ty(g, d - 1), 0);
        }
        aot_assume(g, d - 1);
        P(aot_is_var(g, *a, 0) ? "LOCADD(l%d,%d,%s,%d,%d,%d,X%d)" : "LOCADD(vb[%d],%d,%s,%d,%d,%d,X%d)", *a, *a,
          aot_txt(g, d - 1, x), aot_own(g, d - 1), pos, d, aot_x(g, d - 1));
        if (i)
            g->lt[*a] = k;
        g->d--;
        break;

    case OP_lnot:
        aot_test(g, d - 1, "!TOBOOL(%s)"); goto set_bool;
    case OP_is_undefined:
        aot_test(g, d - 1, "TAG(%s)==JS_TAG_UNDEFINED"); goto set_bool;
    case OP_is_null:
        aot_test(g, d - 1, "TAG(%s)==JS_TAG_NULL"); goto set_bool;
    case OP_is_undefined_or_null:
        aot_test(g, d - 1, "TAG(%s)==JS_TAG_NULL||TAG(%s)==JS_TAG_UNDEFINED"); goto set_bool;
    case OP_typeof_is_undefined:
        aot_test(g, d - 1, "TAG(%s)==JS_TAG_UNDEFINED||(TAG(%s)==JS_TAG_OBJECT&&OVAL(%s)->is_HTMLDDA)"); goto set_bool;
    case OP_typeof_is_function:
        aot_test(g, d - 1, "js_aot_is_function(ctx,%s)");
    set_bool:
        P("t%d=BOOL_(c_);}", d - 1);
        aot_def(g, d - 1, TY_BOOL);
        break;

    case OP_goto: case OP_goto8: case OP_goto16:
        aot_mat_all(g, d);
        if (t <= pos)
            P("POLL(%d,%d,X%d)", t, d, aot_x(g, d));
        P("goto L%d;", t);
        aot_merge(g, t);
        g->dead = true;
        break;
    case OP_if_true: case OP_if_true8: case OP_if_false: case OP_if_false8:
        aot_mat_all(g, d - 1);
        aot_test(g, d - 1, "TOBOOL(%s)");
        g->d--;
        P(op == OP_if_true || op == OP_if_true8 ? "if(c_){" : "if(!c_){");
        if (t <= pos)
            P("POLL(%d,%d,X%d)", t, d - 1, aot_x(g, d - 1));
        P("goto L%d;}}", t);
        aot_merge(g, t);
        break;
    case OP_catch:
        P("t%d=CATCHPOS(%d);", d, t);
        aot_def(g, g->d++, TY_ALL);
        break;
    case OP_nip_catch:
        k = lev[ctab[pos]] + (bc[ctab[pos]] != OP_catch); /* slot of the catch offset */
        for(i = k + 1; i < d - 1; i++)
            if (aot_own(g, i))
                P("FREE(t%d);", i);
        P("t%d=", k); aot_take(g, d - 1); P(";");
        aot_def(g, k, aot_ty(g, d - 1));
        g->d = k + 1;
        break;
    case OP_gosub:
        aot_mat_all(g, d);
        P("t%d=INT(%d);goto L%d;", d, next, t);
        aot_def(g, g->d++, TY_INT);
        aot_merge(g, t);
        g->d--;
        g->dead = true;
        break;
    case OP_ret:
        aot_mat_all(g, d);
        P("switch(IVAL(t%d)){", d - 1);
        g->d--;
        for(i = 0; i < g->b->byte_code_len; i += aot_op_len(bc, i))
            if (bc[i] == OP_gosub && lev[i] == d - 1 && lev[i + 5] == d - 1) {
                P("case %d:goto L%d;", i + 5, i + 5);
                aot_merge(g, i + 5);
            }
        P("default:abort();}");
        g->dead = true;
        break;

    case OP_call0: case OP_call1: case OP_call2: case OP_call3:
    case OP_call: case OP_call_method: case OP_tail_call: case OP_tail_call_method:
        {
            int method = op == OP_call_method || op == OP_tail_call_method;
            n = op >= OP_call0 && op <= OP_call3 ? op - OP_call0 : get_u16(a);
            k = d - n - 1 - method;
            aot_check_call(g, pos, d - n - 1, d - n, n);
            aot_spill(g, k);
            P("CALL(t%d,%d,%d,%d,%d,%d,X%d)", k, pos, next, d, n, method, aot_x(g, k));
            aot_def(g, k, TY_VAL);
            g->d = k + 1;
            if (op == OP_tail_call || op == OP_tail_call_method) {
                aot_return(g);
                g->dead = true;
            }
        }
        break;
    case OP_return: aot_return(g); g->dead = true; break;
    case OP_return_undef:
        aot_push_cst(g, AK_NULL, "UND");
        aot_return(g);
        g->dead = true;
        break;
    case OP_await: aot_suspend(g, next, FUNC_RET_AWAIT); g->dead = true; break;
    case OP_yield: aot_suspend(g, next, FUNC_RET_YIELD); g->dead = true; break;
    case OP_yield_star: case OP_async_yield_star: aot_suspend(g, next, FUNC_RET_YIELD_STAR); g->dead = true; break;
    case OP_initial_yield: case OP_return_async: aot_suspend(g, next, -1); g->dead = true; break;
    case OP_throw: case OP_throw_error:
        aot_mat_all(g, d);
        aot_step(g, pos, oi->n_pop, 0);
        P("goto X%d;", aot_x(g, g->d));
        g->dead = true;
        break;

    case OP_for_of_next:
        aot_spill(g, 0);
        P("if(unlikely(js_aot_for_of_next(ctx,f,bc+%d,s+%d,%d)))goto X%d;", next, d, -3 - *a, aot_x(g, 0));
        for(k = 0; k < d + 2; k++) {
            P("t%d=s[%d];", k, k);
            aot_def(g, k, k == d + 1 ? TY_BOOL : TY_ALL);
        }
        g->d += 2;
        break;
    case OP_copy_data_properties: case OP_for_in_next: case OP_iterator_get_value_done:
    case OP_iterator_close: case OP_iterator_next: case OP_iterator_call: case OP_for_in_start:
    case OP_for_of_start: case OP_for_await_of_start: case OP_append:
    case OP_using_dispose: case OP_using_dispose_async: case OP_using_dispose_merge: case OP_using_dispose_end: case OP_using_check:
        /* they can read and change the whole stack */
        aot_step(g, pos, d, d - oi->n_pop + oi->n_push);
        break;
    default:
        n = oi->n_pop;
        if (oi->fmt == OP_FMT_npop || oi->fmt == OP_FMT_npop_u16)
            n += get_u16(a);
        aot_step(g, pos, n, oi->n_push);
        break;
    }
}

/* returns the number of caches or -1 if the function has to be interpreted */
/* small: writes the text with t1, l1, a1 as s[1], vb[1], ab[1] */
static void aot_put_small(AotGen *g, const char *p, size_t len)
{
    const char *e = p + len, *q;
    bool id = false; /* inside a name or a number */
    while (p < e) {
        for(q = p; q < e; q++) {
            if (!id && (*q == 't' || *q == 'l' || *q == 'a') && q + 1 < e && q[1] >= '0' && q[1] <= '9')
                break;
            id = *q == '_' || *q == '.' || (*q >= '0' && *q <= '9') || (*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z');
        }
        dbuf_put(&g->o, p, q - p);
        if (q >= e)
            break;
        dbuf_printf(&g->o, "%s[", *q == 't' ? "s" : *q == 'l' ? "vb" : "ab");
        for(p = ++q; q < e && *q >= '0' && *q <= '9'; q++)
            continue;
        dbuf_put(&g->o, p, q - p);
        dbuf_printf(&g->o, "]");
        p = q;
    }
}

static int aot_function(AotGen *g, const char *prefix, int index)
{
    JSFunctionBytecode *b = g->b;
    JSContext *ctx = g->ctx;
    const uint8_t *bc = b->byte_code_buf;
    int len = b->byte_code_len, pos, i, k, ret = -1, maxd = 0;
    uint16_t *lev = js_malloc(ctx, len * sizeof(*lev));
    int32_t *ctab = js_malloc(ctx, len * sizeof(*ctab));
    int *stk = js_malloc(ctx, len * sizeof(*stk));
    uint8_t *mark = js_mallocz(ctx, len + 16); /* 1: jump target, 2: entry */
    DynBuf body;
    char name[ATOM_GET_STR_BUF_SIZE];

    g->sti = js_malloc(ctx, len * sizeof(*g->sti));
    g->lt = js_mallocz(ctx, b->var_count + 1);
    g->at = js_mallocz(ctx, b->arg_count + 1);
    g->st = NULL;
    g->lv = js_mallocz(ctx, b->var_count + 1);
    g->av = js_mallocz(ctx, b->arg_count + 1);
    g->sl = js_mallocz(ctx, (b->stack_size + 8) * sizeof(AotSlot));
    g->xu = js_mallocz(ctx, b->stack_size + 9);
    if (!lev || !ctab || !stk || !mark || !g->lv || !g->av || !g->sl || !g->xu || !g->sti || !g->lt || !g->at)
        goto end;
    if (len > JS_AOT_MAX || !aot_levels(b, lev, ctab, stk))
        goto end;
    for(i = 0; i < b->arg_count; i++)
        g->av[i] = !b->vardefs[i].is_captured;
    for(i = 0; i < b->var_count; i++)
        g->lv[i] = !b->vardefs[b->arg_count + i].is_captured;
    g->is_small = len > JS_AOT_TINY_MAX;
    for(pos = 0; pos < len; pos += aot_op_len(bc, pos)) {
        if (lev[pos] == 0xffff)
            continue;
        maxd = max_int(maxd, lev[pos]);
        k = aot_target(bc, pos);
        if (k >= 0 && k <= pos && len <= JS_AOT_FAST_MAX)
            g->is_small = false; /* there is a loop */
        if (k >= 0)
            mark[k] |= bc[pos] == OP_catch ? 3 : 1;
        switch(bc[pos]) {
        case OP_gosub: mark[pos + 5] |= 1; break;
        case OP_await: case OP_yield: case OP_yield_star: case OP_async_yield_star: case OP_initial_yield:
            mark[pos + 1] |= 3; break;
        case OP_make_loc_ref: g->lv[get_u16(bc + pos + 5)] = 0; break;
        case OP_make_arg_ref: g->av[get_u16(bc + pos + 5)] = 0; break;
        case OP_close_loc: g->lv[get_u16(bc + pos + 1)] = 0; break;
        case OP_using_dispose: case OP_using_dispose_async:
            i = get_u16(bc + pos + 1);
            g->lv[i] = g->lv[i + 1] = 0; break;
        case OP_special_object:
            if (bc[pos + 1] == OP_SPECIAL_OBJECT_MAPPED_ARGUMENTS)
                memset(g->av, 0, b->arg_count);
            break;
        }
    }

    body = g->o;
    dbuf_init2(&g->o, body.opaque, body.realloc_func);
    /* types at the labels: repeats until nothing changes, then prints */
    g->st_size = b->arg_count + b->var_count + b->stack_size + 1;
    for(pos = 0, k = 1; pos < len; pos++)
        g->sti[pos] = mark[pos] ? k++ : 0;
    g->st = js_mallocz(ctx, (size_t)k * g->st_size);
    if (!g->st)
        goto end;
    g->dry = true;
    for(;;) {
        g->changed = false;
        g->n_ic = 0;
        g->dead = true;
        for(pos = 0; pos < len; pos += aot_op_len(bc, pos)) {
            if (lev[pos] == 0xffff)
                continue;
            if (mark[pos] && !g->dead) {
                aot_mat_all(g, g->d);
                aot_merge(g, pos);
            }
            if (mark[pos])
                P("L%d:;", pos);
            if (mark[pos] || g->dead) {
                uint8_t *q = g->st + (size_t)g->sti[pos] * g->st_size;
                /* the start of the function, and the places where the interpreter can enter */
                int ty = pos == 0 ? TY_NUL : mark[pos] & 2 ? TY_ALL : 0;
                g->d = lev[pos];
                for(i = 0; i < b->arg_count; i++)
                    g->at[i] = *q++ | (pos == 0 ? TY_ALL : ty);
                for(i = 0; i < b->var_count; i++)
                    g->lt[i] = *q++ | ty;
                for(k = 0; k < g->d; k++)
                    aot_def(g, k, *q++ | ty);
            }
            assert(g->d == lev[pos]);
            g->dead = false;
            P("/*%d*/", pos);
            aot_op(g, pos, lev, ctab);
            P("\n");
        }
        if (!g->dry)
            break;
        if (!g->changed)
            g->dry = false;
    }
    {
        DynBuf code = g->o;
        g->o = body;
        P("/* %s:%d %.40s */\n", "", b->line_num, b->func_kind == JS_FUNC_NORMAL ? "" : "generator");
        P("int %s%d(JSContext *ctx,JSAotFrame *f)\n{PROLOG\n", prefix, index);
        for(k = 0; k <= b->stack_size && !g->is_small; k++)
            P("JSValue t%d=UND;", k);
        for(i = 0; i < b->arg_count && !g->is_small; i++)
            if (g->av[i])
                P("JSValue a%d=ab[%d];", i, i);
        for(i = 0; i < b->var_count && !g->is_small; i++)
            if (g->lv[i])
                P("JSValue l%d=UND;", i);
        P("\nif(f->pc!=bc)goto entry;\n");
        if (g->is_small)
            aot_put_small(g, (const char *)code.buf, code.size);
        else
            dbuf_put(&g->o, code.buf, code.size);
        dbuf_free(&code);
        P("entry:\n");
        for(i = 0; i < b->var_count && !g->is_small; i++)
            if (g->lv[i])
                P("l%d=vb[%d];", i, i);
        P("switch((int)(f->pc-bc)){\n");
        for(pos = 0; pos < len; pos += aot_op_len(bc, pos)) {
            if (lev[pos] == 0xffff || !(mark[pos] & 2))
                continue;
            P("case %d:", pos);
            for(k = 0; k < lev[pos] && !g->is_small; k++)
                P("t%d=s[%d];", k, k);
            P("goto L%d;\n", pos);
        }
        P("default:return JS_AOT_INTERPRET;}\n");
        for(i = b->stack_size + 1, k = 0; i >= 0; i--) {
            if (g->xu[i])
                k = 1;
            if (!k)
                continue;
            if (g->xu[i])
                P("X%d:", i);
            if (i && !g->is_small)
                P("s[%d]=t%d;", i - 1, i - 1);
        }
        for(i = 0; i < b->arg_count && !g->is_small; i++)
            if (g->av[i])
                P("ab[%d]=a%d;", i, i);
        for(i = 0; i < b->var_count && !g->is_small; i++)
            if (g->lv[i])
                P("vb[%d]=l%d;", i, i);
        P("\nreturn rc;}\n");
        ret = g->n_ic;
    }
 end:
    js_free(ctx, lev);
    js_free(ctx, ctab);
    js_free(ctx, stk);
    js_free(ctx, mark);
    js_free(ctx, g->sti);
    js_free(ctx, g->lt);
    js_free(ctx, g->at);
    js_free(ctx, g->st);
    js_free(ctx, g->lv);
    js_free(ctx, g->av);
    js_free(ctx, g->sl);
    js_free(ctx, g->xu);
    (void)name;
    return ret;
}

static void aot_on_read(JSContext *ctx, void *b, int index, void *opaque)
{
    AotAll *all = opaque;
    AotGen g_s, *g = &g_s;
    const uint8_t *bc = ((JSFunctionBytecode *)b)->byte_code_buf;
    int n, pos;
    memset(g, 0, sizeof(*g));
    g->ctx = ctx;
    g->opt = all->o;
    g->b = b;
    for(pos = 0; pos < g->b->byte_code_len; pos += aot_op_len(bc, pos))
        if (bc[pos] == OP_eval || bc[pos] == OP_apply_eval)
            aot_dynamic(g, pos, "eval");
    js_dbuf_init(ctx, &g->o);
    n = aot_function(g, all->o->prefix, index);
    if (js_resize_array(ctx, (void **)&all->ics, sizeof(all->ics[0]), &all->size, index + 1) ||
        js_resize_array(ctx, (void **)&all->pos, 2 * sizeof(all->pos[0]), &all->pos_size, index + 1) || dbuf_error(&g->o)) {
        all->error = true;
    } else {
        all->ics[index] = n;
        all->pos[2 * index] = all->pos[2 * index + 1] = 0;
        all->count = index + 1;
        g->b->aot_ic_count = index;
        if (n >= 0)
            all->o->write(all->o->opaque, g->is_small ? JS_AOT_SMALL : JS_AOT_FAST, (const char *)g->o.buf, g->o.size);
    }
    dbuf_free(&g->o);
}

static const char *aot_find(const char *p, size_t n, const char *q, size_t m)
{
    const char *e = p + n;
    while ((size_t)(e - p) >= m && (p = memchr(p, *q, e - p - m + 1))) {
        if (!memcmp(p, q, m))
            return p;
        p++;
    }
    return NULL;
}

/* finds the source text of the functions in the script. An equal text in
   another place is also correct */
static void aot_sources(AotAll *all, JSFunctionBytecode *b, size_t start, size_t end)
{
    const char *src = all->o->source, *q;
    size_t cur, from, to;
    int i;
    for(i = 0, cur = start; i < b->cpool_count; i++) {
        JSFunctionBytecode *c;
        if (JS_VALUE_GET_TAG(b->cpool[i]) != JS_TAG_FUNCTION_BYTECODE)
            continue;
        c = JS_VALUE_GET_PTR(b->cpool[i]);
        from = start;
        to = end;
        if (c->source && c->source_len > 0) {
            q = aot_find(src + cur, end - cur, c->source, c->source_len);
            if (!q)
                q = aot_find(src + start, end - start, c->source, c->source_len);
            if (!q)
                q = aot_find(src, all->o->source_len, c->source, c->source_len);
            if (q) {
                cur = from = q - src;
                to = from + c->source_len;
                all->pos[2 * c->aot_ic_count] = from;
                all->pos[2 * c->aot_ic_count + 1] = c->source_len;
            }
        }
        aot_sources(all, c, from, to);
    }
}

int js_aot_generate(JSContext *ctx, const uint8_t *buf, size_t len, const JSAotOptions *opt)
{
    JSRuntime *rt = ctx->rt;
    AotAll all;
    JSValue v;
    DynBuf o;
    int i, ret = -1;

    memset(&all, 0, sizeof(all));
    all.o = opt;
    js_aot_bind(rt, NULL, 0, NULL);
    rt->aot_read_func = aot_on_read;
    rt->aot_read_opaque = &all;
    /* el bytecode solo guarda posiciones: sin el texto, aot_sources() no sabe dónde está cada función */
    JS_SetReadSource(ctx, opt->source, opt->source ? opt->source_len : 0);
    v = JS_ReadObject(ctx, buf, len, JS_READ_OBJ_BYTECODE);
    JS_SetReadSource(ctx, NULL, 0);
    rt->aot_read_func = NULL;
    if (JS_IsException(v) || all.error)
        goto end;
    if (opt->source) {
        JSValueConst fn = v;
        if (JS_VALUE_GET_TAG(v) == JS_TAG_MODULE)
            fn = ((JSModuleDef *)JS_VALUE_GET_PTR(v))->func_obj;
        if (JS_VALUE_GET_TAG(fn) == JS_TAG_FUNCTION_BYTECODE)
            aot_sources(&all, JS_VALUE_GET_PTR(fn), 0, opt->source_len);
    }
    js_dbuf_init(ctx, &o);
    for(i = 0; i < all.count; i++)
        if (all.ics[i] >= 0)
            dbuf_printf(&o, "JSAotFunc %s%d;%s", opt->prefix, i, i % 8 == 7 ? "\n" : "");
    dbuf_printf(&o, "\nstatic const JSAotEntry %stable[]={\n", opt->prefix);
    for(i = 0; i < all.count; i++) {
        if (all.ics[i] < 0)
            dbuf_printf(&o, "{0,0,");
        else
            dbuf_printf(&o, "{%s%d,%d,", opt->prefix, i, all.ics[i]);
        dbuf_printf(&o, "%d,%d},%s", all.pos[2 * i], all.pos[2 * i + 1], i % 8 == 7 ? "\n" : "");
    }
    dbuf_printf(&o, "};\n");
    opt->write(opt->opaque, JS_AOT_TABLE, (const char *)o.buf, o.size);
    ret = dbuf_error(&o) ? -1 : all.count;
    dbuf_free(&o);
 end:
    JS_FreeValue(ctx, v);
    js_free(ctx, all.ics);
    js_free(ctx, all.pos);
    return ret;
}
#undef P
