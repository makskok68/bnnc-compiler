#include "bnnc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void usage(void) {
    printf("Usage:\n");
    printf("  bnnc <file>                interpret\n");
    printf("  bnnc <file> -c             compile -> ELF64\n");
    printf("  bnnc <file> -c -o <out>    compile -> named binary\n");
    printf("  bnnc <file> --ast          print AST and exit\n");
    printf("  bnnc -v/--version          print version and exit\n");
    printf("  bnnc --help                print this page\n");
}

int main(int argc, char **argv) {
    if (argc >= 2 &&
        (!strcmp(argv[1], "-v") ||
        !strcmp(argv[1], "--version")))
    {
        printf("banan version 2.6.0\n");
        printf("Compiler version 2.6.0\n");
        printf("License: no\n");
        printf("Powered by: Makskok\n");

        // тут потом допишешь своё
        // printf("Compiler: ...\n");
        // printf("Build date: ...\n");

        return 0;
    }

    if (argc < 2 || strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0) {
        usage();
        return 0;
    }
    const char *src_path = NULL;
    const char *out_path = NULL;
    int compile_mode = 0, ast_mode = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-c") == 0 || strcmp(argv[i], "--compile") == 0) compile_mode = 1;
        else if (strcmp(argv[i], "--ast") == 0) ast_mode = 1;
        else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) out_path = argv[++i];
        else if (argv[i][0] != '-') src_path = argv[i];
    }
    if (!src_path) { fprintf(stderr, "[ERROR] No input file\n"); return 1; }
    if (!out_path) out_path = "a.out";

    char *src = read_file(src_path);
    if (!src) { fprintf(stderr, "[ERROR] Cannot read %s\n", src_path); return 1; }

    char *err = NULL;
    Program p = parse_program(src, &err);
    if (err) {
        fprintf(stderr, "%s\n", err);
        free(err); free(src);
        return 1;
    }

    if (ast_mode) {
        print_ast(&p);
        free_program(&p);
        free(src);
        return 0;
    }

    

    char *dir = path_dirname_dup(src_path);
    Runtime rt;
    runtime_init(&rt, dir);
    free(dir);

    if (!compile_mode) {
        printf("\033[92m[banan]\033[0m Interpreting %s...\n\n", src_path);
        rt.echo_output = 1;
        if (runtime_run(&rt, &p, &err) != 0) {
            fprintf(stderr, "%s\n", err ? err : "RuntimeError");
            free(err); runtime_free(&rt); free_program(&p); free(src);
            return 1;
        }
        runtime_free(&rt);
        free_program(&p);
        free(src);
        return 0;
    }

    printf("\033[92m[banan]\033[0m Compiling %s -> %s (ELF64 x86_64)\n", src_path, out_path);
    rt.echo_output = 0;
    if (runtime_run(&rt, &p, &err) != 0) {
        fprintf(stderr, "%s\n", err ? err : "RuntimeError");
        free(err); runtime_free(&rt); free_program(&p); free(src);
        return 1;
    }
    char *joined = runtime_output_joined(&rt);
    if (emit_elf_print(out_path, joined, &err) != 0) {
        fprintf(stderr, "%s\n", err ? err : "CodegenError");
        free(err); free(joined); runtime_free(&rt); free_program(&p); free(src);
        return 1;
    }
    struct stat st;
    size_t out_size = 0;
    if (stat(out_path, &st) == 0) out_size = (size_t)st.st_size;
    printf("\033[92m[banan]\033[0m Done! %s (%zu bytes)\n", out_path, out_size);
    printf("\033[92m[banan]\033[0m Run: ./%s\n", out_path);

    free(joined);
    runtime_free(&rt);
    free_program(&p);
    free(src);
    return 0;
}
