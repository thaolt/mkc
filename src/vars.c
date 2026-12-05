#include "internal.h"

static int mkc_assignment(const char *arg)
{
    const char *p = arg;
    if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || *p == '_'))
        return 0;
    for (++p; *p && *p != '='; ++p) {
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
              (*p >= '0' && *p <= '9') || *p == '_'))
            return 0;
    }
    return *p == '=';
}

const char *mkc_var(const char *name, const char *fallback)
{
    size_t n = strlen(name);
    int i;
    const char *value;
    if (mkc_ctx.argv)
        for (i = mkc_ctx.argc - 1; i > 0; --i) {
            const char *arg = mkc_ctx.argv[i];
            if (strncmp(arg, name, n) == 0 && arg[n] == '=') return arg + n + 1;
        }
    value = getenv(name);
    return value ? value : fallback;
}

/* Expand $@ $< $^ $* and $$ in every recipe word. A word exactly equal to
 * "$^" expands to one argument per prerequisite. Returns a fresh NULL-terminated list.
 */
static char **mkc_expand(const mkc_target *t, const mkc_recipe *r)
{
    mkc_list out = {0};
    size_t i, k;
    for (i = 0; r->argv[i]; ++i) {
        const char *p = r->argv[i];
        mkc_str s = {0};
        if (strcmp(p, "$^") == 0) {
            for (k = 0; t->deps[k]; ++k) mkc_list_push(&out, mkc_strdup(t->deps[k]));
            continue;
        }
        for (; *p; ++p) {
            if (*p != '$' || !p[1]) {
                mkc_str_addc(&s, *p);
                continue;
            }
            switch (p[1]) {
            case '$':
                mkc_str_addc(&s, '$');
                break;
            case '@':
                mkc_str_add(&s, t->name, strlen(t->name));
                break;
            case '*':
                if (t->stem) mkc_str_add(&s, t->stem, strlen(t->stem));
                break;
            case '<':
                if (t->deps[0]) mkc_str_add(&s, t->deps[0], strlen(t->deps[0]));
                break;
            case '^':
                for (k = 0; t->deps[k]; ++k) {
                    if (k) mkc_str_addc(&s, ' ');
                    mkc_str_add(&s, t->deps[k], strlen(t->deps[k]));
                }
                break;
            default:
                mkc_str_addc(&s, '$');
                continue;
            }
            ++p;
        }
        mkc_list_push(&out, s.s ? s.s : mkc_strdup(""));
    }
    mkc_list_push(&out, NULL);
    return out.v;
}
