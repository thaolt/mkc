#include "internal.h"

static void mkc_state_path(const mkc_target *t, char path[40])
{
    uint64_t key = mkc_hash_string(MKC_FNV_BASIS, t->name);
    snprintf(path, 40, ".mkc/%016llx", (unsigned long long)key);
}

static uint64_t mkc_fingerprint(const mkc_target *t)
{
    uint64_t h = MKC_FNV_BASIS;
    mkc_recipe *a;
    size_t i, n;
    h = mkc_hash_string(h, MKC_VERSION);
    h = mkc_hash_string(h, t->name);
    n = mkc_list_len((const char *const *)t->deps);
    h = mkc_hash_count(h, n);
    for (i = 0; i < n; ++i) h = mkc_hash_string(h, t->deps[i]);
    n = 0;
    for (a = t->recipes; a; a = a->next) ++n;
    h = mkc_hash_count(h, n);
    for (a = t->recipes; a; a = a->next) {
        h = mkc_hash_string(h, a->kind == MKC_EXEC ? "exec" : "remove");
        n = mkc_list_len((const char *const *)a->argv);
        h = mkc_hash_count(h, n);
        for (i = 0; i < n; ++i) h = mkc_hash_string(h, a->argv[i]);
    }
    return h;
}

static int mkc_state_matches(const mkc_target *t)
{
    char path[40];
    unsigned long long signature;
    int ok;
    FILE *fp;
    mkc_state_path(t, path);
    fp = fopen(path, "r");
    if (!fp) return 0;
    ok = fscanf(fp, "%llx", &signature) == 1 &&
         signature == (unsigned long long)mkc_fingerprint(t);
    fclose(fp);
    return ok;
}

static int mkc_state_invalidate(const mkc_target *t)
{
    char path[40];
    mkc_state_path(t, path);
    return mkc_remove_file(path);
}

static int mkc_state_save(const mkc_target *t)
{
    char path[40], tmp[48];
    FILE *fp;
    int ok;
    mkc_state_path(t, path);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (mkc_make_dir(".mkc") != 0) {
        fputs("mkc: cannot create .mkc\n", stderr);
        return 2;
    }
    fp = fopen(tmp, "w");
    if (!fp) {
        perror(tmp);
        return 2;
    }
    ok = fprintf(fp, "%016llx\n", (unsigned long long)mkc_fingerprint(t)) > 0;
    if (fclose(fp) != 0) ok = 0;
    if (!ok || mkc_rename_file(tmp, path) != 0) {
        fprintf(stderr, "mkc: cannot save state for '%s'\n", t->name);
        mkc_remove_file(tmp);
        return 2;
    }
    return 0;
}
