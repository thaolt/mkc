#include <stddef.h>
#include <stdint.h>

typedef intptr_t mkc_proc;

typedef struct {
    int exists;
    long long mtime_ns;
} mkc_fstat;

static int mkc_file_info(const char *path, mkc_fstat *out);
static int mkc_make_dir(const char *path);
static int mkc_remove_file(const char *path);
static int mkc_rename_file(const char *from, const char *to);
static int mkc_change_dir(const char *path);
static int mkc_spawn(char *const *argv, mkc_proc *proc);
static int mkc_wait(const mkc_proc *procs, size_t n, size_t *index, int *status);
