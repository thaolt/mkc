#define MKC_VERSION "0.2.0"

#include <stddef.h>

typedef struct mkc_target mkc_target;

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
#define MKC_NOP ((mkc_action){MKC_EXEC, NULL})
#if defined(_WIN32)
#define MKC_SH(command) MKC_CMD("cmd", "/c", (command))
#else
#define MKC_SH(command) MKC_CMD("/bin/sh", "-c", (command))
#endif

void mkc_init(int argc, char **argv);
int mkc_run(void);
const char *mkc_var(const char *name, const char *fallback);
mkc_target *mkc_rule(const char *output, const char *const *deps, mkc_action action);
mkc_target *mkc_phony(const char *name, const char *const *deps, mkc_action action);
mkc_target *mkc_pattern(const char *pattern, const char *const *deps, mkc_action action);
void mkc_default(const char *name);
void mkc_add_action(mkc_target *target, mkc_action action);
