#include "internal.h"

typedef enum {
    MKC_STEP_DONE,
    MKC_STEP_STARTED,
    MKC_STEP_FAILED
} mkc_step;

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

static void mkc_print_cmd(mkc_action_kind kind, char **argv)
{
    size_t i;
    if (kind == MKC_REMOVE) fputs("rm -f ", stdout);
    for (i = 0; argv[i]; ++i) {
        if (i) putchar(' ');
        mkc_print_arg(argv[i]);
    }
    putchar('\n');
    fflush(stdout);
}

static int mkc_remove_all(char **argv)
{
    size_t i;
    for (i = 0; argv[i]; ++i)
        if (mkc_remove_file(argv[i]) != 0) {
            fprintf(stderr, "mkc: cannot remove '%s'\n", argv[i]);
            return 1;
        }
    return 0;
}

static void mkc_fail(const mkc_target *t, int code)
{
    fprintf(stderr, "mkc: target '%s' failed (exit %d)\n", t->name, code);
}

/* Runs recipes of t in order. Returns STARTED when an asynchronous job was spawned
 * (*proc is set), DONE when every recipe finished, or FAILED (*code is set).
 */
static mkc_step mkc_advance(mkc_target *t, mkc_proc *proc, int *code)
{
    while (t->cur) {
        char **argv = mkc_expand(t, t->cur);
        int rc = 0;
        mkc_print_cmd(t->cur->kind, argv);
        if (!mkc_ctx.dry_run) {
            if (t->cur->kind == MKC_REMOVE) {
                rc = mkc_remove_all(argv);
            } else if (mkc_spawn(argv, proc) == 0) {
                mkc_free_list(argv);
                return MKC_STEP_STARTED;
            } else {
                rc = 2;
            }
        }
        mkc_free_list(argv);
        if (rc) {
            *code = rc;
            mkc_fail(t, rc);
            return MKC_STEP_FAILED;
        }
        t->cur = t->cur->next;
    }
    return MKC_STEP_DONE;
}

static int mkc_finish(mkc_target *t)
{
    mkc_fstat st = {0, 0};
    if (t->kind == MKC_FILE && !mkc_ctx.dry_run) {
        if (mkc_file_info(t->name, &st) != 0 || !st.exists) {
            fprintf(stderr, "mkc: recipe did not produce '%s'\n", t->name);
            return 1;
        }
        if (mkc_state_save(t)) return 2;
    }
    t->changed = 1;
    t->state = MKC_DONE;
    return 0;
}

/* Aliases forward their prerequisites: a consumer is dirty when any of them
 * changed, a phony recipe ran, or a file is newer than the consumer's output.
 */
static int mkc_dep_dirty(const mkc_target *d, const char *name, long long mtime)
{
    mkc_fstat st = {0, 0};
    size_t i;
    if (d) {
        if (d->changed || (d->kind == MKC_PHONY && d->recipes)) return 1;
        if (d->kind == MKC_PHONY) {
            for (i = 0; d->deps[i]; ++i)
                if (mkc_dep_dirty(d->dep_t[i], d->deps[i], mtime)) return 1;
            return 0;
        }
    }
    return mkc_file_info(name, &st) != 0 || !st.exists || st.mtime_ns > mtime;
}

static int mkc_dirty(const mkc_target *t)
{
    mkc_fstat st = {0, 0};
    size_t i;
    if (mkc_ctx.force || mkc_file_info(t->name, &st) != 0 || !st.exists) return 1;
    for (i = 0; t->deps[i]; ++i)
        if (mkc_dep_dirty(t->dep_t[i], t->deps[i], st.mtime_ns)) return 1;
    return !mkc_state_matches(t);
}

static int mkc_ready(const mkc_target *t)
{
    size_t i;
    for (i = 0; t->deps[i]; ++i)
        if (t->dep_t[i] && t->dep_t[i]->state != MKC_DONE) return 0;
    return 1;
}

static int mkc_alias_changed(const mkc_target *t)
{
    size_t i;
    for (i = 0; t->deps[i]; ++i)
        if (t->dep_t[i] && t->dep_t[i]->changed) return 1;
    return 0;
}

/* Scheduler: start every ready target, up to the job limit, then wait for any
 * job to finish. After a failure, no new work starts but running jobs complete.
 */
static int mkc_build(mkc_nodes *nodes)
{
    mkc_target **running = mkc_alloc(MKC_MAX_JOBS * sizeof(*running));
    mkc_proc *procs = mkc_alloc(MKC_MAX_JOBS * sizeof(*procs));
    mkc_proc proc = 0;
    mkc_step step;
    mkc_target *t;
    size_t i, idx, active = 0;
    int failed = 0, progress, status, code = 0;

    for (;;) {
        do {
            progress = 0;
            for (i = 0; i < nodes->n && !failed; ++i) {
                t = nodes->v[i];
                if (t->state != MKC_NEW || !mkc_ready(t)) continue;
                if (t->kind == MKC_PHONY && !t->recipes) {
                    t->changed = mkc_alias_changed(t);
                    t->state = MKC_DONE;
                    progress = 1;
                    continue;
                }
                if (t->kind == MKC_FILE && !mkc_dirty(t)) {
                    t->state = MKC_DONE;
                    progress = 1;
                    continue;
                }
                if (active == (size_t)mkc_ctx.jobs) continue;
                progress = 1;
                t->state = MKC_RUNNING;
                t->cur = t->recipes;
                if (t->kind == MKC_FILE && !mkc_ctx.dry_run && mkc_state_invalidate(t)) {
                    failed = 2;
                    break;
                }
                step = mkc_advance(t, &proc, &code);
                if (step == MKC_STEP_STARTED) {
                    running[active] = t;
                    procs[active++] = proc;
                } else if (step == MKC_STEP_FAILED) {
                    failed = code;
                } else {
                    failed = mkc_finish(t);
                }
            }
        } while (progress && !failed);

        if (!active) break;
        if (mkc_wait(procs, active, &idx, &status)) {
            failed = 2;
            break;
        }
        t = running[idx];
        running[idx] = running[active - 1];
        procs[idx] = procs[active - 1];
        --active;
        if (status) {
            mkc_fail(t, status);
            failed = status;
            continue;
        }
        if (failed) continue;
        t->cur = t->cur->next;
        step = mkc_advance(t, &proc, &code);
        if (step == MKC_STEP_STARTED) {
            running[active] = t;
            procs[active++] = proc;
        } else if (step == MKC_STEP_FAILED) {
            failed = code;
        } else {
            failed = mkc_finish(t);
        }
    }
    free(running);
    free(procs);
    return failed;
}
