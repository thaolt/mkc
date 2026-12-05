#include "internal.h"

static void *mkc_alloc(size_t size)
{
    void *p = calloc(1, size);
    if (!p) {
        fputs("mkc: out of memory\n", stderr);
        exit(2);
    }
    return p;
}

static char *mkc_strdup(const char *s)
{
    size_t n = strlen(s) + 1;
    char *p = mkc_alloc(n);
    memcpy(p, s, n);
    return p;
}

static size_t mkc_list_len(const char *const *list)
{
    size_t n = 0;
    if (list)
        while (list[n]) ++n;
    return n;
}

static char **mkc_copy_list(const char *const *list)
{
    size_t i, n = mkc_list_len(list);
    char **copy = mkc_alloc((n + 1) * sizeof(*copy));
    for (i = 0; i < n; ++i) copy[i] = mkc_strdup(list[i]);
    return copy;
}

static void mkc_free_list(char **list)
{
    size_t i;
    if (!list) return;
    for (i = 0; list[i]; ++i) free(list[i]);
    free(list);
}

static void *mkc_grow(void *p, size_t *cap, size_t elem)
{
    size_t n = *cap ? *cap * 2 : 16;
    void *q = realloc(p, n * elem);
    if (!q) {
        fputs("mkc: out of memory\n", stderr);
        exit(2);
    }
    *cap = n;
    return q;
}

static void mkc_str_add(mkc_str *s, const char *p, size_t n)
{
    while (s->n + n + 1 > s->cap) s->s = mkc_grow(s->s, &s->cap, 1);
    memcpy(s->s + s->n, p, n);
    s->n += n;
    s->s[s->n] = '\0';
}

static void mkc_str_addc(mkc_str *s, char c)
{
    mkc_str_add(s, &c, 1);
}

static void mkc_list_push(mkc_list *l, char *item)
{
    if (l->n == l->cap) l->v = mkc_grow(l->v, &l->cap, sizeof(*l->v));
    l->v[l->n++] = item;
}

static void mkc_nodes_push(mkc_nodes *nodes, mkc_target *t)
{
    if (nodes->n == nodes->cap) nodes->v = mkc_grow(nodes->v, &nodes->cap, sizeof(*nodes->v));
    nodes->v[nodes->n++] = t;
}

static void mkc_error(const char *message, const char *name)
{
    fprintf(stderr, "mkc: %s: %s\n", message, name ? name : "(null)");
    mkc_ctx.error = 1;
}

/* FNV-1a fingerprints detect changes in declared recipes and dependencies. */
static uint64_t mkc_hash_string(uint64_t h, const char *s)
{
    do {
        h ^= (unsigned char)*s;
        h *= UINT64_C(1099511628211);
    } while (*s++);
    return h;
}

static uint64_t mkc_hash_count(uint64_t h, uint64_t count)
{
    unsigned int i;
    for (i = 0; i < 8; ++i) {
        h ^= (unsigned char)(count & 0xff);
        h *= UINT64_C(1099511628211);
        count >>= 8;
    }
    return h;
}
