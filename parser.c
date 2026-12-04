#include "bnnc.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *xstrdup(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *d = xchecked_calloc(n + 1, 1);
    memcpy(d, s, n);
    return d;
}

static Expr parse_banan_brace_expr(const char *raw);
static Expr parse_rhs_expr(const char *rhs);

static char *substr_dup(const char *s, size_t a, size_t b) {
    if (b < a) b = a;
    char *out = xchecked_calloc((b - a) + 1, 1);
    memcpy(out, s + a, b - a);
    return out;
}

static char *trim_dup(const char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    size_t n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1])) n--;
    return substr_dup(s, 0, n);
}

static void stmt_push(StmtList *l, Stmt s) {
    if (l->len == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 8;
        l->items = xchecked_realloc(l->items, l->cap * sizeof(Stmt));
    }
    l->items[l->len++] = s;
}

static void fpart_push(FString *f, bool is_var, const char *text) {
    if (f->len == f->cap) {
        f->cap = f->cap ? f->cap * 2 : 4;
        f->parts = xchecked_realloc(f->parts, f->cap * sizeof(FStringPart));
    }
    f->parts[f->len].is_var = is_var;
    f->parts[f->len].text = xstrdup(text);
    f->len++;
}

static Expr parse_banan_brace_expr(const char *raw) {
    Expr e = {0};
    size_t n = strlen(raw);
    char *buf = xchecked_malloc(n + 1);
    size_t bo = 0;
    size_t lit_start = 0;
    for (size_t i = 0; i < n;) {
        if (raw[i] == '\\' && i + 1 < n) {
            buf[bo++] = raw[i + 1];
            i += 2;
            continue;
        }
        int no_minus = 0;
        if (strncmp(raw + i, "[Banan<Banan:&:[Banan<Banan{2}:{Banan:-}>]", 42) == 0) no_minus = 1;
        if (strncmp(raw + i, "[Banan<Banan:&:[Banan<Banan{2}>]", 32) == 0 || no_minus) {
            const char *q1 = strchr(raw + i, '"');
            if (q1 && q1 > raw + i) {
                const char *q2 = strchr(q1 + 1, '"');
                if (q2) {
                    if (bo > lit_start) {
                        char *txt = substr_dup(buf, lit_start, bo);
                        fpart_push(&e.fstr, false, txt);
                        free(txt);
                    }
                    size_t span = (size_t)(q2 - q1) + 1;
                    char *txt2 = xchecked_malloc(10 + span + 1);
                    if (no_minus) {
                        memcpy(txt2, "[CHOICE:-]\"", 10);
                        memcpy(txt2 + 10, q1, span);
                    } else {
                        memcpy(txt2, "[CHOICE]\"", 8);
                        memcpy(txt2 + 8, q1, span);
                    }
                    txt2[(no_minus ? 10 : 8) + span] = '\0';
                    if (strstr(txt2, "[Banan<Banan>]")) {
                        Expr sub = parse_banan_brace_expr(txt2);
                        if (sub.fstr.len > 1) {
                            for (size_t k = 0; k < sub.fstr.len; k++)
                                fpart_push(&e.fstr, sub.fstr.parts[k].is_var, sub.fstr.parts[k].text);
                        } else {
                            fpart_push(&e.fstr, false, txt2);
                        }
                        free(sub.fstr.parts);
                    } else {
                        fpart_push(&e.fstr, false, txt2);
                    }
                    free(txt2);
                    i = (size_t)(q2 - raw) + 1;
                    if (raw[i] == '>') i++;
                    if (raw[i] == ']') i++;
                    lit_start = bo;
                    continue;
                }
            }
        }
        if (strncmp(raw + i, "[Banan<Banan>]", 14) == 0) {
            if (bo > lit_start) {
                char *txt = substr_dup(buf, lit_start, bo);
                fpart_push(&e.fstr, false, txt);
                free(txt);
            }
            i += 14;
            size_t j = i;
            while (j < n && (isalnum((unsigned char)raw[j]) || raw[j] == '_')) j++;
            char *vn = substr_dup(raw, i, j);
            fpart_push(&e.fstr, true, vn);
            free(vn);
            i = j;
            lit_start = bo;
            continue;
        }
        buf[bo++] = raw[i++];
    }
    if (bo > lit_start) {
        char *txt = substr_dup(buf, lit_start, bo);
        fpart_push(&e.fstr, false, txt);
        free(txt);
    }
    free(buf);
    if (e.fstr.len == 0) {
        e.type = EXPR_LITERAL;
        e.literal = xstrdup("");
        return e;
    }
    if (e.fstr.len == 1 && !e.fstr.parts[0].is_var) {
        e.type = EXPR_LITERAL;
        e.literal = xstrdup(e.fstr.parts[0].text);
        return e;
    }
    e.type = EXPR_FSTRING;
    return e;
}

static char *strip_terminators_dup(const char *s) {
    size_t n = strlen(s);
    char *out = xchecked_calloc(n + 1, 1);
    size_t o = 0;
    bool in_brace = false;
    for (size_t k = 0; k < n; k++) {
        if (s[k] == '\\' && k + 1 < n) {
            out[o++] = s[k];
            out[o++] = s[k + 1];
            k++;
            continue;
        }
        if (!in_brace && strncmp(s + k, "Banan{", 6) == 0) {
            in_brace = true;
            memcpy(out + o, "Banan{", 6);
            o += 6;
            k += 5;
            continue;
        }
        if (in_brace && s[k] == '}') in_brace = false;
        if (!in_brace && s[k] == '#' && s[k + 1] == '$') { k++; continue; }
        out[o++] = s[k];
    }
    return out;
}

static void skip_ws(const char **p) {
    while (isspace((unsigned char)**p)) (*p)++;
}

static int parse_math_expr(const char **p, long *out);

