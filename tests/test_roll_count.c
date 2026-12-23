/* SPDX-License-Identifier: MIT */
/* set_log_roll_count(): 0 keeps every rolled file, N keeps N, negative means the default (10) */

#include "check.h"
#include "log.h"

static int rolled_with_count(const char *dir, int count)
{
    char path[PATH_MAX];
    int i;

    clear_dir(dir);
    snprintf(path, sizeof(path), "%s/a.log", dir);

    CHECK(set_log_path(path) == 0, "set_log_path(%s)", path);
    set_log_roll_size(1);           /* every message rolls the previous one */
    set_log_roll_count(count);

    for (i = 0; i < 15; i++)
        log_info("line %d", i);

    return count_rolled(dir, "a.log");
}

int main(void)
{
    const char *dir = test_dir();
    int n;

    n = rolled_with_count(dir, 0);
    CHECK(n == 14, "count 0 kept %d rolled files, expected all 14", n);

    n = rolled_with_count(dir, 3);
    CHECK(n == 3, "count 3 kept %d rolled files", n);

    n = rolled_with_count(dir, -1);
    CHECK(n == 10, "count -1 kept %d rolled files, expected the default 10", n);

    set_log_path(NULL);
    remove_dir(dir);
    CHECK_DONE();
}
