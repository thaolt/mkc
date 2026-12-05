#include "internal.h"

static void mkc_usage(void)
{
    const char *name = mkc_ctx.argc > 0 && mkc_ctx.argv[0] ? mkc_ctx.argv[0] : "mkc";
    printf("mkc %s - Make with C.\n\n", MKC_VERSION);
    printf("Usage: %s [options] [target ...] [NAME=value ...]\n\n", name);
    puts("Options:");
    puts("  -h, --help          Show this help");
    puts("  -V, --version       Show mkc version");
    puts("  -n, --dry-run       Print commands without executing them");
    puts("  -B, --always-make   Rebuild all targets");
    puts("  -C DIR              Change to DIR before doing anything");
    puts("  -j N, --jobs N      Run up to N recipes in parallel (1-64)");
    puts("  --list              List registered targets");
}

static void mkc_set_jobs(const char *s)
{
    char *end;
    long n = strtol(s, &end, 10);
    if (*s == '\0' || *end != '\0' || n < 1 || n > MKC_MAX_JOBS)
        mkc_error("invalid job count", s);
    else
        mkc_ctx.jobs = (int)n;
}

static void mkc_cleanup(void)
{
    mkc_target *t = mkc_ctx.first, *next;
    while (t) {
        next = t->next;
        mkc_free_target(t);
        t = next;
    }
    free(mkc_ctx.default_goal);
    memset(&mkc_ctx, 0, sizeof(mkc_ctx));
}

void mkc_init(int argc, char **argv)
{
    int i;
    mkc_self_rebuild(argc, argv);
    mkc_ctx.argc = argc;
    mkc_ctx.argv = argv;
    mkc_ctx.jobs = 1;
    mkc_ctx.initialized = 1;
    for (i = 1; i + 1 < argc; ++i) {
        if (strcmp(argv[i], "-C") != 0) continue;
        if (mkc_change_dir(argv[i + 1]) != 0) {
            fprintf(stderr, "mkc: cannot change directory to '%s'\n", argv[i + 1]);
            exit(2);
        }
        break;
    }
}

int mkc_run(void)
{
    int i, rc = 0, list = 0;
    mkc_list goals = {0};
    mkc_nodes nodes = {0};
    mkc_target *t;
    size_t g;

    if (!mkc_ctx.initialized) {
        fputs("mkc: call mkc_init() before mkc_run()\n", stderr);
        return 2;
    }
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
        if (!strcmp(arg, "-n") || !strcmp(arg, "--dry-run"))
            mkc_ctx.dry_run = 1;
        else if (!strcmp(arg, "-B") || !strcmp(arg, "--always-make"))
            mkc_ctx.force = 1;
        else if (!strcmp(arg, "--list"))
            list = 1;
        else if (!strcmp(arg, "-C"))
            ++i;
        else if (!strcmp(arg, "-j") || !strcmp(arg, "--jobs")) {
            if (++i < mkc_ctx.argc) mkc_set_jobs(mkc_ctx.argv[i]);
            else mkc_error("missing job count", arg);
        } else if (!strncmp(arg, "-j", 2))
            mkc_set_jobs(arg + 2);
        else if (!mkc_assignment(arg)) {
            if (*arg == '-') mkc_error("unknown option", arg);
            else mkc_list_push(&goals, mkc_strdup(arg));
        }
        if (mkc_ctx.error) {
            rc = 2;
            goto done;
        }
    }
    if (list) {
        for (t = mkc_ctx.first; t; t = t->next)
            if (t->kind != MKC_PATTERN) printf("%s\n", t->name);
        goto done;
    }
    if (!goals.n) {
        if (mkc_ctx.default_goal) {
            mkc_list_push(&goals, mkc_strdup(mkc_ctx.default_goal));
        } else {
            for (t = mkc_ctx.first; t; t = t->next)
                if (t->kind != MKC_PATTERN) {
                    mkc_list_push(&goals, mkc_strdup(t->name));
                    break;
                }
        }
    }
    for (g = 0; g < goals.n; ++g) {
        t = mkc_resolve(goals.v[g], 0);
        if (!t) {
            if (!mkc_file_exists(goals.v[g])) {
                mkc_error("no rule to make target", goals.v[g]);
                rc = 2;
                goto done;
            }
            continue;
        }
        if (mkc_collect(t, &nodes)) {
            rc = 2;
            goto done;
        }
    }
    rc = mkc_build(&nodes);

done:
    for (g = 0; g < goals.n; ++g) free(goals.v[g]);
    free(goals.v);
    free(nodes.v);
    mkc_cleanup();
    return rc;
}
