#include "internal.h"

#if !defined(_WIN32)
#include <sys/stat.h>
#include <unistd.h>

static void mkc_self_rebuild(int argc, char **argv)
{
    struct stat binary, invoked;
    mkc_fstat source = {0, 0}, built = {0, 0};
    char **args;
    int i;

    /* Do not rebuild a different project or a standalone executable. */
    if (argc < 1 || !argv || !argv[0] || !strchr(argv[0], '/'))
        return;

    if (stat("./mkc", &binary) != 0 || stat(argv[0], &invoked) != 0 ||
        binary.st_dev != invoked.st_dev || binary.st_ino != invoked.st_ino)
        return;

    if (mkc_file_info("./mkc.cmd", &source) != 0 || mkc_file_info("./mkc", &built) != 0) {
        fputs("mkc: cannot stat ./mkc.cmd\n", stderr);
        exit(2);
    }
    if (!source.exists || source.mtime_ns <= built.mtime_ns)
        return;

    args = mkc_alloc(((size_t)argc + 2) * sizeof(*args));
    args[0] = "sh";
    args[1] = "./mkc.cmd";
    for (i = 1; i < argc; ++i)
        args[i + 1] = argv[i];
    args[argc + 1] = NULL;

    fputs("mkc: mkc.cmd changed; rebuilding...\n", stderr);
    fflush(stderr);

    execv("/bin/sh", args);

    perror("mkc: exec /bin/sh");
    exit(2);
}
#else
static void mkc_self_rebuild(int argc, char **argv)
{
    (void)argc;
    (void)argv;
}
#endif
