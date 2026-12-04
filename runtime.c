#include "bnnc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <dirent.h>
#include <fnmatch.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    char *name;
    StmtList body;
    Env env;
} SubClassInstance;

struct ClassInstance {
    char *name;
    SubClassInstance *subs;
    size_t subs_len;
};

static char *xstrdup(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *d = xchecked_calloc(n + 1, 1);
    memcpy(d, s, n);
    return d;
}

static void out_push(Output *o, const char *line) {
    if (o->len == o->cap) {
        o->cap = o->cap ? o->cap * 2 : 8;
        o->lines = xchecked_realloc(o->lines, o->cap * sizeof(char *));
    }
    o->lines[o->len++] = xstrdup(line);
}

static Value value_copy(Value v) {
    Value c = v;
    c.s = v.s ? xstrdup(v.s) : NULL;
    return c;
}

static void env_set(Env *e, const char *k, Value v) {
    for (size_t i = 0; i < e->len; i++) {
        if (strcmp(e->keys[i], k) == 0) {
            free(e->vals[i].s);
            e->vals[i] = value_copy(v);
            return;
        }
    }
    if (e->len == e->cap) {
        e->cap = e->cap ? e->cap * 2 : 8;
        e->keys = xchecked_realloc(e->keys, e->cap * sizeof(char *));
        e->vals = xchecked_realloc(e->vals, e->cap * sizeof(Value));
    }
    e->keys[e->len] = xstrdup(k);
    e->vals[e->len] = value_copy(v);
    e->len++;
}

static Value env_get(Env *e, const char *k, bool *ok) {
    for (size_t i = 0; i < e->len; i++) {
        if (strcmp(e->keys[i], k) == 0) {
            *ok = true;
            return e->vals[i];
        }
    }
    *ok = false;
    Value v = {0};
    return v;
}

static void env_free(Env *e) {
    for (size_t i = 0; i < e->len; i++) { free(e->keys[i]); free(e->vals[i].s); }
    free(e->keys); free(e->vals);
}

static Env env_copy(const Env *src) {
    Env d = {0};
    for (size_t i = 0; i < src->len; i++) env_set(&d, src->keys[i], src->vals[i]);
    return d;
}

static char *value_to_str(Value v) {
    char buf[64];
    if (v.type == VAL_STRING) return xstrdup(v.s ? v.s : "");
    if (v.type == VAL_BOOL) return xstrdup(v.b ? "1" : "0");
    snprintf(buf, sizeof(buf), "%ld", v.i);
    return xstrdup(buf);
}

static char* resolve_side(Env *env, char *side) {
    // Трим только пробелов и круглых скобок
    while (*side && (*side == ' ' || *side == '(')) side++;
    size_t slen = strlen(side);
    while (slen > 0 && (side[slen - 1] == ' ' || side[slen - 1] == ')')) {
        side[slen - 1] = '\0';
        slen--;
    }

    char *istart = strstr(side, "[Banan<Banan>]");
    if (istart) {
        char *vn = xstrdup(istart + 14);
        bool ok;
        Value v = env_get(env, vn, &ok);
        char *out = ok ? value_to_str(v) : xstrdup("");
        free(vn);
        return out;
    }
    char *bstart = strstr(side, "Banan{");
    if (bstart) {
        char *vn = xstrdup(bstart + 6);
        char *end = strchr(vn, '}');
        if (end) {
            *end = '\0';
            if (strncmp(vn, "[Banan<Banan>]", 14) == 0) {
                bool ok3;
                Value v3 = env_get(env, vn + 14, &ok3);
                char *out3 = ok3 ? value_to_str(v3) : xstrdup("");
                free(vn);
                return out3;
            }
            bool ok;
            Value v = env_get(env, vn, &ok);
            char *out = ok ? value_to_str(v) : xstrdup(vn);
            free(vn);
            return out;
        }
        free(vn);
    }
    if (strcmp(side, "Banan[1]") == 0) return xstrdup("1");
    if (strcmp(side, "Banan[0]") == 0) return xstrdup("0");
    return xstrdup(side);
}

