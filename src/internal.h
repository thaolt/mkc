#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdint.h>
#include "public.h"
#include "platform.h"

#define MKC_MAX_JOBS 64
#define MKC_MAX_DEPTH 16
#define MKC_FNV_BASIS UINT64_C(14695981039346656037)

typedef struct mkc_recipe {
    mkc_action_kind kind;
    char **argv;
    struct mkc_recipe *next;
} mkc_recipe;

typedef enum {
    MKC_FILE,
    MKC_PHONY,
    MKC_PATTERN
} mkc_kind;

enum {
    MKC_NEW,
    MKC_RUNNING,
    MKC_DONE
};

struct mkc_target {
    char *name;
    char *stem;
    char **deps;
    mkc_target **dep_t;
    mkc_kind kind;
    mkc_recipe *recipes, *last, *cur;
    mkc_target *next;
    int visit, state, changed;
};

typedef struct { mkc_target **v; size_t n, cap; } mkc_nodes;
typedef struct { char *s; size_t n, cap; } mkc_str;
typedef struct { char **v; size_t n, cap; } mkc_list;

typedef struct {
    int argc;
    char **argv;
    int initialized, error, dry_run, force, jobs;
    mkc_target *first, *last;
    char *default_goal;
} mkc_context;

static mkc_context mkc_ctx;

static void *mkc_alloc(size_t size);
static char *mkc_strdup(const char *s);
static size_t mkc_list_len(const char *const *list);
static char **mkc_copy_list(const char *const *list);
static void mkc_free_list(char **list);
static void *mkc_grow(void *p, size_t *cap, size_t elem);
static void mkc_str_add(mkc_str *s, const char *p, size_t n);
static void mkc_str_addc(mkc_str *s, char c);
static void mkc_list_push(mkc_list *l, char *item);
static void mkc_nodes_push(mkc_nodes *nodes, mkc_target *t);
static void mkc_error(const char *message, const char *name);
static uint64_t mkc_hash_string(uint64_t h, const char *s);
static uint64_t mkc_hash_count(uint64_t h, uint64_t count);
static int mkc_assignment(const char *arg);
static char **mkc_expand(const mkc_target *t, const mkc_recipe *r);
static mkc_target *mkc_find(const char *name);
static void mkc_link(mkc_target *t);
static mkc_target *mkc_register(const char *name, const char *const *deps, mkc_kind kind);
static void mkc_free_target(mkc_target *t);
static int mkc_file_exists(const char *name);
static mkc_target *mkc_resolve(const char *name, int depth);
static int mkc_collect(mkc_target *t, mkc_nodes *nodes);
static int mkc_state_matches(const mkc_target *t);
static int mkc_state_save(const mkc_target *t);
static int mkc_state_invalidate(const mkc_target *t);
static int mkc_build(mkc_nodes *nodes);
static void mkc_self_rebuild(int argc, char **argv);