static int parse_math_factor(const char **p, long *out) {
    skip_ws(p);
    if (**p == '(') {
        (*p)++;
        if (!parse_math_expr(p, out)) return 0;
        skip_ws(p);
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

static int parse_math_term(const char **p, long *out) {
    if (!parse_math_factor(p, out)) return 0;
    for (;;) {
        skip_ws(p);
        char op = **p;
        if (op != '*' && op != '/') return 1;
        (*p)++;

        long rhs = 0;
        if (!parse_math_factor(p, &rhs)) return 0;
        if (op == '*') *out *= rhs;
        else {
            if (rhs == 0) return 0;
            *out /= rhs;
        }
    }
}

static int parse_math_expr(const char **p, long *out) {
    if (!parse_math_term(p, out)) return 0;
    for (;;) {
        skip_ws(p);
        char op = **p;
        if (op != '+' && op != '-') return 1;
        (*p)++;

        long rhs = 0;
        if (!parse_math_term(p, &rhs)) return 0;
        if (op == '+') *out += rhs;
        else *out -= rhs;
    }
}

static char *eval_math_dup(const char *s) {
    const char *p = s;
    long v = 0;
    if (!parse_math_expr(&p, &v)) return NULL;
    skip_ws(&p);
    if (*p != '\0') return NULL;

    char buf[32];
    snprintf(buf, sizeof(buf), "%ld", v);
    return xstrdup(buf);
}

static Expr parse_rhs_expr(const char *rhs) {
    char *t = trim_dup(rhs);
    Expr e = {0};
    if (strncmp(t, "Banan[1]", 8) == 0) { e.type = EXPR_BOOL; e.b = true; free(t); return e; }
    if (strncmp(t, "Banan[0]", 8) == 0) { e.type = EXPR_BOOL; e.b = false; free(t); return e; }
    if (strncmp(t, "Banan{", 6) == 0) {
        size_t n = strlen(t);
        size_t close_pos = n;
        for (size_t k = 6; k < n; k++) {
            if (t[k] == '\\') { k++; continue; }
            if (t[k] == '}') { close_pos = k; break; }
        }
        if (n >= 7 && t[n - 1] == '}' && close_pos == n - 1) {
            char *inside = substr_dup(t, 6, n - 1);
            e = parse_banan_brace_expr(inside);
            free(inside);
            free(t);
            return e;
        }
        e.type = EXPR_LITERAL;
        e.literal = xstrdup("");
        free(t);
        return e;
    }
    int no_minus = 0;
    if (strncmp(t, "[Banan<Banan:&:[Banan<Banan{2}:{Banan:-}>]", 42) == 0) no_minus = 1;
    if (strncmp(t, "[Banan<Banan:&:[Banan<Banan{2}>]", 32) == 0 || no_minus) {
        char *q1 = strchr(t, '"');
        char *q2 = q1 ? strchr(q1 + 1, '"') : NULL;
        if (q1 && q2 && q2 > q1) {
            char *expr = substr_dup(t, (size_t)(q1 - t) + 1, (size_t)(q2 - t));
            char *chunk = xchecked_malloc(strlen(expr) + 13);
            sprintf(chunk, no_minus ? "[CHOICE:-]\"%s\"" : "[CHOICE]\"%s\"", expr);
            free(expr);
            if (strstr(chunk, "[Banan<Banan>]")) {
                e = parse_banan_brace_expr(chunk);
                free(chunk);
            } else {
                e.type = EXPR_LITERAL;
                e.literal = chunk;
            }
            free(t);
            return e;
        }
    }
    if (strncmp(t, "[Banan<Banan{2}>]", 17) == 0) {
        char *inside = strchr(t, '"');
        if (inside) {
            char *end = strrchr(inside, '"');
            if (end && end > inside) {
                char *expr = substr_dup(inside, 1, (size_t)(end - inside));
                if (strstr(expr, "[Banan<Banan>]")) {
                    char *math_wrapped = xchecked_malloc(strlen(expr) + 8);
                    sprintf(math_wrapped, "[MATH]%s", expr);
                    e = parse_banan_brace_expr(math_wrapped);
                    free(math_wrapped);
                } else {
                    char *mv = eval_math_dup(expr);
                    if (mv) { e.type = EXPR_LITERAL; e.literal = mv; }
                    else e.type = EXPR_ERROR;
                }
                free(expr);
                free(t);
                return e;
            }
        }
    }
    e.type = EXPR_LITERAL;
    e.literal = t;
    return e;
}

static int find_matching(const char *s, int pos, char open, char close) {
    int d = 0;
    for (int i = pos; s[i]; i++) {
        if (s[i] == '\\' && s[i + 1]) { i++; continue; }
        // Полностью пропускаем макросы [BananC{...}], чтобы их внутренние скобки не ломали баланс
        if (s[i] == '[' && strncmp(s + i, "[BananC{", 8) == 0) {
            char *end_macro = strstr(s + i, "}]");
            if (end_macro) {
                i = (int)(end_macro - s) + 1; // Прыгаем сразу на ']'
                continue;
            }
        }
        if (s[i] == open) d++;
        else if (s[i] == close) {
            d--;
            if (d == 0) return i;
        }
    }
    return -1;
}

static void free_expr(Expr *e) {
    if (!e) return;
    free(e->literal);
    free(e->var);
    for (size_t i = 0; i < e->fstr.len; i++) free(e->fstr.parts[i].text);
    free(e->fstr.parts);
}

static void free_stmt(Stmt *s);
static Program parse_block(const char *src, int *line_counter, char **err);

static const char *find_compare_op(const char *s, int *oplen) {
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

static Expr parse_condition_expr(const char *cond) {
    char *t = trim_dup(cond);
    Expr e = {0};
    int oplen = 0;
    const char *op = find_compare_op(t, &oplen);
    if (op) {
        char *lhs = trim_dup(substr_dup(t, 0, (size_t)(op - t)));
        char *rhs = trim_dup(op + oplen);
        size_t need = strlen(lhs) + strlen(rhs) + (size_t)oplen + 4;
        char *lit = xchecked_malloc(need);
        snprintf(lit, need, "%s %.*s %s", lhs, oplen, op, rhs);
        e.type = EXPR_LITERAL;
        e.literal = lit;
        free(lhs);
        free(rhs);
    } else if (strcmp(t, "Banan[1]") == 0) {
        e.type = EXPR_BOOL;
        e.b = true;
    } else if (strcmp(t, "Banan[0]") == 0) {
        e.type = EXPR_BOOL;
        e.b = false;
    } else {
        e.type = EXPR_LITERAL;
        e.literal = t;
        return e;
    }
    free(t);
    return e;
}

static const char *g_src = NULL;

static char *source_line_dup(int line_no) {
    if (!g_src || line_no < 1) return xstrdup("");
    int ln = 1;
    const char *q = g_src;
    while (*q && ln < line_no) {
        if (*q == '\n') ln++;
        q++;
    }
    const char *e = strchr(q, '\n');
    size_t len = e ? (size_t)(e - q) : strlen(q);
    char *out = xchecked_malloc(len + 1);
    memcpy(out, q, len);
    out[len] = '\0';
    return out;
}

static int line_at_offset(const char *src, size_t from, int from_line, size_t to) {
    int ln = from_line;
    for (size_t k = from; k < to && src[k]; k++) {
        if (src[k] == '\n') ln++;
    }
    return ln;
}

static void banan_m_hint(char *hint, size_t cap, const char *tok) {
    const char *m = strstr(tok, "[BananM]");
    if (m) {
        char fixed[192];
        snprintf(fixed, sizeof(fixed), "%.*s[Banan<Banan{2}>]%s", (int)(m - tok), tok, m + 8);
        snprintf(hint, cap, "Unknown tag, perhaps you meant %s", fixed);
    } else {
        snprintf(hint, cap, "Unknown tag, perhaps you meant [Banan<Banan{2}>]\"...\"");
    }
}

static char *format_parse_error(int line_no, const char *needle, const char *hint) {
    char *line_text = source_line_dup(line_no);
    char num[16];
    snprintf(num, sizeof(num), "%d", line_no);
    size_t pfx = strlen(num) + 2;
    const char *hit = line_text ? strstr(line_text, needle) : NULL;
    int col = hit ? (int)(hit - line_text) : -1;
    size_t clen = 0;
    if (col < 0) { col = 0; clen = strlen(line_text); }
    else clen = strlen(needle);
    size_t cap = pfx + 2 * strlen(line_text) + clen + strlen(hint) + 64;
    char *out = xchecked_malloc(cap);
    size_t o = (size_t)snprintf(out, cap, "[Banan]: Parse error, in\n%s: %s\n", num, line_text);
    for (size_t k = 0; k < pfx + (size_t)col; k++) out[o++] = ' ';
    for (size_t k = 0; k < clen; k++) out[o++] = '^';
    out[o++] = '\n';
    snprintf(out + o, cap - o, "%s", hint);
    free(line_text);
    return out;
}

static void parse_decls_into(StmtList *out, const char *block, int start_line, char **err) {
    int line = start_line;
    const char *q = block;
    while (*q && isspace((unsigned char)*q)) {
        if (*q == '\n') line++;
        q++;
    }
    const char *ln = q;
    while (*ln) {
        const char *eol = strchr(ln, '\n');
        size_t len = eol ? (size_t)(eol - ln) : strlen(ln);
        char *raw = xchecked_malloc(len + 1);
        memcpy(raw, ln, len);
        raw[len] = '\0';
        char *t = trim_dup(raw);
        free(raw);
        if (*t) {
            char *l = strstr(t, "Banan{");
            char *r = l ? strchr(l + 6, '}') : NULL;
            char *eq = strchr(t, '=');

            if (l && r && eq && eq > r) {
                char *name = substr_dup(l, 6, (size_t)(r - l));
                char *rhs = trim_dup(eq + 1);

                size_t rhs_len = strlen(rhs);
                if (rhs_len > 0 && rhs[rhs_len - 1] == ')') {
                    rhs[rhs_len - 1] = '\0';
                }

                bool two_decls = false;
                if (strstr(rhs, "Banan{")) {
                    for (const char *p = rhs; *p; p++) {
                        if (*p == '}') {
                            const char *k = p + 1;
                            while (*k == ' ' || *k == '\t') k++;
                            if (*k == '=') { two_decls = true; break; }
                        }
                    }
                }
                if (two_decls) {
                    *err = format_parse_error(line, rhs, "Perhaps you meant one declaration per line: Banan{...} = ...#$ &__ <-- Your name and value __$");
                    free(rhs); free(t);
                    return;
                }

                Stmt s = {.type = STMT_VAR_DECL};
                s.as.var_decl.name = name;
                s.as.var_decl.value = parse_rhs_expr(rhs);
                if (s.as.var_decl.value.type == EXPR_ERROR) {
                    *err = format_parse_error(line, rhs, "Perhaps you meant [Banan<Banan{2}>]\"...\" &__ <-- Your expression __$");
                    free(rhs); free(t);
                    return;
                }
                if (s.as.var_decl.value.type == EXPR_LITERAL && s.as.var_decl.value.literal &&
                    s.as.var_decl.value.literal[0] == '[' &&
                    strncmp(s.as.var_decl.value.literal, "[CHOICE", 7) != 0) {
                    char hint[256];
                    banan_m_hint(hint, sizeof(hint), s.as.var_decl.value.literal);
                    *err = format_parse_error(line, "[Banan", hint);
                    free(rhs); free(t);
                    return;
                }
                stmt_push(out, s);
                free(rhs);
            } else {
                char hint[256];
                const char *needle = t;
                if (strstr(t, "[BananM]")) {
                    banan_m_hint(hint, sizeof(hint), t);
                    needle = "[BananM]";
                } else {
                    snprintf(hint, sizeof(hint), "Perhaps you meant Banan{...} = ...#$ &__ <-- Your name and value __$");
                }
                *err = format_parse_error(line, needle, hint);
                free(t);
                return;
            }
        }
        free(t);
        if (!eol) break;
        ln = eol + 1;
        line++;
        while (*ln && isspace((unsigned char)*ln)) {
            if (*ln == '\n') line++;
            ln++;
        }
    }
}

static int banan_skip_ws(const char *src, int j, int n, int *line_counter) {
    while (j < n && isspace((unsigned char)src[j])) {
        if (src[j] == '\n') (*line_counter)++;
        j++;
    }
    return j;
}

static int push_paragraph_prints(StmtList *out, const char *content, int start_line, char **err) {
    int count = 0;
    int line = start_line;
    size_t i = 0, n = strlen(content);
    for (;;) {
        while (i < n && (isspace((unsigned char)content[i]) || content[i] == '$')) {
            if (content[i] == '\n') line++;
            i++;
        }
        if (i >= n) break;
        if (strncmp(content + i, "Banan{", 6) != 0) {
            size_t tl = 0;
            while (i + tl < n && content[i + tl] != '\n' && tl < 60) tl++;
            char tok[64];
            memcpy(tok, content + i, tl);
            tok[tl] = '\0';
            const char *needle = tok;
            if (strncmp(tok, "Banan(", 6) == 0) needle = tok + 5;
            *err = format_parse_error(line, needle, "Perhaps you meant Banan{...}$ &__ <-- Your text __$");
            return count;
        }
        char *close = NULL;
        int depth = 0;
        for (char *q = (char *)content + i + 6; *q; q++) {
            if (*q == '\\') { if (!q[1]) break; q++; continue; }
            if (*q == '{') depth++;
            else if (*q == '}') {
                if (depth > 0) depth--;
                else { close = q; break; }
            }
        }
        if (!close) {
            *err = format_parse_error(line, "Banan{", "Perhaps you meant Banan{...}$ &__ <-- Your text __$");
            return count;
        }
        char *inner = substr_dup(content, i + 6, (size_t)(close - content));
        Stmt s = {.type = STMT_PRINT};
        s.as.print_expr = parse_banan_brace_expr(inner);
        free(inner);
        stmt_push(out, s);
        count++;
        i = (size_t)(close - content) + 1;
    }
    return count;
}

static Program parse_block_inner(const char *src, int *line_counter, char **err);

#define BNNC_MAX_BLOCK_DEPTH 512
static int g_block_depth = 0;

static Program parse_block(const char *src, int *line_counter, char **err) {
    if (g_block_depth >= BNNC_MAX_BLOCK_DEPTH) {
        char err_buf[256];
        snprintf(err_buf, sizeof(err_buf),
                 "[ParseError] Block nesting deeper than %d levels at line %d",
                 BNNC_MAX_BLOCK_DEPTH, *line_counter);
        *err = xstrdup(err_buf);
        return (Program){0};
    }
    g_block_depth++;
    Program p = parse_block_inner(src, line_counter, err);
    g_block_depth--;
    return p;
}

static Program parse_block_inner(const char *src, int *line_counter, char **err) {
    Program p = {0};
    size_t n = strlen(src);
    size_t i = 0;

    while (i < n) {
        while (i < n && isspace((unsigned char)src[i])) {
            if (src[i] == '\n') (*line_counter)++;
            i++;
        }
        if (i >= n) break;

        // 1. Importer: Banan({ ...dekor... ]: [path](<Banan{1}:[A, B]>)})
        if (strncmp(src + i, "Banan({", 7) == 0) {
            int lp = (int)i + 5;
            int rp = find_matching(src, lp, '(', ')');
            if (rp < 0) {
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Malformed library import definition at line %d", *line_counter);
                *err = xstrdup(err_buf);
                return p;
            }
            char *inside = substr_dup(src, (size_t)lp + 1, (size_t)rp);
            char *pfx = strstr(inside, "]: [");
            char *c1 = strstr(inside, "(<Banan{1}:[");
            char *c2 = c1 ? strchr(c1 + 12, ']') : NULL;
            char *p2 = pfx ? strchr(pfx + 4, ']') : NULL;
            if (!pfx || !c1 || !c2 || !p2) {
                free(inside);
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Malformed library import definition at line %d", *line_counter);
                *err = xstrdup(err_buf);
                return p;
            }
            Stmt s = {.type = STMT_IMPORT};
            s.as.lib_import.path = substr_dup(inside, (size_t)((pfx + 4) - inside), (size_t)(p2 - inside));
            s.as.lib_import.class_name = substr_dup(inside, (size_t)(c1 - inside) + 12, (size_t)(c2 - inside));
            stmt_push(&p.body, s);
            free(inside);
            i = (size_t)rp + 1;
            continue;
        }

        // 2. If (:2) i While (:3): Banan[$$<Banan{Banan:N}>$$](cond) #@{ }##( )#@  eller  #@{ }@#
        if (strncmp(src + i, "Banan[$$<Banan{Banan:2}>$$]", 27) == 0 || strncmp(src + i, "Banan[$$<Banan{Banan:3}>$$]", 27) == 0) {
            int line0 = *line_counter;
            bool is_if = (src[i + 21] == '2');
            int lp = banan_skip_ws(src, (int)i + 27, (int)n, line_counter);
            if (src[lp] != '(') {
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Expected (condition) header after Banan[$$<Banan{Banan:%c}>$$] at line %d", is_if ? '2' : '3', *line_counter);
                *err = xstrdup(err_buf);
                return p;
            }
            int rp = find_matching(src, lp, '(', ')');
            if (rp < 0) {
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Invalid condition bounds definition at line %d", *line_counter);
                *err = xstrdup(err_buf);
                return p;
            }
            int bo = banan_skip_ws(src, rp + 1, (int)n, line_counter);
            if (strncmp(src + bo, "#@{", 3) != 0) {
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Expected #@{ body opener at line %d", *line_counter);
                *err = xstrdup(err_buf);
                return p;
            }
            int rb = bo + 2;
            int rbend = find_matching(src, rb, '{', '}');
            if (rbend < 0) {
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Body block missing closing curly brace at line %d", *line_counter);
                *err = xstrdup(err_buf);
                return p;
            }
            char *cond = substr_dup(src, (size_t)lp + 1, (size_t)rp);
            char *then_src = substr_dup(src, (size_t)rb + 1, (size_t)rbend);
            char *else_src = NULL;
            int next_i = -1;
            int po = -1;
            if (strncmp(src + rbend + 1, "##", 2) == 0) {
                po = banan_skip_ws(src, rbend + 3, (int)n, line_counter);
                int pe = (po < (int)n && src[po] == '(') ? find_matching(src, po, '(', ')') : -1;
                int af = (pe >= 0) ? banan_skip_ws(src, pe + 1, (int)n, line_counter) : -1;
                if (pe < 0 || af < 0 || strncmp(src + af, "@#", 2) != 0) {
                    free(cond); free(then_src);
                    char err_buf[256];
                    snprintf(err_buf, sizeof(err_buf), "[ParseError] Missing )#@ else closer at line %d", *line_counter);
                    *err = xstrdup(err_buf);
                    return p;
                }
                else_src = substr_dup(src, (size_t)po + 1, (size_t)pe);
                next_i = af + 2;
            } else if (strncmp(src + rbend + 1, "@#", 2) == 0) {
                next_i = rbend + 3;
            } else {
                free(cond); free(then_src);
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Expected }##( or }@# after then body at line %d", *line_counter);
                *err = xstrdup(err_buf);
                return p;
            }
            if (is_if) {
                Stmt s = {.type = STMT_IF};
                s.as.if_stmt.condition = parse_condition_expr(cond);
                int sub_lines = line_at_offset(src, i, line0, (size_t)rb + 1);
                Program pt = parse_block(then_src, &sub_lines, err);
                if (*err) { free(cond); free(then_src); free(else_src); return p; }
                s.as.if_stmt.then_body = pt.body;
                if (else_src) {
                    int sub_lines2 = line_at_offset(src, i, line0, (size_t)po + 1);
                    Program pe2 = parse_block(else_src, &sub_lines2, err);
                    if (*err) { free(cond); free(then_src); free(else_src); return p; }
                    s.as.if_stmt.else_body = pe2.body;
                }
                stmt_push(&p.body, s);
            } else {
                Stmt s = {.type = STMT_WHILE};
                s.as.loop.count = parse_condition_expr(cond);
                s.as.loop.exact = false;
                int sub_lines = line_at_offset(src, i, line0, (size_t)rb + 1);
                Program pb = parse_block(then_src, &sub_lines, err);
                if (*err) { free(cond); free(then_src); free(else_src); return p; }
                s.as.loop.body = pb.body;
                stmt_push(&p.body, s);
            }
            free(cond);
            free(then_src);
            free(else_src);
            *line_counter = line_at_offset(src, i, line0, (size_t)next_i);
            i = (size_t)next_i;
            continue;
        }

        // 3. Klasser och anrop: [Banan<Banan{1}>] += (Name) @#{ }##( )#@  /  [Banan<Banan{1}(X.Y)>]
        if (strncmp(src + i, "[Banan<Banan{1}", 15) == 0) {
            int line0 = *line_counter;
            int j = (int)i + 15;
            if (src[j] == '>') {
                int kb = banan_skip_ws(src, j + 2, (int)n, line_counter);
                if (strncmp(src + kb, "+=", 2) == 0) {
                    int lp = banan_skip_ws(src, kb + 2, (int)n, line_counter);
                    if (src[lp] != '(') {
                        char err_buf[256];
                        snprintf(err_buf, sizeof(err_buf), "[ParseError] Expected (ClassName) after += at line %d", *line_counter);
                        *err = xstrdup(err_buf);
                        return p;
                    }
                    int rp = find_matching(src, lp, '(', ')');
                    if (rp < 0) {
                        char err_buf[256];
                        snprintf(err_buf, sizeof(err_buf), "[ParseError] Failed to resolve target class identification at line %d", *line_counter);
                        *err = xstrdup(err_buf);
                        return p;
                    }
                    char *name = trim_dup(substr_dup(src, (size_t)lp + 1, (size_t)rp));
                    int bo = banan_skip_ws(src, rp + 1, (int)n, line_counter);
                    if (strncmp(src + bo, "@#{", 3) != 0) {
                        free(name);
                        char err_buf[256];
                        snprintf(err_buf, sizeof(err_buf), "[ParseError] Expected @#{ class init body opener at line %d", *line_counter);
                        *err = xstrdup(err_buf);
                        return p;
                    }
                    int brace = bo + 2;
                    int bend = find_matching(src, brace, '{', '}');
                    if (bend < 0 || strncmp(src + bend + 1, "##", 2) != 0) {
                        free(name);
                        char err_buf[256];
                        snprintf(err_buf, sizeof(err_buf), "[ParseError] Broken class init body: expected }## at line %d", *line_counter);
                        *err = xstrdup(err_buf);
                        return p;
                    }
                    int spo = banan_skip_ws(src, bend + 3, (int)n, line_counter);
                    if (src[spo] != '(') {
                        free(name);
                        char err_buf[256];
                        snprintf(err_buf, sizeof(err_buf), "[ParseError] Expected (subs) list after class init at line %d", *line_counter);
                        *err = xstrdup(err_buf);
                        return p;
                    }
                    int spe = find_matching(src, spo, '(', ')');
                    int aft = (spe >= 0) ? banan_skip_ws(src, spe + 1, (int)n, line_counter) : -1;
                    if (spe < 0 || aft < 0 || strncmp(src + aft, "#@", 2) != 0) {
                        free(name);
                        char err_buf[256];
                        snprintf(err_buf, sizeof(err_buf), "[ParseError] Missing )#@ class definition closer at line %d", *line_counter);
                        *err = xstrdup(err_buf);
                        return p;
                    }
                    char *init_raw = substr_dup(src, (size_t)brace + 1, (size_t)bend);
                    char *init = strip_terminators_dup(init_raw);
                    free(init_raw);
                    char *subs = substr_dup(src, (size_t)spo + 1, (size_t)spe);
                    Stmt s = {.type = STMT_CLASS};
                    s.as.class_def.name = name;
                    parse_decls_into(&s.as.class_def.init_body, init, line_at_offset(src, i, line0, (size_t)brace + 2), err);
                    if (*err) { free(init); free(subs); return p; }
                    for (size_t k = 0; k < strlen(subs);) {
                        char *m = strstr(subs + k, "[Banan<Banan{1}(");
                        if (!m) break;
                        char *np = m + 16;
                        char *nend = strchr(np, ')');
                        if (!nend || nend[1] != '>' || nend[2] != ']') break;
                        char *lb = nend + 3;
                        while (*lb && isspace((unsigned char)*lb)) lb++;
                        if (strncmp(lb, "@#{", 3) != 0) break;
                        int sb = (int)(lb - subs) + 2;
                        int send = find_matching(subs, sb, '{', '}');
                        if (send < 0 || strncmp(subs + send + 1, "##", 2) != 0) break;
                        char *subn = substr_dup(subs, (size_t)(np - subs), (size_t)(nend - subs));
                        char *subb = substr_dup(subs, (size_t)sb + 1, (size_t)send);
                        int sub_cls_lines = line_at_offset(src, i, line0, (size_t)spo + 1 + (size_t)(lb - subs));
                        Program sp = parse_block(subb, &sub_cls_lines, err);
                        free(subb);
                        if (*err) { free(subn); free(init); free(subs); return p; }
                        if (s.as.class_def.subs_len == s.as.class_def.subs_cap) {
                            s.as.class_def.subs_cap = s.as.class_def.subs_cap ? s.as.class_def.subs_cap * 2 : 4;
                            s.as.class_def.subs = xchecked_realloc(s.as.class_def.subs, s.as.class_def.subs_cap * sizeof(SubClassDef));
                        }
                        s.as.class_def.subs[s.as.class_def.subs_len].name = subn;
                        s.as.class_def.subs[s.as.class_def.subs_len].body = sp.body;
                        s.as.class_def.subs_len++;
                        k = (size_t)send + 3;
                    }
                    stmt_push(&p.body, s);
                    free(init);
                    free(subs);
                    *line_counter = line_at_offset(src, i, line0, (size_t)aft + 2);
                    i = (size_t)aft + 2;
                    continue;
                }
            } else if (src[j] == '(') {
                char *pe = strchr(src + j, ')');
                if (pe && pe[1] == '>' && pe[2] == ']') {
                    int line_in = *line_counter;
                    int after = banan_skip_ws(src, (int)(pe - src) + 3, (int)n, line_counter);
                    if (strncmp(src + after, "@#{", 3) != 0) {
                        char *ref = substr_dup(src, (size_t)j + 1, (size_t)(pe - src));
                        char *dot = strchr(ref, '.');
                        Stmt s = {.type = STMT_CLASS_CALL};
                        if (dot) {
                            *dot = 0;
                            s.as.class_call.class_name = xstrdup(ref);
                            s.as.class_call.sub_name = xstrdup(dot + 1);
                        } else {
                            s.as.class_call.class_name = xstrdup(ref);
                            s.as.class_call.sub_name = NULL;
                        }
                        free(ref);
                        stmt_push(&p.body, s);
                        i = (after >= 0) ? (size_t)after : n;
                        continue;
                    }
                    *line_counter = line_in;
                }
            }
        }

        // 5. Blocken [Banan] &{ }& (deklarationer), [Banan] +{ }+ (utskrifter), [Banan] @{ }@ (satser)
        if (strncmp(src + i, "[Banan]", 7) == 0) {
            int line0 = *line_counter;
            int jb = banan_skip_ws(src, (int)i + 7, (int)n, line_counter);
            char kind = (jb < (int)n) ? src[jb] : 0;
            if ((kind == '&' || kind == '+' || kind == '@') && jb + 1 < (int)n && src[jb + 1] == '{') {
                int bend = find_matching(src, jb + 1, '{', '}');
                if (bend < 0 || bend + 1 >= (int)n || src[bend + 1] != kind) {
                    char err_buf[256];
                    snprintf(err_buf, sizeof(err_buf), "[ParseError] Block %c{ ... }%c is missing its closer at line %d", kind, kind, *line_counter);
                    *err = xstrdup(err_buf);
                    return p;
                }
                int init_line = line_at_offset(src, i, line0, (size_t)jb + 2);
                if (kind == '&') {
                    char *raw = substr_dup(src, (size_t)jb + 2, (size_t)bend);
                    char *decls = strip_terminators_dup(raw);
                    free(raw);
                    Stmt s = {.type = STMT_DECL_BLOCK};
                    parse_decls_into(&s.as.decl_block, decls, init_line, err);
                    if (*err) { free(decls); return p; }
                    stmt_push(&p.body, s);
                    free(decls);
                } else if (kind == '+') {
                    char *content = substr_dup(src, (size_t)jb + 2, (size_t)bend);
                    Program tp = {0};
                    push_paragraph_prints(&tp.body, content, init_line, err);
                    free(content);
                    if (*err) { free(tp.body.items); return p; }
                    Stmt ps = {.type = STMT_PRINT_BLOCK};
                    ps.as.body = tp.body;
                    stmt_push(&p.body, ps);
                } else {
                    char *content = substr_dup(src, (size_t)jb + 2, (size_t)bend);
                    int sub_lines = *line_counter;
                    Program sub = parse_block(content, &sub_lines, err);
                    free(content);
                    if (*err) return p;
                    Stmt bs = {.type = STMT_STMT_BLOCK};
                    bs.as.body = sub.body;
                    stmt_push(&p.body, bs);
                }
                *line_counter = line_at_offset(src, i, line0, (size_t)bend + 2);
                i = (size_t)bend + 2;
                continue;
            }
        }

        // 5b. Naket @{ }@ (utan [Banan]-prefix)
        if (src[i] == '@' && src[i + 1] == '{') {
            int line0 = *line_counter;
            int bend = find_matching(src, (int)i + 1, '{', '}');
            if (bend < 0 || bend + 1 >= (int)n || src[bend + 1] != '@') {
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Block @{ ... }@ is missing its closer at line %d", *line_counter);
                *err = xstrdup(err_buf);
                return p;
            }
            char *content = substr_dup(src, (size_t)i + 2, (size_t)bend);
            int sub_lines = *line_counter;
            Program sub = parse_block(content, &sub_lines, err);
            free(content);
            if (*err) return p;
            Stmt bs = {.type = STMT_STMT_BLOCK};
            bs.as.body = sub.body;
            stmt_push(&p.body, bs);
            *line_counter = line_at_offset(src, i, line0, (size_t)bend + 2);
            i = (size_t)bend + 2;
            continue;
        }

        if (strncmp(src + i, "Banan(", 6) == 0) {
            int line0 = *line_counter;
            int l = (int)i + 5;
            int r = find_matching(src, l, '(', ')');
            if (r < 0) { 
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Missing closing parenthesis for generic Banan(...) statement scope at line %d", *line_counter);
                *err = xstrdup(err_buf); 
                return p; 
            }
            char *inside = substr_dup(src, (size_t)l + 1, (size_t)r);
            int sub_lines = *line_counter;
            Program sub = parse_block(inside, &sub_lines, err);
            free(inside);
            if (*err) return p;
            Stmt fs = {.type = STMT_SUPER};
            fs.as.body = sub.body;
            stmt_push(&p.body, fs);
            *line_counter = line_at_offset(src, i, line0, (size_t)r + 1);
            i = (size_t)r + 1;
            continue;
        }

        // 6. Loop: Banan[$$<Banan{Banan}>$$](raknare &= grans) #@{ kropp }@#
        if (strncmp(src + i, "Banan[$$<Banan{Banan}>$$]", 25) == 0) {
            int line0 = *line_counter;
            int lp = banan_skip_ws(src, (int)i + 25, (int)n, line_counter);
            if (src[lp] != '(') {
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Expected (counter) header after Banan[$$<Banan{Banan}>$$] at line %d", *line_counter);
                *err = xstrdup(err_buf);
                return p;
            }
            int rp = find_matching(src, lp, '(', ')');
            if (rp < 0) {
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Invalid loop condition bounds definition at line %d", *line_counter);
                *err = xstrdup(err_buf);
                return p;
            }
            int bo = banan_skip_ws(src, rp + 1, (int)n, line_counter);
            if (strncmp(src + bo, "#@{", 3) != 0) {
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Expected #@{ loop body opener at line %d", *line_counter);
                *err = xstrdup(err_buf);
                return p;
            }
            int rb = bo + 2;
            int rbend = find_matching(src, rb, '{', '}');
            if (rbend < 0 || strncmp(src + rbend + 1, "@#", 2) != 0) {
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Loop body missing }@# closer at line %d", *line_counter);
                *err = xstrdup(err_buf);
                return p;
            }
            char *cond = substr_dup(src, (size_t)lp + 1, (size_t)rp);
            Stmt s = {.type = STMT_FOR};
            s.as.loop.exact = strstr(cond, "&=") != NULL;
            if (strstr(cond, "Banan[1]")) { s.as.loop.count.type = EXPR_BOOL; s.as.loop.count.b = true; }
            else if (strstr(cond, "Banan[0]")) { s.as.loop.count.type = EXPR_BOOL; s.as.loop.count.b = false; }
            else {
                char *lhs = trim_dup(cond);
                char *op = strstr(lhs, s.as.loop.exact ? "&=" : "<=");
                if (op) *op = 0;
                char *lhs2 = trim_dup(lhs);
                free(lhs);
                s.as.loop.count = parse_rhs_expr(lhs2);
                if (s.as.loop.count.type == EXPR_ERROR) {
                    *err = format_parse_error(line_at_offset(src, i, line0, (size_t)lp + 1), lhs2, "Perhaps you meant a computable loop count");
                    free(lhs2);
                    free(cond);
                    return p;
                }
                free(lhs2);
            }
            {
                char *loop_body = substr_dup(src, (size_t)rb + 1, (size_t)rbend);
                int sub_lines = line_at_offset(src, i, line0, (size_t)rb + 1);
                Program pb = parse_block(loop_body, &sub_lines, err);
                free(loop_body);
                if (*err) { free(cond); return p; }
                s.as.loop.body = pb.body;
            }
            stmt_push(&p.body, s);
            free(cond);
            *line_counter = line_at_offset(src, i, line0, (size_t)rbend + 3);
            i = (size_t)rbend + 3;
            continue;
        }

        char tok[64];
        size_t len = 0;
        while (src[i + len] && src[i + len] != '\n' && len < 60)
            len++;
        memcpy(tok, src + i, len);
        tok[len] = '\0';

        char hint[256];
        const char *needle = tok;
        if (strstr(tok, "[BananM]")) {
            banan_m_hint(hint, sizeof(hint), tok);
            needle = "[BananM]";
        } else {
            snprintf(hint, sizeof(hint), "Perhaps you meant a Banan( ... ) frame or a [Banan] &{ }& +{ }+ @{ }@ block");
            if (strncmp(tok, "Banan(", 6) == 0) needle = tok + 5;
        }

        *err = format_parse_error(*line_counter, needle, hint);
        return p;
    }
    return p;
}

Program parse_program(const char *src, char **err) {
    *err = NULL;
    g_src = src;
    size_t n = strlen(src);
    char *clean = xchecked_malloc(n + 1);
    size_t o = 0, i = 0;
    while (i < n) {
        if (src[i] == '\\' && i + 1 < n) {
            clean[o++] = src[i];
            clean[o++] = src[i + 1];
            i += 2;
            continue;
        }
        if (src[i] == '&' && src[i + 1] == '_' && src[i + 2] == '_') {
            const char *close = strstr(src + i + 3, "__$");
            if (!close) {
                int ln = 1;
                for (size_t k = 0; k < i; k++) {
                    if (src[k] == '\n') ln++;
                }
                *err = format_parse_error(ln, "&__", "a comment closed with __$");
                free(clean);
                Program p0 = {0};
                return p0;
            }
            for (; i <= (size_t)(close - src) + 2; i++)
                clean[o++] = (src[i] == '\n') ? '\n' : ' ';
            continue;
        }
        clean[o++] = src[i++];
    }
    clean[o] = '\0';
    g_src = clean;

    const char *q = clean;
    while (*q && isspace((unsigned char)*q)) q++;
    if (!*q) {
        Program p0 = {0};
        return p0;
    }
    if (strncmp(q, "Banan(", 6) != 0) {
        char tok[64];
        size_t tl = 0;
        while (q[tl] && !isspace((unsigned char)q[tl]) && tl < 60) tl++;
        memcpy(tok, q, tl);
        tok[tl] = '\0';
        if (!*tok) snprintf(tok, sizeof(tok), "(empty program)");
        *err = format_parse_error(1, tok,
            "Perhaps you meant to wrap the program in a mandatory Banan( ... ) frame");
        free(clean);
        Program p0 = {0};
        return p0;
    }
    int open = (int)(q - clean);
    int close = find_matching(clean, open + 5, '(', ')');
    if (close < 0) {
        *err = format_parse_error(1, "Banan(",
            "Perhaps you meant to close the Banan( ... ) frame with )");
        free(clean);
        Program p0 = {0};
        return p0;
    }
    for (const char *after = clean + close + 1; *after; after++) {
        if (!isspace((unsigned char)*after)) {
            char tok[64];
            size_t tl = 0;
            while (after[tl] && !isspace((unsigned char)after[tl]) && tl < 60) tl++;
            memcpy(tok, after, tl);
            tok[tl] = '\0';
            int ln = line_at_offset(clean, 0, 1, (size_t)(after - clean));
            *err = format_parse_error(ln, tok,
                "Perhaps you meant to move this inside the Banan( ... ) frame");
            free(clean);
            Program p0 = {0};
            return p0;
        }
    }

    char *inner = substr_dup(clean, (size_t)open + 6, (size_t)close);
    int total_lines = 1;
    Program p = parse_block(inner, &total_lines, err);
    free(inner);
    free(clean);
    return p;
}

static void print_expr(const Expr *e) {
    switch (e->type) {
        case EXPR_LITERAL: printf("literal(%s)", e->literal ? e->literal : ""); break;
        case EXPR_BOOL: printf("bool(%s)", e->b ? "true" : "false"); break;
        case EXPR_VAR: printf("var(%s)", e->var ? e->var : ""); break;
        case EXPR_FSTRING:
            printf("fstring(");
            for (size_t i = 0; i < e->fstr.len; i++) {
                printf("%s%s", e->fstr.parts[i].is_var ? "$" : "", e->fstr.parts[i].text);
                if (i + 1 < e->fstr.len) printf("|");
            }
            printf(")");
            break;
        case EXPR_ERROR:
            printf("error()");
            break;
    }
}

static void print_stmt(const Stmt *s, int depth) {
    for (int i = 0; i < depth; i++) {
        printf("  ");
    }
    switch (s->type) {
        case STMT_PRINT: printf("Print "); print_expr(&s->as.print_expr); printf("\n"); break;
        case STMT_VAR_DECL: printf("Var %s = ", s->as.var_decl.name); print_expr(&s->as.var_decl.value); printf("\n"); break;
        case STMT_DECL_BLOCK:
            printf("DeclBlock\n");
            for (size_t i = 0; i < s->as.decl_block.len; i++) print_stmt(&s->as.decl_block.items[i], depth + 1);
            break;
        case STMT_SUPER:
            printf("SuperBlock\n");
            for (size_t i = 0; i < s->as.body.len; i++) print_stmt(&s->as.body.items[i], depth + 1);
            break;
        case STMT_PRINT_BLOCK:
            printf("PrintBlock\n");
            for (size_t i = 0; i < s->as.body.len; i++) print_stmt(&s->as.body.items[i], depth + 1);
            break;
        case STMT_STMT_BLOCK:
            printf("StmtBlock\n");
            for (size_t i = 0; i < s->as.body.len; i++) print_stmt(&s->as.body.items[i], depth + 1);
            break;
        case STMT_IMPORT: printf("Import %s :: %s\n", s->as.lib_import.path, s->as.lib_import.class_name); break;
        case STMT_IF:
            printf("If "); print_expr(&s->as.if_stmt.condition); printf("\n");
            for (size_t k = 0; k < s->as.if_stmt.then_body.len; k++) {
                print_stmt(&s->as.if_stmt.then_body.items[k], depth + 1);
            }
            for (int j = 0; j < depth; j++) {
                printf("  ");
            }
            printf("Else\n");
            for (size_t k = 0; k < s->as.if_stmt.else_body.len; k++) {
                print_stmt(&s->as.if_stmt.else_body.items[k], depth + 1);
            }
            break;
        case STMT_CLASS:
            printf("Class %s\n", s->as.class_def.name);
            if (s->as.class_def.init_body.len) {
                for (int j = 0; j < depth + 1; j++) printf("  ");
                printf("Init\n");
                for (size_t k = 0; k < s->as.class_def.init_body.len; k++) {
                    print_stmt(&s->as.class_def.init_body.items[k], depth + 2);
                }
            }
            for (size_t i = 0; i < s->as.class_def.subs_len; i++) {
                for (int j = 0; j < depth + 1; j++) printf("  ");
                printf("Sub %s\n", s->as.class_def.subs[i].name);
                for (size_t k = 0; k < s->as.class_def.subs[i].body.len; k++) {
                    print_stmt(&s->as.class_def.subs[i].body.items[k], depth + 2);
                }
            }
            break;
        case STMT_CLASS_CALL:
            printf("ClassCall %s.%s\n", s->as.class_call.class_name, s->as.class_call.sub_name ? s->as.class_call.sub_name : "");
            break;
        case STMT_FOR:
        case STMT_WHILE:
            printf("%s exact=%d count=", s->type == STMT_FOR ? "For" : "While", s->as.loop.exact ? 1 : 0);
            print_expr(&s->as.loop.count);
            printf("\n");
            for (size_t k = 0; k < s->as.loop.body.len; k++) {
                print_stmt(&s->as.loop.body.items[k], depth + 1);
            }
            break;
    }
}

void print_ast(const Program *p) {
    for (size_t i = 0; i < p->body.len; i++) print_stmt(&p->body.items[i], 0);
}

static void free_stmt(Stmt *s) {
    switch (s->type) {
        case STMT_PRINT: free_expr(&s->as.print_expr); break;
        case STMT_VAR_DECL: free(s->as.var_decl.name); free_expr(&s->as.var_decl.value); break;
        case STMT_DECL_BLOCK:
            for (size_t i = 0; i < s->as.decl_block.len; i++) free_stmt(&s->as.decl_block.items[i]);
            free(s->as.decl_block.items);
            break;
        case STMT_SUPER:
        case STMT_PRINT_BLOCK:
        case STMT_STMT_BLOCK:
            for (size_t i = 0; i < s->as.body.len; i++) free_stmt(&s->as.body.items[i]);
            free(s->as.body.items);
            break;
        case STMT_IMPORT: free(s->as.lib_import.path); free(s->as.lib_import.class_name); break;
        case STMT_IF:
            free_expr(&s->as.if_stmt.condition);
            for (size_t k = 0; k < s->as.if_stmt.then_body.len; k++) free_stmt(&s->as.if_stmt.then_body.items[k]);
            free(s->as.if_stmt.then_body.items);
            for (size_t k = 0; k < s->as.if_stmt.else_body.len; k++) free_stmt(&s->as.if_stmt.else_body.items[k]);
            free(s->as.if_stmt.else_body.items);
            break;
        case STMT_CLASS:
            free(s->as.class_def.name);
            for (size_t i = 0; i < s->as.class_def.init_body.len; i++) free_stmt(&s->as.class_def.init_body.items[i]);
            free(s->as.class_def.init_body.items);
            for (size_t i = 0; i < s->as.class_def.subs_len; i++) {
                free(s->as.class_def.subs[i].name);
                for (size_t j = 0; j < s->as.class_def.subs[i].body.len; j++) free_stmt(&s->as.class_def.subs[i].body.items[j]);
                free(s->as.class_def.subs[i].body.items);
            }
            free(s->as.class_def.subs);
            break;
        case STMT_CLASS_CALL: free(s->as.class_call.class_name); free(s->as.class_call.sub_name); break;
        case STMT_FOR:
        case STMT_WHILE:
            free_expr(&s->as.loop.count);
            for (size_t i = 0; i < s->as.loop.body.len; i++) free_stmt(&s->as.loop.body.items[i]);
            free(s->as.loop.body.items);
            break;
    }
}

void free_program(Program *p) {
    for (size_t i = 0; i < p->body.len; i++) free_stmt(&p->body.items[i]);
    free(p->body.items);
    p->body.items = NULL;
    p->body.len = p->body.cap = 0;
}