static const char *find_compare_op_rt(const char *s, int *oplen) {
    int depth = 0;
    for (size_t i = 0; s[i]; i++) {
        if (s[i] == '[') { depth++; continue; }
        if (s[i] == ']') { if (depth > 0) depth--; continue; }
        if (depth > 0) continue;
        if (s[i] == '<' && s[i + 1] == '=') { *oplen = 2; return s + i; }
        if (s[i] == '>' && s[i + 1] == '=') { *oplen = 2; return s + i; }
        if (s[i] == '!' && s[i + 1] == '=' && s[i + 2] == '=') { *oplen = 3; return s + i; }
        if (s[i] == '=' && s[i + 1] == '=') { *oplen = 2; return s + i; }
        if (s[i] == '<') { *oplen = 1; return s + i; }
        if (s[i] == '>') { *oplen = 1; return s + i; }
    }
    return NULL;
}

static bool eval_condition(Runtime *rt, Env *env, const Expr *cond, char **err) {
    (void)rt;
    (void)err;
    if (cond->type == EXPR_BOOL) return cond->b;
    if (cond->type == EXPR_LITERAL && cond->literal) {
        char *lit = cond->literal;
        int oplen = 0;
        const char *op = find_compare_op_rt(lit, &oplen);
        if (op) {
            size_t lhs_len = (size_t)(op - lit);
            char *lhs_raw = xchecked_malloc(lhs_len + 1);
            memcpy(lhs_raw, lit, lhs_len);
            lhs_raw[lhs_len] = '\0';
            char *rhs_raw = xstrdup(op + oplen);
            char *v1 = resolve_side(env, lhs_raw);
            char *v2 = resolve_side(env, rhs_raw);
            bool res;
            if (oplen == 3) res = strcmp(v1, v2) != 0;
            else if (op[0] == '=') res = strcmp(v1, v2) == 0;
            else if (oplen == 2 && op[0] == '<') res = atol(v1) <= atol(v2);
            else if (oplen == 2 && op[0] == '>') res = atol(v1) >= atol(v2);
            else if (op[0] == '<') res = atol(v1) < atol(v2);
            else res = atol(v1) > atol(v2);
            free(lhs_raw); free(rhs_raw); free(v1); free(v2);
            return res;
        }
        if (strstr(lit, "Banan[1]") || strstr(lit, "Banan{1}")) return true;
        return false;
    }
    return false;
}

static void skip_ws_rt(const char **p) {
    while (**p && isspace((unsigned char)**p)) (*p)++;
}

static int parse_math_expr_rt(const char **p, long *out);

static int parse_math_factor_rt(const char **p, long *out) {
    skip_ws_rt(p);
    if (**p == '(') {
        (*p)++;
        if (!parse_math_expr_rt(p, out)) return 0;
        skip_ws_rt(p);
        if (**p != ')') return 0;
        (*p)++;
        return 1;
    }
    char *end = NULL;
    long v = strtol(*p, &end, 10);
    if (end == *p) return 0;
    *p = end;
    *out = v;
    return 1;
}

static int parse_math_term_rt(const char **p, long *out) {
    if (!parse_math_factor_rt(p, out)) return 0;
    for (;;) {
        skip_ws_rt(p);
        char op = **p;
        if (op != '*' && op != '/') return 1;
        (*p)++;
        long rhs = 0;
        if (!parse_math_factor_rt(p, &rhs)) return 0;
        if (op == '*') *out *= rhs;
        else { if (rhs == 0) return 0; *out /= rhs; }
    }
}

static int parse_math_expr_rt(const char **p, long *out) {
    if (!parse_math_term_rt(p, out)) return 0;
    for (;;) {
        skip_ws_rt(p);
        char op = **p;
        if (op != '+' && op != '-') return 1;
        (*p)++;
        long rhs = 0;
        if (!parse_math_term_rt(p, &rhs)) return 0;
        if (op == '+') *out += rhs;
        else *out -= rhs;
    }
}

