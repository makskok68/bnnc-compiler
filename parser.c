#include "bnnc.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *xstrdup(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *d = calloc(n + 1, 1);
    memcpy(d, s, n);
    return d;
}

static Expr parse_banan_brace_expr(const char *raw);
static Expr parse_rhs_expr(const char *rhs);

static char *substr_dup(const char *s, size_t a, size_t b) {
    if (b < a) b = a;
    char *out = calloc((b - a) + 1, 1);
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
        l->items = realloc(l->items, l->cap * sizeof(Stmt));
    }
    l->items[l->len++] = s;
}

static void fpart_push(FString *f, bool is_var, const char *text) {
    if (f->len == f->cap) {
        f->cap = f->cap ? f->cap * 2 : 4;
        f->parts = realloc(f->parts, f->cap * sizeof(FStringPart));
    }
    f->parts[f->len].is_var = is_var;
    f->parts[f->len].text = xstrdup(text);
    f->len++;
}

static Expr parse_banan_brace_expr(const char *raw) {
    Expr e = {0};
    const char *p = strstr(raw, "[BananC]");
    if (!p) {
        e.type = EXPR_LITERAL;
        e.literal = xstrdup(raw);
        return e;
    }
    e.type = EXPR_FSTRING;
    size_t i = 0, n = strlen(raw);
    while (i < n) {
        const char *m = strstr(raw + i, "[BananC]");
        if (!m) {
            char *tail = substr_dup(raw, i, n);
            if (*tail) fpart_push(&e.fstr, false, tail);
            free(tail);
            break;
        }
        size_t pos = (size_t)(m - raw);
        if (pos > i) {
            char *txt = substr_dup(raw, i, pos);
            if (*txt) fpart_push(&e.fstr, false, txt);
            free(txt);
        }
        size_t j = pos + 8;
        while (j < n && (isalnum((unsigned char)raw[j]) || raw[j] == '_')) j++;
        char *vn = substr_dup(raw, pos + 8, j);
        fpart_push(&e.fstr, true, vn);
        free(vn);
        i = j;
    }
    return e;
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
    if (!parse_math_expr(&p, &v)) return xstrdup(s);
    skip_ws(&p);
    if (*p != '\0') return xstrdup(s);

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
        char *first_close = strchr(t, '}');
        if (n >= 7 && t[n - 1] == '}' && first_close == (t + n - 1)) {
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
    if (strncmp(t, "[BananM]", 8) == 0) {
        char *inside = strchr(t, '"');
        if (inside) {
            char *end = strrchr(inside, '"');
            if (end && end > inside) {
                char *expr = substr_dup(inside, 1, (size_t)(end - inside));
                if (strstr(expr, "[BananC]")) {
                    char *math_wrapped = malloc(strlen(expr) + 8);
                    sprintf(math_wrapped, "[MATH]%s", expr);
                    e = parse_banan_brace_expr(math_wrapped);
                    free(math_wrapped);
                } else {
                    e.type = EXPR_LITERAL;
                    e.literal = eval_math_dup(expr);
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

static void parse_decls_into(StmtList *out, const char *block) {
    char *tmp = xstrdup(block);
    for (char *ln = strtok(tmp, "\n"); ln; ln = strtok(NULL, "\n")) {
        char *cmt = strstr(ln, "//");
        if (cmt) *cmt = '\0';
        char *t = trim_dup(ln);
        if (!*t) { free(t); continue; }

        // Kolla först om raden är en inbäddad Print-sats
        if (strncmp(t, "Banan([Banan]Banan{", 19) == 0) {
            char *p1 = t + 19;
            char *p2 = strstr(p1, "}[Banan])");
            if (p2) {
                char *inside = substr_dup(t, (size_t)(p1 - t), (size_t)(p2 - t));
                Stmt s = {.type = STMT_PRINT};
                s.as.print_expr = parse_banan_brace_expr(inside);
                stmt_push(out, s);
                free(inside);
            }
            free(t);
            continue;
        }

        // Annars hantera som vanlig variabeldeklaration
        char *l = strstr(t, "Banan{");
        char *r = l ? strchr(l + 6, '}') : NULL;
        char *eq = strchr(t, '=');

        // Поддержка вызова методов класса внутри [Banan] { ... }
        if (strncmp(t, "[BananC{Class(", 14) == 0) {
            char *p1 = t + 14;
            char *p2 = strchr(p1, ')');
            char *rb = p2 ? strchr(p2, ']') : NULL;
            if (p2 && rb) {
                char *ref = substr_dup(t, (size_t)(p1 - t), (size_t)(p2 - t));
                char *dot = strchr(ref, '.');
                Stmt s = {.type = STMT_CLASS_CALL};
                if (dot) {
                    *dot = '\0';
                    s.as.class_call.class_name = xstrdup(ref);
                    s.as.class_call.sub_name = xstrdup(dot + 1);
                } else {
                    s.as.class_call.class_name = xstrdup(ref);
                    s.as.class_call.sub_name = NULL;
                }
                stmt_push(out, s);
                free(ref);
            }
            free(t);
            continue;
        }

        if (l && r && eq && eq > r) {
            char *name = substr_dup(l, 6, (size_t)(r - l));
            char *rhs = trim_dup(eq + 1);
            
            // Städa bort eventuella hängande parenteser om blocket stängdes slarvigt
            size_t rhs_len = strlen(rhs);
            if (rhs_len > 0 && rhs[rhs_len - 1] == ')') {
                rhs[rhs_len - 1] = '\0';
            }

            Stmt s = {.type = STMT_VAR_DECL};
            s.as.var_decl.name = name;
            s.as.var_decl.value = parse_rhs_expr(rhs);
            stmt_push(out, s);
            free(rhs);
        }
        free(t);
    }
    free(tmp);
}

static int banan_skip_ws(const char *src, int j, int n, int *line_counter) {
    while (j < n && isspace((unsigned char)src[j])) {
        if (src[j] == '\n') (*line_counter)++;
        j++;
    }
    return j;
}

static int push_paragraph_prints(StmtList *out, const char *content) {
    int count = 0;
    size_t i = 0, n = strlen(content);
    while (i < n) {
        char *m = strstr(content + i, "Banan{");
        if (!m) break;
        size_t start = (size_t)(m - content);
        char *close = strchr(m + 6, '}');
        if (!close) break;
        char *inner = substr_dup(content, start + 6, (size_t)(close - content));
        Stmt s = {.type = STMT_PRINT};
        s.as.print_expr = parse_banan_brace_expr(inner);
        free(inner);
        stmt_push(out, s);
        count++;
        i = (size_t)(close - content) + 1;
    }
    return count;
}

static Program parse_block(const char *src, int *line_counter, char **err) {
    Program p = {0};
    size_t n = strlen(src);
    size_t i = 0;

    while (i < n) {
        while (i < n && isspace((unsigned char)src[i])) {
            if (src[i] == '\n') (*line_counter)++;
            i++;
        }
        if (i >= n) break;

        if (src[i] == '/' && src[i + 1] == '/') { 
            while (i < n && src[i] != '\n') i++; 
            continue; 
        }

        // 1. Importer
        if (strncmp(src + i, "Banan({Banan[Banan, Banan, BananLib]: [", 39) == 0) {
            char *seg_end = strchr(src + i, '\n');
            if (!seg_end) seg_end = (char *)src + n;
            char *pfx = strstr(src + i, ": [");
            char *p1 = pfx ? pfx + 3 : NULL;
            char *p2 = p1 ? strchr(p1, ']') : NULL;
            char *c1 = strstr(src + i, "(Class[");
            char *c2 = c1 ? strchr(c1 + 7, ']') : NULL;
            char *end = strstr(src + i, "})");
            if (!end || end > seg_end) end = seg_end;
            if (!p1 || !p2 || !c1 || !c2 || !end) { 
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Malformed library import definition at line %d", *line_counter);
                *err = xstrdup(err_buf); 
                return p; 
            }
            Stmt s = {.type = STMT_IMPORT};
            s.as.lib_import.path = substr_dup(src, (size_t)(p1 - src), (size_t)(p2 - src));
            s.as.lib_import.class_name = substr_dup(src, (size_t)(c1 - src) + 7, (size_t)(c2 - src));
            stmt_push(&p.body, s);
            i = (size_t)(end - src) + 2;
            continue;
        }

        // 2. Villkorsblock [BananC{Type(if)}]
        if (strncmp(src + i, "[BananC{Type(if)}]", 18) == 0) {
            size_t pos = i + 18;
            while (src[pos] && isspace((unsigned char)src[pos])) pos++;
            int cond_open = (int)pos;
            if (src[cond_open] != '(') { i = pos; continue; }

            int cond_close = find_matching(src, cond_open, '(', ')');
            int then_open = cond_close + 1;
            while (src[then_open] && isspace((unsigned char)src[then_open])) then_open++;
            if (src[then_open] != '{') { i = (size_t)cond_close + 1; continue; }
            int then_close = find_matching(src, then_open, '{', '}');

            // Check for optional else block starting with '('
            int else_p = then_close + 1;
            while (src[else_p] && isspace((unsigned char)src[else_p])) else_p++;

            int else_open = -1;
            int else_close = -1;
            if (src[else_p] == '(') {
                else_open = else_p;
                else_close = find_matching(src, else_open, '(', ')');
            }

            if (cond_close < 0 || then_close < 0 || (else_open >= 0 && else_close < 0)) {
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Malformed structural if-else block definition at line %d", *line_counter);
                *err = xstrdup(err_buf);
                return p;
            }

            Stmt s = {.type = STMT_IF};
            char *cond_str = substr_dup(src, (size_t)cond_open + 1, (size_t)cond_close);
            s.as.if_stmt.condition = parse_rhs_expr(cond_str);
            free(cond_str);
            
            char *then_body = substr_dup(src, (size_t)then_open + 1, (size_t)then_close);
            Program pb_then = parse_block(then_body, line_counter, err);
            s.as.if_stmt.then_body = pb_then.body;
            free(then_body);
            if (*err) return p;

            if (else_open >= 0) {
                char *else_body = substr_dup(src, (size_t)else_open + 1, (size_t)else_close);
                Program pb_else = parse_block(else_body, line_counter, err);
                s.as.if_stmt.else_body = pb_else.body;
                free(else_body);
                if (*err) return p;
                i = (size_t)else_close + 1;
            } else {
                i = (size_t)then_close + 1;
            }

            stmt_push(&p.body, s);
            continue;
        }

        // 3. Klassmetod-anrop
        if (strncmp(src + i, "[BananC{Class(", 14) == 0) {
            char *p1 = (char *)src + i + 14;
            char *p2 = strchr(p1, ')');
            char *rb = p2 ? strchr(p2, ']') : NULL;
            if (!p2 || !rb) { 
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Broken static class method call syntax at line %d", *line_counter);
                *err = xstrdup(err_buf); 
                return p; 
            }
            char *ref = substr_dup(src, (size_t)(p1 - src), (size_t)(p2 - src));
            char *dot = strchr(ref, '.');
            Stmt s = {.type = STMT_CLASS_CALL};
            if (dot) {
                *dot = '\0';
                s.as.class_call.class_name = xstrdup(ref);
                s.as.class_call.sub_name = xstrdup(dot + 1);
            } else {
                s.as.class_call.class_name = xstrdup(ref);
                s.as.class_call.sub_name = NULL;
            }
            free(ref);
            stmt_push(&p.body, s);
            i = (size_t)(rb - src) + 1;
            continue;
        }

        // 4. Standardutskrift (Print) på toppnivå — whitespace-insensitive:
        //    Banan( [Banan] Banan{...} [Banan] ) on one line or spread across lines
        if (strncmp(src + i, "Banan(", 6) == 0) {
            int j = banan_skip_ws(src, (int)i + 6, (int)n, line_counter);
            int k = -1;
            if (j + 7 <= (int)n && strncmp(src + j, "[Banan]", 7) == 0)
                k = banan_skip_ws(src, j + 7, (int)n, line_counter);
            char *close = (k >= 0 && src[k] != '{') ? strstr(src + k, "[Banan]") : NULL;
            if (close) {
                int ci = (int)(close - src);
                char *inside = trim_dup(substr_dup(src, (size_t)k, (size_t)ci));
                int a = banan_skip_ws(src, ci + 7, (int)n, line_counter);
                if (a < (int)n && src[a] == ')') {
                    if (*inside && !push_paragraph_prints(&p.body, inside)) {
                        Stmt s = {.type = STMT_PRINT};
                        s.as.print_expr = parse_banan_brace_expr(inside);
                        stmt_push(&p.body, s);
                    }
                    free(inside);
                    i = (size_t)a + 1;
                    continue;
                }
                free(inside);
            }
        }

        // 5. Blocketablering ([Banan] { ... } eller Banan( [Banan] { ... } )) — whitespace-insensitive
        if (strncmp(src + i, "[Banan]", 7) == 0) {
            int jb = banan_skip_ws(src, (int)i + 7, (int)n, line_counter);
            if (jb < (int)n && src[jb] == '{') {
                int r = find_matching(src, jb, '{', '}');
                if (r < 0) {
                    char err_buf[256];
                    snprintf(err_buf, sizeof(err_buf), "[ParseError] Missing closing curly brace for [Banan] block statement at line %d", *line_counter);
                    *err = xstrdup(err_buf);
                    return p;
                }
                char *decls = substr_dup(src, (size_t)jb + 1, (size_t)r);
                Stmt s = {.type = STMT_DECL_BLOCK};
                parse_decls_into(&s.as.decl_block, decls);
                stmt_push(&p.body, s);
                free(decls);
                i = (size_t)r + 1;
                continue;
            }
        }

        // 5b. Bare paragraph [Banan] ... [Banan] — print template, whitespace-insensitive
        if (strncmp(src + i, "[Banan]", 7) == 0) {
            int jb = banan_skip_ws(src, (int)i + 7, (int)n, line_counter);
            if (jb < (int)n && src[jb] != '{') {
                char *close = strstr(src + jb, "[Banan]");
                if (close) {
                    int ci = (int)(close - src);
                    char *inside = trim_dup(substr_dup(src, (size_t)jb, (size_t)ci));
                    if (*inside && !push_paragraph_prints(&p.body, inside)) {
                        Stmt s = {.type = STMT_PRINT};
                        s.as.print_expr = parse_banan_brace_expr(inside);
                        stmt_push(&p.body, s);
                    }
                    free(inside);
                    i = (size_t)ci + 7;
                    continue;
                }
            }
        }

        if (strncmp(src + i, "Banan(", 6) == 0) {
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
            for (size_t k = 0; k < sub.body.len; k++) stmt_push(&p.body, sub.body.items[k]);
            free(sub.body.items);
            i = (size_t)r + 1;
            continue;
        }

        // 6. Loopar (BananFor / BananWhile)
        if (strncmp(src + i, "BananFor(", 9) == 0 || strncmp(src + i, "BananWhile(", 11) == 0) {
            bool is_for = (src[i + 5] == 'F');
            size_t off = is_for ? 8 : 10;
            int lp = (int)i + (int)off;
            int rp = find_matching(src, lp, '(', ')');
            if (rp < 0) { 
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Invalid loop condition bounds definition at line %d", *line_counter);
                *err = xstrdup(err_buf); 
                return p; 
            }
            char *cond = substr_dup(src, (size_t)lp + 1, (size_t)rp);
            while (rp < (int)n && src[rp] != '{') rp++;
            int rb = find_matching(src, rp, '{', '}');
            if (rb < 0) { 
                free(cond); 
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Loop code body wrapper block missing closing curly brace at line %d", *line_counter);
                *err = xstrdup(err_buf); 
                return p; 
            }
            char *loop_body = substr_dup(src, (size_t)rp + 1, (size_t)rb);
            char *ib = strstr(loop_body, "{");
            char *ie = strrchr(loop_body, '}');
            Stmt s = {.type = is_for ? STMT_FOR : STMT_WHILE};
            s.as.loop.exact = strstr(cond, "&=") != NULL;
            if (strstr(cond, "Banan[1]")) { s.as.loop.count.type = EXPR_BOOL; s.as.loop.count.b = true; }
            else if (strstr(cond, "Banan[0]")) { s.as.loop.count.type = EXPR_BOOL; s.as.loop.count.b = false; }
            else {
                char *lhs = trim_dup(cond);
                char *op = strstr(lhs, s.as.loop.exact ? "&=" : "<=");
                if (op) *op = '\0';
                s.as.loop.count = parse_rhs_expr(lhs);
                free(lhs);
            }
            if (ib && ie && ie > ib) {
                char *inner = substr_dup(loop_body, (size_t)(ib - loop_body) + 1, (size_t)(ie - loop_body));
                int sub_lines = *line_counter;
                Program pb = parse_block(inner, &sub_lines, err);
                free(inner);
                if (*err) { free(loop_body); free(cond); return p; }
                s.as.loop.body = pb.body;
            }
            stmt_push(&p.body, s);
            free(loop_body);
            free(cond);
            i = (size_t)rb + 1;
            continue;
        }

        // 7. Klasser (BananClass)
        if (strncmp(src + i, "BananClass(", 11) == 0) {
            int lp = (int)i + 10;
            int rp = find_matching(src, lp, '(', ')');
            if (rp < 0) { 
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Failed to resolve target class identification at line %d", *line_counter);
                *err = xstrdup(err_buf); 
                return p; 
            }
            char *name = trim_dup(substr_dup(src, (size_t)lp + 1, (size_t)rp));
            while (rp < (int)n && src[rp] != '{') rp++;
            int r1 = find_matching(src, rp, '{', '}');
            if (r1 < 0) { 
                free(name); 
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Broken class property definition block initialization at line %d", *line_counter);
                *err = xstrdup(err_buf); 
                return p; 
            }
            int p2 = r1 + 1;
            while (src[p2] && isspace((unsigned char)src[p2])) p2++;
            if (src[p2] != '(') { 
                free(name); 
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Expected function array implementation context block for class at line %d", *line_counter);
                *err = xstrdup(err_buf); 
                return p; 
            }
            int r2 = find_matching(src, p2, '(', ')');
            if (r2 < 0) { 
                free(name); 
                char err_buf[256];
                snprintf(err_buf, sizeof(err_buf), "[ParseError] Missing closing token for class virtual functions index at line %d", *line_counter);
                *err = xstrdup(err_buf); 
                return p; 
            }
            char *init = substr_dup(src, (size_t)rp + 1, (size_t)r1);
            char *subs = substr_dup(src, (size_t)p2 + 1, (size_t)r2);
            Stmt s = {.type = STMT_CLASS};
            s.as.class_def.name = name;
            parse_decls_into(&s.as.class_def.init_body, init);
            for (size_t k = 0; k < strlen(subs);) {
                char *m = strstr(subs + k, "[Banan{Class(");
                if (!m) break;
                char *np = m + 13;
                char *nend = strchr(np, ')');
                char *lb = nend ? strchr(nend, '{') : NULL;
                if (!nend || !lb) break;
                int rb2 = find_matching(subs, (int)(lb - subs), '{', '}');
                if (rb2 < 0) break;
                char *subn = substr_dup(subs, (size_t)(np - subs), (size_t)(nend - subs));
                char *subb = substr_dup(subs, (size_t)(lb - subs) + 1, (size_t)rb2);
                int sub_cls_lines = *line_counter;
                Program sp = parse_block(subb, &sub_cls_lines, err);
                free(subb);
                if (*err) { free(init); free(subs); return p; }
                if (s.as.class_def.subs_len == s.as.class_def.subs_cap) {
                    s.as.class_def.subs_cap = s.as.class_def.subs_cap ? s.as.class_def.subs_cap * 2 : 4;
                    s.as.class_def.subs = realloc(s.as.class_def.subs, s.as.class_def.subs_cap * sizeof(SubClassDef));
                }
                s.as.class_def.subs[s.as.class_def.subs_len].name = subn;
                s.as.class_def.subs[s.as.class_def.subs_len].body = sp.body;
                s.as.class_def.subs_len++;
                k = (size_t)rb2 + 1;
            }
            stmt_push(&p.body, s);
            free(init);
            free(subs);
            i = (size_t)r2 + 1;
            continue;
        }

        char err_line[128];
        size_t len = 0;

        while (src[i + len] && src[i + len] != '\n' && len < 40)
            len++;

        char *bad_expr = substr_dup(src, i, i + len);

        int actual_line = 1;
        for (size_t j = 0; j < i; j++) {
            if (src[j] == '\n')
                actual_line++;
        }

        snprintf(
            err_line,
            sizeof(err_line),
            "[RuntimeError] Unknown token sequence or syntax anomaly at line %d:\n"
            "     ---> \"%s...\"",
            actual_line,
            bad_expr
        );

        free(bad_expr);
        *err = xstrdup(err_line);
        return p;
    }
    return p;
}

Program parse_program(const char *src, char **err) {
    *err = NULL;
    int total_lines = 1;
    return parse_block(src, &total_lines, err);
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
            printf("%s exact=%d\n", s->type == STMT_FOR ? "For" : "While", s->as.loop.exact ? 1 : 0);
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