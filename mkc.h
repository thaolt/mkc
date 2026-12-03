/* The implementation uses POSIX.1-2008; include this header first. */
#if defined(MKC_IMPLEMENTATION) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#ifndef MKC_H
#define MKC_H

#define MKC_VERSION "0.1.0"

#include <stddef.h>

typedef struct mkc_rule mkc_rule;

typedef enum {
    MKC_EXEC,
    MKC_REMOVE
} mkc_action_kind;

typedef struct {
    mkc_action_kind kind;
    const char *const *argv;
} mkc_action;

/* Lists must be NULL-terminated; use NULL for an empty list. */
#define MKC_DEPS(...) ((const char *[]){__VA_ARGS__, NULL})
#define MKC_ARGS(...) ((const char *[]){__VA_ARGS__, NULL})
#define MKC_CMD(...) ((mkc_action){MKC_EXEC, MKC_ARGS(__VA_ARGS__)})
#define MKC_RM(...) ((mkc_action){MKC_REMOVE, MKC_ARGS(__VA_ARGS__)})
#define MKC_SH(command) MKC_CMD("/bin/sh", "-c", (command))

void mkc_init(int argc, char **argv);
int mkc_run(void);
const char *mkc_var(const char *name, const char *fallback);
mkc_rule *mkc_file(const char *output, const char *const *deps, mkc_action action);
mkc_rule *mkc_task(const char *name, const char *const *deps, mkc_action action);
mkc_rule *mkc_alias(const char *name, const char *const *deps);
void mkc_default(const char *name);
void mkc_add_action(mkc_rule *rule, mkc_action action);

#endif /* MKC_H */

#ifdef MKC_IMPLEMENTATION
#ifndef MKC_IMPLEMENTED
#define MKC_IMPLEMENTED

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sys/wait.h>
#include <stdint.h>

typedef enum {
    MKC_FILE,
    MKC_TASK,
    MKC_ALIAS
} mkc_rule_kind;

typedef struct mkc_recipe {
    mkc_action_kind kind;
    char **argv;
    struct mkc_recipe *next;
} mkc_recipe;

struct mkc_rule {
    char *name;
    char **deps;
    mkc_rule_kind kind;
    mkc_recipe *actions;
    mkc_recipe *last_action;
    struct mkc_rule *next;
    int visiting;
    int done;
    int changed;
};

/* Private build context. */
typedef struct {
    int argc;
    char **argv;
    int initialized;
    int error;
    int dry_run;
    int force;
    mkc_rule *first;
    mkc_rule *last;
    char *default_goal;
} mkc_context;

static mkc_context mkc_ctx;

/* The bootstrap creates ./mkc from ./mk.c in the project directory.
 * Use a one-shot environment flag so a newly compiled binary does not
 * recursively bootstrap (for example, if mk.c has a future timestamp).
 */
static void mkc_self_rebuild(int argc, char **argv)
{
    struct stat source, binary, invoked;
    char **args;
    int i;
    const char *bootstrapped = getenv("MKC_BOOTSTRAPPED");

    if (bootstrapped && strcmp(bootstrapped, "1") == 0) {
        if (unsetenv("MKC_BOOTSTRAPPED") != 0) {
            perror("mkc: unsetenv");
            exit(2);
        }
        return;
    }

    /* Do not rebuild a different project or a standalone executable. */
    if (argc < 1 || !argv || !argv[0] || !strchr(argv[0], '/'))
        return;

    if (stat("./mkc", &binary) != 0 ||
        stat(argv[0], &invoked) != 0 ||
        binary.st_dev != invoked.st_dev ||
        binary.st_ino != invoked.st_ino)
        return;

    if (stat("./mk.c", &source) != 0) {
        if (errno == ENOENT)
            return;
        perror("mkc: stat ./mk.c");
        exit(2);
    }

    if (source.st_mtime < binary.st_mtime)
        return;

    if (source.st_mtime == binary.st_mtime) {
#if defined(__APPLE__) && defined(__MACH__)
        if (source.st_mtimespec.tv_nsec <= binary.st_mtimespec.tv_nsec)
            return;
#else
        if (source.st_mtim.tv_nsec <= binary.st_mtim.tv_nsec)
            return;
#endif
    }

    args = calloc((size_t)argc + 2, sizeof(*args));
    if (!args) {
        fputs("mkc: out of memory\n", stderr);
        exit(2);
    }

    args[0] = "sh";
    args[1] = "./mk.c";
    for (i = 1; i < argc; ++i)
        args[i + 1] = argv[i];
    args[argc + 1] = NULL;

    fputs("mkc: mk.c changed; rebuilding...\n", stderr);
    fflush(stderr);

    execv("/bin/sh", args);

    perror("mkc: exec /bin/sh");
    free(args);
    exit(2);
}

