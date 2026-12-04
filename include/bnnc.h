#ifndef BNNC_H
#define BNNC_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    VAL_STRING,
    VAL_INT,
    VAL_BOOL
} ValueType;

typedef struct {
    ValueType type;
    char *s;
    long i;
    bool b;
} Value;

typedef struct {
    char **keys;
    Value *vals;
    size_t len;
    size_t cap;
} Env;

typedef struct {
    bool is_var;
    char *text;
} FStringPart;

typedef struct {
    FStringPart *parts;
    size_t len;
    size_t cap;
} FString;

typedef enum {
    EXPR_LITERAL,
    EXPR_BOOL,
    EXPR_VAR,
    EXPR_FSTRING,
    EXPR_ERROR
} ExprType;

typedef struct Expr {
    ExprType type;
    char *literal;
    bool b;
    char *var;
    FString fstr;
} Expr;

typedef struct Stmt Stmt;

typedef struct {
    Stmt *items;
    size_t len;
    size_t cap;
} StmtList;

typedef enum {
    STMT_PRINT,
    STMT_VAR_DECL,
    STMT_DECL_BLOCK,
    STMT_IMPORT,
    STMT_CLASS,
    STMT_CLASS_CALL,
    STMT_FOR,
    STMT_WHILE,
    STMT_IF, // Добавлено
    STMT_SUPER,
    STMT_PRINT_BLOCK,
    STMT_STMT_BLOCK
} StmtType;

typedef struct {
    char *path;
    char *class_name;
} LibImport;

typedef struct {
    char *name;
    Expr value;
} VarDecl;

typedef struct {
    char *name;
    StmtList body;
} SubClassDef;

typedef struct {
    char *name;
    StmtList init_body;
    SubClassDef *subs;
    size_t subs_len;
    size_t subs_cap;
} ClassDef;

typedef struct {
    Expr count;
    bool exact;
    StmtList body;
} LoopDef;

// Добавлена структура IfStmt
typedef struct {
    Expr condition;
    StmtList then_body;
    StmtList else_body;
} IfStmt;

struct Stmt {
    StmtType type;
    union {
        Expr print_expr;
        VarDecl var_decl;
        StmtList decl_block;
        StmtList body;
        LibImport lib_import;
        ClassDef class_def;
        struct { char *class_name; char *sub_name; } class_call;
        LoopDef loop;
        IfStmt if_stmt; // Добавлено
    } as;
};

typedef struct {
    StmtList body;
} Program;

typedef struct {
    char **lines;
    size_t len;
    size_t cap;
} Output;

typedef struct ClassInstance ClassInstance;

typedef struct {
    ClassInstance *items;
    size_t len;
    size_t cap;
} ClassStore;

typedef struct {
    Env env;
    ClassStore classes;
    char *source_dir;
    Output output;
    bool echo_output;
} Runtime;

char *read_file(const char *path);
int write_file(const char *path, const unsigned char *data, size_t len);
void *xchecked_malloc(size_t n);
void *xchecked_realloc(void *p, size_t n);
void *xchecked_calloc(size_t n, size_t sz);
char *path_dirname_dup(const char *path);
char *path_join_dup(const char *a, const char *b);

Program parse_program(const char *src, char **err);
void free_program(Program *p);
void print_ast(const Program *p);

void runtime_init(Runtime *rt, const char *source_dir);
void runtime_free(Runtime *rt);
int runtime_run(Runtime *rt, const Program *p, char **err);
char *runtime_output_joined(const Runtime *rt);

int emit_elf_print(const char *out_path, const char *text, char **err);

#endif