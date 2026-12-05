#include "internal.h"

static mkc_target *mkc_find(const char *name)
{
    mkc_target *t;
    for (t = mkc_ctx.first; t; t = t->next)
        if (t->kind != MKC_PATTERN && strcmp(t->name, name) == 0) return t;
    return NULL;
}

static void mkc_link(mkc_target *t)
{
    if (mkc_ctx.last) mkc_ctx.last->next = t;
    else mkc_ctx.first = t;
    mkc_ctx.last = t;
}

static mkc_target *mkc_register(const char *name, const char *const *deps, mkc_kind kind)
{
    mkc_target *t;
    if (!mkc_ctx.initialized || !name || !*name || mkc_find(name)) {
        mkc_error("invalid or duplicate target", name);
        return NULL;
    }
    t = mkc_alloc(sizeof(*t));
    t->name = mkc_strdup(name);
    t->deps = mkc_copy_list(deps);
    t->kind = kind;
    mkc_link(t);
    return t;
}

static void mkc_free_target(mkc_target *t)
{
    mkc_recipe *r = t->recipes, *next;
    while (r) {
        next = r->next;
        mkc_free_list(r->argv);
        free(r);
        r = next;
    }
    mkc_free_list(t->deps);
    free(t->dep_t);
    free(t->stem);
    free(t->name);
    free(t);
}

void mkc_add_action(mkc_target *t, mkc_action action)
{
    mkc_recipe *r;
    if (!t) return;
    if (!action.argv) {
        if (t->kind == MKC_FILE) mkc_error("file target needs a recipe", t->name);
        return;
    }
    if (!action.argv[0] || !action.argv[0][0] ||
        (action.kind != MKC_EXEC && action.kind != MKC_REMOVE)) {
        mkc_error("invalid action for target", t->name);
        return;
    }
    r = mkc_alloc(sizeof(*r));
    r->kind = action.kind;
    r->argv = mkc_copy_list(action.argv);
    if (t->last) t->last->next = r;
    else t->recipes = r;
    t->last = r;
}

mkc_target *mkc_rule(const char *output, const char *const *deps, mkc_action action)
{
    mkc_target *t = mkc_register(output, deps, MKC_FILE);
    mkc_add_action(t, action);
    return t;
}

mkc_target *mkc_phony(const char *name, const char *const *deps, mkc_action action)
{
    mkc_target *t = mkc_register(name, deps, MKC_PHONY);
    mkc_add_action(t, action);
    return t;
}

mkc_target *mkc_pattern(const char *pattern, const char *const *deps, mkc_action action)
{
    const char *pct;
    mkc_target *t;
    if (!pattern || !(pct = strchr(pattern, '%')) || strchr(pct + 1, '%')) {
        mkc_error("pattern needs exactly one '%'", pattern);
        return NULL;
    }
    t = mkc_register(pattern, deps, MKC_PATTERN);
    mkc_add_action(t, action);
    return t;
}

void mkc_default(const char *name)
{
    if (!name || !*name) {
        mkc_error("invalid default target", name);
        return;
    }
    free(mkc_ctx.default_goal);
    mkc_ctx.default_goal = mkc_strdup(name);
}
