#include "internal.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

static int mkc_file_info(const char *path, mkc_fstat *out)
{
    WIN32_FILE_ATTRIBUTE_DATA d;
    ULARGE_INTEGER t;
    DWORD err;
    out->exists = 0;
    out->mtime_ns = 0;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &d)) {
        err = GetLastError();
        return (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) ? 0 : -1;
    }
    t.LowPart = d.ftLastWriteTime.dwLowDateTime;
    t.HighPart = d.ftLastWriteTime.dwHighDateTime;
    out->exists = 1;
    out->mtime_ns = ((long long)t.QuadPart - 116444736000000000LL) * 100;
    return 0;
}

static int mkc_make_dir(const char *path)
{
    DWORD err;
    if (CreateDirectoryA(path, NULL)) return 0;
    err = GetLastError();
    return err == ERROR_ALREADY_EXISTS ? 0 : -1;
}

static int mkc_remove_file(const char *path)
{
    DWORD err;
    if (DeleteFileA(path)) return 0;
    err = GetLastError();
    return (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) ? 0 : -1;
}

static int mkc_rename_file(const char *from, const char *to)
{
    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) ? 0 : -1;
}

static int mkc_change_dir(const char *path)
{
    return SetCurrentDirectoryA(path) ? 0 : -1;
}

/* Quote one argument using the MSVCRT command-line rules. */
static void mkc_quote_arg(mkc_str *s, const char *arg)
{
    const char *p;
    size_t bs, i;
    int quote = !*arg;
    for (p = arg; *p; ++p)
        if (*p == ' ' || *p == '\t' || *p == '"') quote = 1;
    if (!quote) {
        mkc_str_add(s, arg, strlen(arg));
        return;
    }
    mkc_str_addc(s, '"');
    for (p = arg;;) {
        for (bs = 0; *p == '\\'; ++p) ++bs;
        if (!*p) {
            for (i = 0; i < bs * 2; ++i) mkc_str_addc(s, '\\');
            break;
        }
        if (*p == '"') {
            for (i = 0; i < bs * 2 + 1; ++i) mkc_str_addc(s, '\\');
            mkc_str_addc(s, '"');
        } else {
            for (i = 0; i < bs; ++i) mkc_str_addc(s, '\\');
            mkc_str_addc(s, *p);
        }
        ++p;
    }
    mkc_str_addc(s, '"');
}

static int mkc_spawn(char *const *argv, mkc_proc *proc)
{
    mkc_str cmd = {0};
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    size_t i;
    for (i = 0; argv[i]; ++i) {
        if (i) mkc_str_addc(&cmd, ' ');
        mkc_quote_arg(&cmd, argv[i]);
    }
    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = sizeof(si);
    if (!CreateProcessA(NULL, cmd.s, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        fprintf(stderr, "mkc: cannot run '%s' (error %lu)\n", argv[0], (unsigned long)GetLastError());
        free(cmd.s);
        return -1;
    }
    free(cmd.s);
    CloseHandle(pi.hThread);
    *proc = (mkc_proc)pi.hProcess;
    return 0;
}

static int mkc_wait(const mkc_proc *procs, size_t n, size_t *index, int *status)
{
    HANDLE h[MAXIMUM_WAIT_OBJECTS];
    DWORD r, code = 1;
    size_t i;
    if (n == 0 || n > MAXIMUM_WAIT_OBJECTS) return -1;
    for (i = 0; i < n; ++i) h[i] = (HANDLE)procs[i];
    r = WaitForMultipleObjects((DWORD)n, h, FALSE, INFINITE);
    if (r < WAIT_OBJECT_0 || r >= WAIT_OBJECT_0 + n) return -1;
    i = r - WAIT_OBJECT_0;
    GetExitCodeProcess(h[i], &code);
    CloseHandle(h[i]);
    *index = i;
    *status = (int)code;
    return 0;
}
#endif
