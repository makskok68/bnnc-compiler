#include "bnnc.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct {
    unsigned char *buf;
    size_t len;
    size_t cap;
} Bytes;

static void bpush(Bytes *b, const void *p, size_t n) {
    if (b->len + n > b->cap) {
        b->cap = (b->len + n) * 2 + 64;
        b->buf = xchecked_realloc(b->buf, b->cap);
    }
    memcpy(b->buf + b->len, p, n);
    b->len += n;
}
static void b8(Bytes *b, unsigned char x) { bpush(b, &x, 1); }
static void b32(Bytes *b, int32_t x) { bpush(b, &x, 4); }
static void b64(Bytes *b, uint64_t x) { bpush(b, &x, 8); }

static uint64_t align_up(uint64_t v, uint64_t a) {
    return (v + (a - 1)) & ~(a - 1);
}

static void put16(unsigned char *p, uint16_t v) { memcpy(p, &v, sizeof(v)); }
static void put32(unsigned char *p, uint32_t v) { memcpy(p, &v, sizeof(v)); }
static void put64(unsigned char *p, uint64_t v) { memcpy(p, &v, sizeof(v)); }

int emit_elf_print(const char *out_path, const char *text, char **err) {
    *err = NULL;
    Bytes text_sec = {0};
    Bytes rodata_sec = {0};
    size_t text_len = strlen(text);

    b8(&text_sec, 0x48); b8(&text_sec, 0xC7); b8(&text_sec, 0xC0); b32(&text_sec, 1);       /* mov rax,1 */
    b8(&text_sec, 0x48); b8(&text_sec, 0xC7); b8(&text_sec, 0xC7); b32(&text_sec, 1);       /* mov rdi,1 */
    b8(&text_sec, 0x48); b8(&text_sec, 0x8D); b8(&text_sec, 0x35); size_t rel_pos = text_sec.len; b32(&text_sec, 0); /* lea rsi,[rip+rel] */
    b8(&text_sec, 0x48); b8(&text_sec, 0xC7); b8(&text_sec, 0xC2); b32(&text_sec, (int32_t)text_len); /* mov rdx,len */
    b8(&text_sec, 0x0F); b8(&text_sec, 0x05);                                             /* syscall */
    b8(&text_sec, 0x48); b8(&text_sec, 0xC7); b8(&text_sec, 0xC0); b32(&text_sec, 60);    /* mov rax,60 */
    b8(&text_sec, 0x48); b8(&text_sec, 0xC7); b8(&text_sec, 0xC7); b32(&text_sec, 0);     /* mov rdi,0 */
    b8(&text_sec, 0x0F); b8(&text_sec, 0x05);                                             /* syscall */

    bpush(&rodata_sec, text, text_len);

    const uint64_t base = 0x400000;
    const uint64_t eh = 64, ph = 56, hdr = eh + ph;
    const uint64_t shent = 64, shnum = 4;
    uint64_t text_off = hdr;
    uint64_t rodata_off = text_off + text_sec.len;
    static const char shstrtab[] = "\0.text\0.rodata\0.shstrtab\0";
    uint64_t shstr_off = rodata_off + rodata_sec.len;
    uint64_t shoff = align_up(shstr_off + sizeof(shstrtab) - 1, 8);
    uint64_t file_size = shoff + shent * shnum;
    uint64_t entry = base + text_off;

    int32_t rel = (int32_t)((base + rodata_off) - (base + text_off + rel_pos + 4));
    memcpy(text_sec.buf + rel_pos, &rel, 4);

    unsigned char elf[64] = {0};
    elf[0] = 0x7F; elf[1] = 'E'; elf[2] = 'L'; elf[3] = 'F';
    elf[4] = 2; elf[5] = 1; elf[6] = 1;
    put16(elf + 16, 2);
    put16(elf + 18, 0x3E);
    put32(elf + 20, 1);
    put64(elf + 24, entry);
    put64(elf + 32, eh);
    put64(elf + 40, shoff);
    put16(elf + 52, eh);
    put16(elf + 54, ph);
    put16(elf + 56, 1);
    put16(elf + 58, shent);
    put16(elf + 60, shnum);
    put16(elf + 62, 3);

    unsigned char phdr[56] = {0};
    put32(phdr + 0, 1);
    put32(phdr + 4, 7);
    put64(phdr + 8, 0);
    put64(phdr + 16, base);
    put64(phdr + 24, base);
    put64(phdr + 32, file_size);
    put64(phdr + 40, file_size);
    put64(phdr + 48, 0x200000);

    Bytes out = {0};
    bpush(&out, elf, sizeof(elf));
    bpush(&out, phdr, sizeof(phdr));
    bpush(&out, text_sec.buf, text_sec.len);
    bpush(&out, rodata_sec.buf, rodata_sec.len);
    bpush(&out, shstrtab, sizeof(shstrtab) - 1);
    while (out.len < shoff) b8(&out, 0);

    /* section 0: null */
    for (int i = 0; i < 8; i++) b64(&out, 0);
    /* section 1: .text */
    b32(&out, 1);                 /* sh_name */
    b32(&out, 1);                 /* sh_type = PROGBITS */
    b64(&out, 0x6);               /* sh_flags = ALLOC|EXECINSTR */
    b64(&out, base + text_off);   /* sh_addr */
    b64(&out, text_off);          /* sh_offset */
    b64(&out, text_sec.len);      /* sh_size */
    b32(&out, 0); b32(&out, 0);   /* sh_link, sh_info */
    b64(&out, 1);                 /* sh_addralign */
    b64(&out, 0);                 /* sh_entsize */
    /* section 2: .rodata */
    b32(&out, 7);                 /* sh_name */
    b32(&out, 1);                 /* sh_type = PROGBITS */
    b64(&out, 0x2);               /* sh_flags = ALLOC */
    b64(&out, base + rodata_off); /* sh_addr */
    b64(&out, rodata_off);        /* sh_offset */
    b64(&out, rodata_sec.len);    /* sh_size */
    b32(&out, 0); b32(&out, 0);
    b64(&out, 1);
    b64(&out, 0);
    /* section 3: .shstrtab */
    b32(&out, 15);                /* sh_name */
    b32(&out, 3);                 /* sh_type = STRTAB */
    b64(&out, 0);                 /* sh_flags */
    b64(&out, 0);                 /* sh_addr */
    b64(&out, shstr_off);         /* sh_offset */
    b64(&out, sizeof(shstrtab) - 1); /* sh_size */
    b32(&out, 0); b32(&out, 0);
    b64(&out, 1);
    b64(&out, 0);

    if (write_file(out_path, out.buf, out.len) != 0) {
        const char *msg = "CodegenError: cannot write output file";
        *err = xchecked_calloc(strlen(msg) + 1, 1);
        memcpy(*err, msg, strlen(msg));
        free(text_sec.buf); free(rodata_sec.buf); free(out.buf);
        return -1;
    }
    chmod(out_path, 0755);
    free(text_sec.buf); free(rodata_sec.buf); free(out.buf);
    return 0;
}
