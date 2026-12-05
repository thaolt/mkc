#include "internal.h"

static int mkc_file_exists(const char *name)
{
    mkc_fstat st;
    return mkc_file_info(name, &st) == 0 && st.exists;
}

/* Returns the stem when name matches the single '%' of pattern p. */
static char *mkc_match(const mkc_target *p, const char *name)
{
    const char *pct = strchr(p->name, '%');
    size_t pre = (size_t)(pct - p->name), suf = strlen(p->name) - pre - 1, n = strlen(name);
    char *stem;
    if (n < pre + suf || strncmp(name, p->name, pre) != 0 || strcmp(name + n - suf, pct + 1) != 0)
        return NULL;
    stem = mkc_alloc(n - pre - suf + 1);
    memcpy(stem, name + pre, n - pre - suf);
    return stem;
}

static char *mkc_subst(const char *dep, const char *stem)
{
    const char *pct = strchr(dep, '%');
    mkc_str s = {0};
    if (!pct) return mkc_strdup(dep);
    mkc_str_add(&s, dep, (size_t)(pct - dep));
    mkc_str_add(&s, stem, strlen(stem));
    mkc_str_add(&s, pct + 1, strlen(pct + 1));
    return s.s;
}

static mkc_target *mkc_instantiate(const mkc_target *p, const char *name, const char *stem)
{
    mkc_target *t = mkc_alloc(sizeof(*t));
    mkc_recipe *r;
    size_t i, n = mkc_list_len((const char *const *)p->deps);
    t->name = mkc_strdup(name);
    t->stem = mkc_strdup(stem);
    t->kind = MKC_FILE;
    t->deps = mkc_alloc((n + 1) * sizeof(*t->deps));
    for (i = 0; i < n; ++i) t->deps[i] = mkc_subst(p->deps[i], stem);
    for (r = p->recipes; r; r = r->next) {
        mkc_action a = {r->kind, (const char *const *)r->argv};
        mkc_add_action(t, a);
    }
    return t;
}

static int mkc_deps_resolvable(const mkc_target *t, int depth)
{
    size_t i;
    for (i = 0; t->deps[i]; ++i)
        if (!mkc_resolve(t->deps[i], depth) && !mkc_file_exists(t->deps[i])) return 0;
    return 1;
}

/* Explicit rules win. Otherwise a pattern instantiates a rule when all its
 * prerequisites can be satisfied. NULL means a plain file (or nothing).
 */
static mkc_target *mkc_resolve(const char *name, int depth)
{
    mkc_target *p, *t;
    char *stem;
    t = mkc_find(name);
    if (t || depth >= MKC_MAX_DEPTH) return t;
    for (p = mkc_ctx.first; p; p = p->next) {
        if (p->kind != MKC_PATTERN || !(stem = mkc_match(p, name))) continue;
        t = mkc_instantiate(p, name, stem);
        free(stem);
        if (mkc_deps_resolvable(t, depth + 1)) {
            mkc_link(t);
            return t;
        }
        mkc_free_target(t);
    }
    return NULL;
}

/* Depth-first walk producing a topological order (prerequisites first). */
static int mkc_collect(mkc_target *t, mkc_nodes *nodes)
{
    size_t i, n;
    if (t->visit == 2) return 0;
    if (t->visit == 1) {
        mkc_error("circular dependency", t->name);
        return 1;
    }
    t->visit = 1;
    n = mkc_list_len((const char *const *)t->deps);
    t->dep_t = mkc_alloc((n + 1) * sizeof(*t->dep_t));
    for (i = 0; i < n; ++i) {
        mkc_target *d = mkc_resolve(t->deps[i], 0);
        t->dep_t[i] = d;
        if (d && mkc_collect(d, nodes)) return 1;
        if (!d && !mkc_file_exists(t->deps[i])) {
            fprintf(stderr, "mkc: no rule to make target '%s', needed by '%s'\n", t->deps[i], t->name);
            mkc_ctx.error = 1;
            return 1;
        }
    }
    t->visit = 2;
    mkc_nodes_push(nodes, t);
    return 0;
}