static char *choice_eval(const char *expr, bool no_minus) {
    static int seeded = 0;
    if (!seeded) { srand((unsigned)(time(NULL) ^ (getpid() << 16))); seeded = 1; }
    const char *sep = strstr(expr, "=?");
    if (sep && !strstr(sep + 2, "=?")) {
        size_t alen = (size_t)(sep - expr);
        while (alen > 0 && isspace((unsigned char)expr[alen - 1])) alen--;
        char *side_a = xchecked_malloc(alen + 1);
        memcpy(side_a, expr, alen);
        side_a[alen] = '\0';
        const char *bp = sep + 2;
        while (*bp && isspace((unsigned char)*bp)) bp++;
        long a = 0, b = 0;
        const char *pa = side_a;
        const char *pb = bp;
        if (parse_math_expr_rt(&pa, &a) && *pa == '\0' && *bp &&
            parse_math_expr_rt(&pb, &b) && *pb == '\0') {
            free(side_a);
            if (a > b) { long t = a; a = b; b = t; }
            long r = (a == b) ? a : a + rand() % (int)(b - a + 1);
            char buf[32];
            snprintf(buf, sizeof(buf), "%ld", r);
            return xstrdup(buf);
        }
        free(side_a);
    } else {
        const char *end = expr + strlen(expr);
        while (end > expr && isspace((unsigned char)end[-1])) end--;
        size_t elen = (size_t)(end - expr);
        if (elen >= 2 && (strncmp(end - 2, "<=", 2) == 0 || strncmp(end - 2, ">=", 2) == 0)) {
            bool up = (end[-2] == '<');
            size_t blen = elen - 2;
            while (blen > 0 && isspace((unsigned char)expr[blen - 1])) blen--;
            char *side = xchecked_malloc(blen + 1);
            memcpy(side, expr, blen);
            side[blen] = '\0';
            long n = 0;
            const char *pp = side;
            if (*side && parse_math_expr_rt(&pp, &n) && *pp == '\0') {
                free(side);
                long lo = up ? n : (no_minus ? 0 : -1048576L);
                long hi = up ? 1048576L : n;
                long r = (lo == hi) ? lo : lo + rand() % (int)(hi - lo + 1);
                char buf[32];
                snprintf(buf, sizeof(buf), "%ld", r);
                return xstrdup(buf);
            }
            free(side);
        }
    }
    size_t n = strlen(expr);
    size_t count = 1;
    for (size_t i = 0; i + 1 < n; i++) if (expr[i] == '=' && expr[i + 1] == '?') count++;
    size_t pick = (size_t)(rand() % (int)count);
    size_t start = 0, end = n, idx = 0;
    for (size_t i = 0; i <= n; i++) {
        if (i == n || (expr[i] == '=' && expr[i + 1] == '?')) {
            if (idx == pick) { end = i; break; }
            idx++;
            start = i + 2;
        }
    }
    while (start < end && isspace((unsigned char)expr[start])) start++;
    while (end > start && isspace((unsigned char)expr[end - 1])) end--;
    size_t len = end - start;
    char *alt = xchecked_malloc(len + 1);
    memcpy(alt, expr + start, len);
    alt[len] = '\0';
    if (len == 8 && strncmp(alt, "Banan[1]", 8) == 0) { free(alt); return xstrdup("1"); }
    if (len == 8 && strncmp(alt, "Banan[0]", 8) == 0) { free(alt); return xstrdup("0"); }
    if (len >= 2 && alt[0] == '"' && alt[len - 1] == '"') {
        char *text = xchecked_malloc(len - 1);
        memcpy(text, alt + 1, len - 2);
        text[len - 2] = '\0';
        free(alt);
        return text;
    }
    return alt;
}

static char *choice_splice(const char *in) {
    size_t cap = strlen(in) * 2 + 16;
    char *out = xchecked_malloc(cap);
    size_t o = 0;
    for (size_t i = 0; in[i];) {
        bool no_minus = false;
        const char *q1 = NULL;
        if (strncmp(in + i, "[CHOICE]\"", 9) == 0) q1 = in + i + 8;
        else if (strncmp(in + i, "[CHOICE:-]\"", 11) == 0) { q1 = in + i + 10; no_minus = true; }
        if (q1) {
            const char *q2 = strchr(q1 + 1, '"');
            if (q2) {
                size_t elen = (size_t)(q2 - q1) - 1;
                char *expr = xchecked_malloc(elen + 1);
                memcpy(expr, q1 + 1, elen);
                expr[elen] = '\0';
                char *picked = choice_eval(expr, no_minus);
                size_t pl = strlen(picked);
                if (o + pl + 1 > cap) { cap = (o + pl + 1) * 2; out = xchecked_realloc(out, cap); }
                memcpy(out + o, picked, pl);
                o += pl;
                free(picked);
                free(expr);
                i = (size_t)(q2 - in) + 1;
                continue;
            }
        }
        if (o + 2 > cap) { cap = cap * 2 + 16; out = xchecked_realloc(out, cap); }
        out[o++] = in[i++];
    }
    out[o] = '\0';
    return out;
}

