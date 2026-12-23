/* SPDX-License-Identifier: MIT */
/*
 * The log file is kept open: rolling keeps its inode (so tail -f follows it),
 * and it is reopened when renamed or deleted, or when the path changes.
 */

#include <sys/stat.h>
#include "check.h"
#include "log.h"

static ino_t inode(const char *path)
{
    struct stat st;

    return stat(path, &st) ? 0 : st.st_ino;
}

/* the library checks the path at most once a second */
static void wait_for_check(void)
{
    usleep(1100 * 1000);
}

int main(void)
{
    const char *dir = test_dir();
    char path[PATH_MAX], moved[PATH_MAX], other[PATH_MAX];
    ino_t first;
    int i;

    snprintf(path, sizeof(path), "%s/a.log", dir);
    snprintf(moved, sizeof(moved), "%s/moved.log", dir);
    snprintf(other, sizeof(other), "%s/b.log", dir);

    CHECK(set_log_path(path) == 0, "set_log_path");
    set_log_roll_size(200);
    set_log_roll_count(0);

    log_info("first");
    first = inode(path);
    for (i = 0; i < 20; i++)
        log_info("filler %d ....................................", i);
    CHECK(count_rolled(dir, "a.log") > 0, "no roll happened");
    CHECK(inode(path) == first, "rolling replaced the active file");

    unlink(path);
    wait_for_check();
    log_info("after rm");
    CHECK(inode(path) != 0, "not recreated after rm");
    CHECK(count_lines(dir, "after rm") == 1, "\"after rm\" not logged once");

    rename(path, moved);
    wait_for_check();
    log_info("after rename");
    CHECK(inode(path) != 0, "no new file after rename");
    CHECK(count_lines(dir, "after rename") == 1, "\"after rename\" not logged once");

    CHECK(set_log_path(other) == 0, "set_log_path(other)");
    log_info("to other");
    CHECK(inode(other) != 0, "did not switch to the new path");

    set_log_path(NULL);
    remove_dir(dir);
    CHECK_DONE();
}
