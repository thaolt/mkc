/* The implementation uses POSIX.1-2008; include this header first. */
#if defined(MKC_IMPLEMENTATION) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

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
#include <stdlib.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>

/* Private build context. */
typedef struct {
    int argc;
    char **argv;
    int initialized;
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
