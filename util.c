#include "bnnc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void *xchecked_malloc(size_t n) {
    void *p = malloc(n);
    if (!p) {
        fprintf(stderr, "[ERROR] Out of memory (%zu bytes)\n", n);
        exit(1);
    }
    return p;
}

void *xchecked_realloc(void *p, size_t n) {
    void *q = realloc(p, n);
    if (!q) {
        fprintf(stderr, "[ERROR] Out of memory (%zu bytes)\n", n);
        exit(1);
    }
    return q;
}

void *xchecked_calloc(size_t n, size_t sz) {
    void *p = calloc(n, sz);
    if (!p) {
        fprintf(stderr, "[ERROR] Out of memory (%zu x %zu bytes)\n", n, sz);
        exit(1);
    }
    return p;
}

char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long n = ftell(f);
    if (n < 0) { fclose(f); return NULL; }
    rewind(f);
    char *buf = calloc((size_t)n + 1, 1);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(buf); return NULL; }
    fclose(f);
    return buf;
}

int write_file(const char *path, const unsigned char *data, size_t len) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    int ok = (fwrite(data, 1, len, f) == len) ? 0 : -1;
    fclose(f);
    return ok;
}

char *path_dirname_dup(const char *path) {
    const char *last = strrchr(path, '/');
    if (!last) {
        char *d = calloc(2, 1);
        d[0] = '.';
        return d;
    }
    size_t n = (size_t)(last - path);
    char *out = calloc(n + 1, 1);
    memcpy(out, path, n);
    return out;
}

char *path_join_dup(const char *a, const char *b) {
    size_t na = strlen(a), nb = strlen(b);
    bool slash = (na > 0 && a[na - 1] == '/');
    char *out = calloc(na + nb + (slash ? 1 : 2), 1);
    memcpy(out, a, na);
    if (!slash) out[na++] = '/';
    memcpy(out + na, b, nb);
    return out;
}
