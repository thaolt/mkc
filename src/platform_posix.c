#include "internal.h"

#if !defined(_WIN32)
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static int mkc_file_info(const char *path, mkc_fstat *out)
{
    struct stat st;
    out->exists = 0;
    out->mtime_ns = 0;
    if (stat(path, &st) != 0)
        return (errno == ENOENT || errno == ENOTDIR) ? 0 : -1;
    out->exists = 1;
#if defined(__APPLE__)
    out->mtime_ns = (long long)st.st_mtimespec.tv_sec * 1000000000LL + st.st_mtimespec.tv_nsec;
#else
    out->mtime_ns = (long long)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec;
#endif
    return 0;
}

static int mkc_make_dir(const char *path)
{
    return (mkdir(path, 0777) == 0 || errno == EEXIST) ? 0 : -1;
}

static int mkc_remove_file(const char *path)
{
    return (unlink(path) == 0 || errno == ENOENT) ? 0 : -1;
}

static int mkc_rename_file(const char *from, const char *to)
{
    return rename(from, to) == 0 ? 0 : -1;
}

static int mkc_change_dir(const char *path)
{
    return chdir(path) == 0 ? 0 : -1;
}

static int mkc_spawn(char *const *argv, mkc_proc *proc)
{
    pid_t pid = fork();
    if (pid < 0) {
        perror("mkc: fork");
        return -1;
    }
    if (pid == 0) {
        execvp(argv[0], argv);
        perror(argv[0]);
        _exit(127);
    }
    *proc = (mkc_proc)pid;
    return 0;
}

static int mkc_wait(const mkc_proc *procs, size_t n, size_t *index, int *status)
{
    int st;
    pid_t pid;
    size_t i;
    for (;;) {
        pid = waitpid(-1, &st, 0);
        if (pid < 0) {
            if (errno == EINTR) continue;
            perror("mkc: waitpid");
            return -1;
        }
        for (i = 0; i < n && procs[i] != (mkc_proc)pid; ++i) {}
        if (i == n) continue;
        *index = i;
        if (WIFEXITED(st))
            *status = WEXITSTATUS(st);
        else if (WIFSIGNALED(st))
            *status = 128 + WTERMSIG(st);
        else
            *status = 1;
        return 0;
    }
}
#endif