static Value eval_expr(Runtime *rt, Env *env, const Expr *e, char **err) {
    (void)rt;
    Value v = {0};
    if (e->type == EXPR_LITERAL) {
        if (e->literal && strncmp(e->literal, "[CHOICE", 7) == 0) {
            v.type = VAL_STRING;
            v.s = choice_splice(e->literal);
            return v;
        }
        char *end = NULL;
        long n = strtol(e->literal ? e->literal : "", &end, 10);
        if (e->literal && *e->literal && end && *end == '\0') { v.type = VAL_INT; v.i = n; }
        else { v.type = VAL_STRING; v.s = xstrdup(e->literal ? e->literal : ""); }
        return v;
    }
    if (e->type == EXPR_BOOL) { v.type = VAL_BOOL; v.b = e->b; return v; }
    if (e->type == EXPR_VAR) {
        bool ok = false; v = env_get(env, e->var, &ok);
        if (!ok) { *err = xstrdup("RuntimeError: undefined variable"); }
        return v;
    }
    if (e->type == EXPR_FSTRING) {
        size_t cap = 64, len = 0;
        char *out = xchecked_calloc(cap, 1);
        for (size_t i = 0; i < e->fstr.len; i++) {
            char *part = NULL;
            if (e->fstr.parts[i].is_var) {
                bool ok = false;
                Value pv = env_get(env, e->fstr.parts[i].text, &ok);
                if (!ok) part = xstrdup("<undef>");
                else part = value_to_str(pv);
            } else part = xstrdup(e->fstr.parts[i].text);
            size_t np = strlen(part);
            if (len + np + 1 > cap) { cap = (len + np + 1) * 2; out = xchecked_realloc(out, cap); }
            memcpy(out + len, part, np); len += np; out[len] = '\0';
            free(part);
        }

        if (strstr(out, "[CHOICE")) {
            char *spliced = choice_splice(out);
            free(out);
            out = spliced;
        }
        if (strncmp(out, "[MATH]", 6) == 0) {
            long res = 0;
            const char *mp = out + 6;
            if (parse_math_expr_rt(&mp, &res)) {
                skip_ws_rt(&mp);
                if (*mp == '\0') {
                    free(out);
                    v.type = VAL_INT; v.i = res; return v;
                }
            }
            char *tmp = xstrdup(out + 6); free(out); out = tmp;
        }

        v.type = VAL_STRING; v.s = out; return v;
    }
    *err = xstrdup("RuntimeError: bad expression");
    return v;
}

static struct ClassInstance *class_find(Runtime *rt, const char *name) {
    for (size_t i = 0; i < rt->classes.len; i++) if (strcmp(rt->classes.items[i].name, name) == 0) return &rt->classes.items[i];
    return NULL;
}

static void class_store(Runtime *rt, struct ClassInstance ci) {
    if (rt->classes.len == rt->classes.cap) {
        rt->classes.cap = rt->classes.cap ? rt->classes.cap * 2 : 4;
        rt->classes.items = xchecked_realloc(rt->classes.items, rt->classes.cap * sizeof(struct ClassInstance));
    }
    rt->classes.items[rt->classes.len++] = ci;
}

static int exec_stmt(Runtime *rt, Env *env, const Stmt *s, char **err);

static int exec_class_call(Runtime *rt, const char *cls, const char *sub, char **err) {
    struct ClassInstance *ci = class_find(rt, cls);
    if (!ci) { *err = xstrdup("RuntimeError: unknown class"); return -1; }
    for (size_t i = 0; i < ci->subs_len; i++) {
        if (sub && strcmp(ci->subs[i].name, sub) != 0) continue;
        for (size_t j = 0; j < ci->subs[i].body.len; j++) {
            if (exec_stmt(rt, &ci->subs[i].env, &ci->subs[i].body.items[j], err) != 0) return -1;
        }
        if (sub) break;
    }
    return 0;
}

static int import_file(Runtime *rt, const char *full, char **err) {
    char *src = read_file(full);
    if (!src) { *err = xstrdup("RuntimeError: library not found"); return -1; }
    Program p = parse_program(src, err);
    free(src);
    if (*err) return -1;
    char *old_dir = xstrdup(rt->source_dir);
    char *libdir = path_dirname_dup(full);
    free(rt->source_dir);
    rt->source_dir = xstrdup(libdir);
    free(libdir);
    if (runtime_run(rt, &p, err) != 0) { free(old_dir); return -1; }
    free(rt->source_dir);
    rt->source_dir = old_dir;
    /* v1: keep imported AST alive for class method bodies */
    return 0;
}

