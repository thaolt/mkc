#ifndef MKC_H
#define MKC_H

#define MKC_VERSION "0.1.0"

void mkc_init(int argc, char **argv);
int mkc_run(void);

#endif /* MKC_H */

#ifdef MKC_IMPLEMENTATION
#ifndef MKC_IMPLEMENTED
#define MKC_IMPLEMENTED

#include <stdio.h>
#include <string.h>

/* Private build context. */
typedef struct {
    int argc;
    char **argv;
    int initialized;
} mkc_context;

static mkc_context mkc_ctx;

void mkc_init(int argc, char **argv)
{
    mkc_ctx.argc = argc;
    mkc_ctx.argv = argv;
    mkc_ctx.initialized = 1;
}

static void mkc_usage(void)
{
    const char *name = mkc_ctx.argc > 0 && mkc_ctx.argv[0]
        ? mkc_ctx.argv[0] : "mkc";

    printf("mkc %s - Make with C.\n\n", MKC_VERSION);
    printf("Usage: %s [options]\n\n", name);

    puts("Options:");
    puts("  -h, --help       Show this help");
    puts("  -V, --version    Show mkc version");
}

int mkc_run(void)
{
    int i;

    if (!mkc_ctx.initialized) {
        fputs("mkc: call mkc_init() before mkc_run()\n", stderr);
        return 2;
    }

    for (i = 1; i < mkc_ctx.argc; ++i) {
        const char *arg = mkc_ctx.argv[i];

        if (!strcmp(arg, "-h") || !strcmp(arg, "--help")) {
            mkc_usage();
            return 0;
        }

        if (!strcmp(arg, "-V") || !strcmp(arg, "--version")) {
            puts(MKC_VERSION);
            return 0;
        }

        fprintf(stderr, "mkc: unsupported argument: %s\n", arg);
        return 2;
    }

    /* TODO: validate the dependency graph and execute targets. */
    return 0;
}

#endif /* MKC_IMPLEMENTED */
#endif /* MKC_IMPLEMENTATION */