void mkc_init(int argc, char **argv)
{
    mkc_self_rebuild(argc, argv);
    mkc_ctx.argc = argc;
    mkc_ctx.argv = argv;
    mkc_ctx.initialized = 1;
}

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
    char *p = mkc_alloc(strlen(s) + 1);
    strcpy(p, s);
    return p;
}

static char **mkc_copy_list(const char *const *list)
{
    size_t i, n = 0;
    char **copy;
    if (list) while (list[n]) ++n;
    copy = mkc_alloc((n + 1) * sizeof(*copy));
    for (i = 0; i < n; ++i) copy[i] = mkc_strdup(list[i]);
    return copy;
}

static void mkc_free_list(char **list)
{
    size_t i;
    for (i = 0; list && list[i]; ++i) free(list[i]);
    free(list);
}

static mkc_rule *mkc_find(const char *name)
{
    mkc_rule *r;
    for (r = mkc_ctx.first; r; r = r->next)
        if (strcmp(r->name, name) == 0) return r;
    return NULL;
}

static void mkc_error(const char *message, const char *name)
{
    fprintf(stderr, "mkc: %s: %s\n", message, name ? name : "(null)");
    mkc_ctx.error = 1;
}

void mkc_add_action(mkc_rule *rule, mkc_action action)
{
    mkc_recipe *a;
    if (!rule) return;
    if (rule->kind == MKC_ALIAS || !action.argv || !action.argv[0] ||
        !action.argv[0][0] ||
        (action.kind != MKC_EXEC && action.kind != MKC_REMOVE)) {
        mkc_error("invalid action for target", rule->name);
        return;
    }
    a = mkc_alloc(sizeof(*a));
    a->kind = action.kind;
    a->argv = mkc_copy_list(action.argv);
    if (rule->last_action) rule->last_action->next = a;
    else rule->actions = a;
    rule->last_action = a;
}

static mkc_rule *mkc_register(const char *name, const char *const *deps,
                              mkc_rule_kind kind)
{
    mkc_rule *r;
    if (!mkc_ctx.initialized || !name || !*name || mkc_find(name)) {
        mkc_error("invalid or duplicate target", name);
        return NULL;
    }
    r = mkc_alloc(sizeof(*r));
    r->name = mkc_strdup(name);
    r->deps = mkc_copy_list(deps);
    r->kind = kind;
    if (mkc_ctx.last) mkc_ctx.last->next = r;
    else mkc_ctx.first = r;
    mkc_ctx.last = r;
    return r;
}

mkc_rule *mkc_file(const char *output, const char *const *deps, mkc_action action)
{
    mkc_rule *r = mkc_register(output, deps, MKC_FILE);
    mkc_add_action(r, action);
    return r;
}

mkc_rule *mkc_task(const char *name, const char *const *deps, mkc_action action)
{
    mkc_rule *r = mkc_register(name, deps, MKC_TASK);
    mkc_add_action(r, action);
    return r;
}

