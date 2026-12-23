/* SPDX-License-Identifier: MIT */
/* %m prints the caller's errno in file mode, also when the message triggers a roll */

#include <errno.h>
#include "check.h"
#include "log.h"

int main(void)
{
    const char *dir = test_dir();
    char path[PATH_MAX];
    int n;

    snprintf(path, sizeof(path), "%s/a.log", dir);
    CHECK(set_log_path(path) == 0, "set_log_path(%s)", path);
    set_log_roll_size(10);
    set_log_roll_count(0);

    log_info("first line, long enough to go over the roll size");

    errno = EACCES;
    log_info("rolled: %m");          /* rolls first */
    CHECK(errno == EACCES, "errno changed by logging: %d", errno);

    errno = EACCES;
    log_info("again: %m");

    n = count_lines(dir, strerror(EACCES));
    CHECK(n == 2, "%d of 2 lines show \"%s\"", n, strerror(EACCES));

    set_log_path(NULL);
    remove_dir(dir);
    CHECK_DONE();
}