static int name_cmp(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static int import_lib(Runtime *rt, const char *path, const char *class_name, char **err) {
    char *base = path_join_dup(rt->source_dir ? rt->source_dir : ".", path);
    if (!strchr(path, '*')) {
        int rc = import_file(rt, base, err);
        free(base);
        if (rc != 0) return -1;
    } else {
        char *slash = strrchr(base, '/');
        char *dir = slash ? xstrdup(base) : xstrdup(".");
        const char *pat;
        if (slash) {
            dir[slash - base] = '\0';
            pat = slash + 1;
        } else {
            pat = base;
        }
        DIR *d = opendir(dir);
        if (!d) {
            *err = xstrdup("RuntimeError: library directory not found");
            free(dir); free(base);
            return -1;
        }
        int star_only = strcmp(pat, "*") == 0;
        char **names = NULL;
        size_t n = 0, cap = 0;
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            const char *nm = de->d_name;
            if (nm[0] == '.') continue;
            if (star_only) {
                const char *ext = strrchr(nm, '.');
                if (!ext || strcmp(ext, ".bnnl") != 0) continue;
            } else if (fnmatch(pat, nm, 0) != 0) {
                continue;
            }
            if (n == cap) {
                cap = cap ? cap * 2 : 8;
                names = xchecked_realloc(names, cap * sizeof(char *));
            }
            names[n++] = xstrdup(nm);
        }
        closedir(d);
        if (n == 0) {
            *err = xstrdup("RuntimeError: no libraries match import pattern");
            free(dir); free(base);
            return -1;
        }
        qsort(names, n, sizeof(char *), name_cmp);
        for (size_t i = 0; i < n; i++) {
            char *full = path_join_dup(dir, names[i]);
            int rc = import_file(rt, full, err);
            free(full);
            free(names[i]);
            if (rc != 0) {
                for (size_t j = i + 1; j < n; j++) free(names[j]);
                free(names); free(dir); free(base);
                return -1;
            }
        }
        free(names); free(dir); free(base);
    }
    const char *p = class_name;
    for (;;) {
        while (*p == ' ' || *p == '\t' || *p == ',') p++;
        if (!*p) break;
        const char *start = p;
        while (*p && *p != ',') p++;
        const char *end = p;
        while (end > start && isspace((unsigned char)end[-1])) end--;
        size_t len = (size_t)(end - start);
        char *name = xchecked_malloc(len + 1);
        memcpy(name, start, len);
        name[len] = '\0';
        if (!class_find(rt, name)) {
            char *msg = xchecked_malloc(len + 64);
            sprintf(msg, "RuntimeError: class not found in lib: %s", name);
            *err = msg;
            free(name);
            return -1;
        }
        free(name);
    }
    return 0;
}