mkc_rule *mkc_alias(const char *name, const char *const *deps)
{
    return mkc_register(name, deps, MKC_ALIAS);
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

/* Only NAME=value arguments with identifier names are assignments. */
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
    for (i = mkc_ctx.argc - 1; i > 0; --i) {
        const char *arg = mkc_ctx.argv[i];
        if (strncmp(arg, name, n) == 0 && arg[n] == '=') return arg + n + 1;
    }
    value = getenv(name);
    return value ? value : fallback;
}

static int mkc_newer(const struct stat *a, const struct stat *b)
{
    if (a->st_mtime != b->st_mtime) return a->st_mtime > b->st_mtime;
#if defined(__APPLE__) && defined(__MACH__)
    return a->st_mtimespec.tv_nsec > b->st_mtimespec.tv_nsec;
#else
    return a->st_mtim.tv_nsec > b->st_mtim.tv_nsec;
#endif
}

/* Validate the selected graph before executing any action. */
static int mkc_validate(mkc_rule *r)
{
    size_t i;
    struct stat st;
    if (r->visiting == 2) return 0;
    if (r->visiting == 1) {
        mkc_error("circular dependency", r->name);
        return 2;
    }
    r->visiting = 1;
    for (i = 0; r->deps[i]; ++i) {
        mkc_rule *dep = mkc_find(r->deps[i]);
        if (dep) {
            if (mkc_validate(dep)) return 2;
        } else if (stat(r->deps[i], &st) != 0) {
            fprintf(stderr, "mkc: missing dependency '%s' for '%s': %s\n",
                    r->deps[i], r->name, strerror(errno));
            return 2;
        }
    }
    r->visiting = 2;
    return 0;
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

static uint64_t mkc_fingerprint(mkc_rule *r)
{
    uint64_t h = UINT64_C(14695981039346656037);
    mkc_recipe *a;
    size_t i, n;
    h = mkc_hash_string(h, MKC_VERSION);
    h = mkc_hash_string(h, r->name);
    for (n = 0; r->deps[n]; ++n) {}
    h = mkc_hash_count(h, n);
    for (i = 0; i < n; ++i) h = mkc_hash_string(h, r->deps[i]);
    n = 0;
    for (a = r->actions; a; a = a->next) ++n;
    h = mkc_hash_count(h, n);
    for (a = r->actions; a; a = a->next) {
        h = mkc_hash_string(h, a->kind == MKC_EXEC ? "exec" : "remove");
        for (n = 0; a->argv[n]; ++n) {}
        h = mkc_hash_count(h, n);
        for (i = 0; i < n; ++i) h = mkc_hash_string(h, a->argv[i]);
    }
    return h;
}

static void mkc_state_path(mkc_rule *r, char path[40])
{
    uint64_t key = mkc_hash_string(UINT64_C(14695981039346656037), r->name);
    snprintf(path, 40, ".mkc/%016llx", (unsigned long long)key);
}

static int mkc_state_matches(mkc_rule *r)
{
    char path[40];
    unsigned long long signature;
    int ok;
    FILE *fp;
    mkc_state_path(r, path);
    fp = fopen(path, "r");
    if (!fp) return 0;
    ok = fscanf(fp, "%llx", &signature) == 1 &&
         signature == (unsigned long long)mkc_fingerprint(r);
    fclose(fp);
    return ok;
}

static int mkc_state_invalidate(mkc_rule *r)
{
    char path[40];
    mkc_state_path(r, path);
    if (unlink(path) != 0 && errno != ENOENT) {
        perror(path);
        return 2;
    }
    return 0;
}

static int mkc_state_save(mkc_rule *r)
{
    char path[40], tmp[] = ".mkc/.state.XXXXXX";
    int fd, ok;
    FILE *fp;
    if (mkdir(".mkc", 0777) != 0 && errno != EEXIST) {
        perror("mkc: mkdir .mkc");
        return 2;
    }
    fd = mkstemp(tmp);
    if (fd < 0) { perror("mkc: mkstemp"); return 2; }
    fp = fdopen(fd, "w");
    if (!fp) {
        perror("mkc: fdopen");
        close(fd);
        unlink(tmp);
        return 2;
    }
    ok = fprintf(fp, "%016llx\n", (unsigned long long)mkc_fingerprint(r)) > 0;
    if (fclose(fp) != 0) ok = 0;
    mkc_state_path(r, path);
    if (!ok || rename(tmp, path) != 0) {
        fprintf(stderr, "mkc: cannot save state for '%s'\n", r->name);
        unlink(tmp);
        return 2;
    }
    return 0;
}

static void mkc_print_arg(const char *arg)
{
    const char *p;
    if (*arg && strspn(arg, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./-+=:@%") == strlen(arg)) {
        fputs(arg, stdout);
        return;
    }
    putchar('\'');
    for (p = arg; *p; ++p) {
        if (*p == '\'') fputs("'\\''", stdout);
        else putchar(*p);
    }
    putchar('\'');
}

static int mkc_execute(mkc_recipe *a)
{
    size_t i;
    pid_t pid;
    int status;
    if (a->kind == MKC_REMOVE) fputs("rm -f ", stdout);
    for (i = 0; a->argv[i]; ++i) {
        if (i) putchar(' ');
        mkc_print_arg(a->argv[i]);
    }
    putchar('\n');
    fflush(stdout);
    if (mkc_ctx.dry_run) return 0;
    if (a->kind == MKC_REMOVE) {
        for (i = 0; a->argv[i]; ++i) {
            if (unlink(a->argv[i]) != 0 && errno != ENOENT) {
                perror(a->argv[i]);
                return 1;
            }
        }
        return 0;
    }
    pid = fork();
    if (pid < 0) { perror("mkc: fork"); return 2; }
    if (pid == 0) {
        execvp(a->argv[0], a->argv);
        perror(a->argv[0]);
        _exit(127);
    }
    while (waitpid(pid, &status, 0) < 0) {
        if (errno == EINTR) continue;
        perror("mkc: waitpid");
        return 2;
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return 1;
}

/* Aliases forward their dependencies; tasks always invalidate consumers. */
static int mkc_dependency_dirty(const char *name, const struct stat *output)
{
    mkc_rule *dep = mkc_find(name);
    struct stat st;
    size_t i;
    if (dep) {
        if (dep->changed || dep->kind == MKC_TASK) return 1;
        if (dep->kind == MKC_ALIAS) {
            for (i = 0; dep->deps[i]; ++i)
                if (mkc_dependency_dirty(dep->deps[i], output)) return 1;
            return 0;
        }
    }
    if (stat(name, &st) != 0) return 1;
    return mkc_newer(&st, output);
}

static int mkc_build_rule(mkc_rule *r)
{
    size_t i;
    struct stat output;
    mkc_recipe *a;
    int dirty, rc;
    if (r->done) return 0;
    for (i = 0; r->deps[i]; ++i) {
        mkc_rule *dep = mkc_find(r->deps[i]);
        if (dep) {
            rc = mkc_build_rule(dep);
            if (rc) return rc;
            if (dep->changed) r->changed = 1;
        }
    }
    if (r->kind == MKC_ALIAS) {
        r->done = 1;
        return 0;
    }
    dirty = mkc_ctx.force || r->kind == MKC_TASK;
    if (r->kind == MKC_FILE) {
        if (stat(r->name, &output) != 0) {
            if (errno != ENOENT) { perror(r->name); return 2; }
            dirty = 1;
        } else {
            for (i = 0; !dirty && r->deps[i]; ++i)
                dirty = mkc_dependency_dirty(r->deps[i], &output);
            if (!dirty) dirty = !mkc_state_matches(r);
        }
    }
    if (!dirty) {
        r->done = 1;
        return 0;
    }
    if (r->kind == MKC_FILE && !mkc_ctx.dry_run && mkc_state_invalidate(r))
        return 2;
    for (a = r->actions; a; a = a->next) {
        rc = mkc_execute(a);
        if (rc) {
            fprintf(stderr, "mkc: target '%s' failed (exit %d)\n", r->name, rc);
            return rc;
        }
    }
    if (r->kind == MKC_FILE && !mkc_ctx.dry_run) {
        if (stat(r->name, &output) != 0) {
            fprintf(stderr, "mkc: recipe did not produce '%s'\n", r->name);
            return 1;
        }
        if (mkc_state_save(r)) return 2;
    }
    r->changed = 1;
    r->done = 1;
    return 0;
}

static void mkc_cleanup(void)
{
    mkc_rule *r = mkc_ctx.first;
    while (r) {
        mkc_rule *next = r->next;
        mkc_recipe *a = r->actions;
        while (a) {
            mkc_recipe *anext = a->next;
            mkc_free_list(a->argv);
            free(a);
            a = anext;
        }
        mkc_free_list(r->deps);
        free(r->name);
        free(r);
        r = next;
    }
    free(mkc_ctx.default_goal);
    memset(&mkc_ctx, 0, sizeof(mkc_ctx));
}

static void mkc_usage(void)
{
    const char *name = mkc_ctx.argc > 0 && mkc_ctx.argv[0]
        ? mkc_ctx.argv[0] : "mkc";
    printf("mkc %s - Make with C.\n\n", MKC_VERSION);
    printf("Usage: %s [options] [target ...] [NAME=value ...]\n\n", name);
    puts("Options:");
    puts("  -h, --help       Show this help");
    puts("  -V, --version    Show mkc version");
    puts("  -n, --dry-run    Print actions without executing them");
    puts("  -B, --always-make  Rebuild file targets");
    puts("  --list           List registered targets");
}

int mkc_run(void)
{
    int i, count = 0, rc = 0, list = 0;
    mkc_rule **goals, *r;
    if (!mkc_ctx.initialized) {
        fputs("mkc: call mkc_init() before mkc_run()\n", stderr);
        return 2;
    }
    goals = mkc_alloc(((size_t)mkc_ctx.argc + 1) * sizeof(*goals));
    if (mkc_ctx.error) { rc = 2; goto done; }
    for (i = 1; i < mkc_ctx.argc; ++i) {
        const char *arg = mkc_ctx.argv[i];
        if (!strcmp(arg, "-h") || !strcmp(arg, "--help")) {
            mkc_usage();
            goto done;
        }
        if (!strcmp(arg, "-V") || !strcmp(arg, "--version")) {
            puts(MKC_VERSION);
            goto done;
        }
        if (!strcmp(arg, "-n") || !strcmp(arg, "--dry-run")) {
            mkc_ctx.dry_run = 1;
        } else if (!strcmp(arg, "-B") || !strcmp(arg, "--always-make")) {
            mkc_ctx.force = 1;
        } else if (!strcmp(arg, "--list")) {
            list = 1;
        } else if (mkc_assignment(arg)) {
            continue;
        } else {
            r = mkc_find(arg);
            if (!r) {
                mkc_error(*arg == '-' ? "unknown option" : "unknown target", arg);
                rc = 2;
                goto done;
            }
            goals[count++] = r;
        }
    }
    if (list) {
        for (r = mkc_ctx.first; r; r = r->next)
            printf("%s\n", r->name);
        goto done;
    }
    if (!count) {
        if (mkc_ctx.default_goal) {
            r = mkc_find(mkc_ctx.default_goal);
            if (!r) {
                mkc_error("unknown default target", mkc_ctx.default_goal);
                rc = 2;
                goto done;
            }
        } else {
            r = mkc_ctx.first;
        }
        if (r) goals[count++] = r;
    }
    for (i = 0; i < count; ++i) {
        rc = mkc_validate(goals[i]);
        if (rc) goto done;
    }
    for (i = 0; i < count; ++i) {
        rc = mkc_build_rule(goals[i]);
        if (rc) goto done;
    }
done:
    free(goals);
    mkc_cleanup();
    return rc;
}

#endif /* MKC_IMPLEMENTED */
#endif /* MKC_IMPLEMENTATION */