static int exec_stmt(Runtime *rt, Env *env, const Stmt *s, char **err) {
    switch (s->type) {
        case STMT_PRINT: {
            Value v = eval_expr(rt, env, &s->as.print_expr, err);
            if (*err) return -1;
            char *str = value_to_str(v);
            out_push(&rt->output, str);
            if (rt->echo_output) printf("%s\n", str);
            free(str);
            if (v.type == VAL_STRING) free(v.s);
            return 0;
        }
        case STMT_VAR_DECL: {
            Value v = eval_expr(rt, env, &s->as.var_decl.value, err);
            if (*err) return -1;
            env_set(env, s->as.var_decl.name, v);
            if (v.type == VAL_STRING) free(v.s);
            return 0;
        }
        case STMT_DECL_BLOCK:
            for (size_t i = 0; i < s->as.decl_block.len; i++) if (exec_stmt(rt, env, &s->as.decl_block.items[i], err) != 0) return -1;
            return 0;
        case STMT_SUPER:
        case STMT_PRINT_BLOCK:
        case STMT_STMT_BLOCK:
            for (size_t i = 0; i < s->as.body.len; i++) if (exec_stmt(rt, env, &s->as.body.items[i], err) != 0) return -1;
            return 0;
        case STMT_IMPORT:
            return import_lib(rt, s->as.lib_import.path, s->as.lib_import.class_name, err);
        case STMT_CLASS: {
            struct ClassInstance ci = {0};
            ci.name = xstrdup(s->as.class_def.name);
            Env class_env = {0};
            for (size_t i = 0; i < s->as.class_def.init_body.len; i++) if (exec_stmt(rt, &class_env, &s->as.class_def.init_body.items[i], err) != 0) return -1;
            ci.subs_len = s->as.class_def.subs_len;
            ci.subs = xchecked_calloc(ci.subs_len, sizeof(SubClassInstance));
            for (size_t i = 0; i < ci.subs_len; i++) {
                ci.subs[i].name = xstrdup(s->as.class_def.subs[i].name);
                ci.subs[i].body = s->as.class_def.subs[i].body;
                ci.subs[i].env = env_copy(&class_env);
            }
            env_free(&class_env);
            class_store(rt, ci);
            return 0;
        }
        case STMT_CLASS_CALL:
            return exec_class_call(rt, s->as.class_call.class_name, s->as.class_call.sub_name, err);
        case STMT_FOR:
        case STMT_WHILE: {
            int woplen = 0;
            if (s->type == STMT_WHILE && s->as.loop.count.type == EXPR_LITERAL &&
                s->as.loop.count.literal && find_compare_op_rt(s->as.loop.count.literal, &woplen)) {
                for (int guard = 0; guard < 100000; guard++) {
                    if (!eval_condition(rt, env, &s->as.loop.count, err)) break;
                    for (size_t i = 0; i < s->as.loop.body.len; i++) if (exec_stmt(rt, env, &s->as.loop.body.items[i], err) != 0) return -1;
                }
                return 0;
            }
            Value c = eval_expr(rt, env, &s->as.loop.count, err);
            if (*err) return -1;
            long it = 0;
            if (c.type == VAL_BOOL) it = c.b ? -1 : 0;
            else if (c.type == VAL_INT) it = s->as.loop.exact ? c.i : c.i - 1;
            else it = atol(c.s ? c.s : "0");
            if (c.type == VAL_STRING) free(c.s);
            if (it < 0) {
                for (int guard = 0; guard < 100000; guard++) for (size_t i = 0; i < s->as.loop.body.len; i++) if (exec_stmt(rt, env, &s->as.loop.body.items[i], err) != 0) return -1;
            } else {
                for (long k = 0; k < it; k++) for (size_t i = 0; i < s->as.loop.body.len; i++) if (exec_stmt(rt, env, &s->as.loop.body.items[i], err) != 0) return -1;
            }
            return 0;
        }
        case STMT_IF: {
            bool condition_truth = eval_condition(rt, env, &s->as.if_stmt.condition, err);
            if (condition_truth) {
                for (size_t i = 0; i < s->as.if_stmt.then_body.len; i++) {
                    if (exec_stmt(rt, env, &s->as.if_stmt.then_body.items[i], err) != 0) return -1;
                }
            } else {
                for (size_t i = 0; i < s->as.if_stmt.else_body.len; i++) {
                    if (exec_stmt(rt, env, &s->as.if_stmt.else_body.items[i], err) != 0) return -1;
                }
            }
            return 0;
        }
    }
    return 0;
}

void runtime_init(Runtime *rt, const char *source_dir) {
    memset(rt, 0, sizeof(*rt));
    rt->source_dir = xstrdup(source_dir ? source_dir : ".");
    rt->echo_output = true;
}

void runtime_free(Runtime *rt) {
    env_free(&rt->env);
    for (size_t i = 0; i < rt->classes.len; i++) {
        free(rt->classes.items[i].name);
        for (size_t j = 0; j < rt->classes.items[i].subs_len; j++) {
            free(rt->classes.items[i].subs[j].name);
            env_free(&rt->classes.items[i].subs[j].env);
        }
        free(rt->classes.items[i].subs);
    }
    free(rt->classes.items);
    for (size_t i = 0; i < rt->output.len; i++) free(rt->output.lines[i]);
    free(rt->output.lines);
    free(rt->source_dir);
}

int runtime_run(Runtime *rt, const Program *p, char **err) {
    *err = NULL;
    for (size_t i = 0; i < p->body.len; i++) {
        if (exec_stmt(rt, &rt->env, &p->body.items[i], err) != 0) return -1;
    }
    return 0;
}

char *runtime_output_joined(const Runtime *rt) {
    size_t n = 1;
    for (size_t i = 0; i < rt->output.len; i++) n += strlen(rt->output.lines[i]) + 1;
    char *out = xchecked_calloc(n, 1);
    size_t k = 0;
    for (size_t i = 0; i < rt->output.len; i++) {
        size_t m = strlen(rt->output.lines[i]);
        memcpy(out + k, rt->output.lines[i], m);
        k += m;
        out[k++] = '\n';
    }
    out[k] = '\0';
    return out;
}
