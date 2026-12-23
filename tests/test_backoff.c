/* SPDX-License-Identifier: MIT */
/*
 * A failed roll is not retried on every message (which would scan the log
 * directory each time), and rolling resumes after the retry interval.
 *
 * Linked with -Wl,--wrap=opendir to count directory scans, and log.c is
 * built with LOG_ROLL_RETRY_INTERVAL=1 for the tests.
 */

#include <sys/types.h>
#include "check.h"
#include "log.h"

DIR *__real_opendir(const char *name);

static int scans;

DIR *__wrap_opendir(const char *name)
{
    scans++;
    return __real_opendir(name);
}

int main(void)
{
    const char *dir = test_dir();
    char path[PATH_MAX], blocker[PATH_MAX];
    FILE *fp;
    int i, rolled;

    snprintf(path, sizeof(path), "%s/a.log", dir);
    CHECK(set_log_path(path) == 0, "set_log_path");
    set_log_roll_size(100);
    set_log_roll_count(0);

    /* the highest sequence number is taken, so no roll can succeed */
    snprintf(blocker, sizeof(blocker), "%s/a.log.4294967295.x", dir);
    fp = fopen(blocker, "w");
    CHECK(fp != NULL, "create %s", blocker);
    if (fp)
        fclose(fp);

    for (i = 0; i < 5; i++)
        log_info("fill %d ..............................", i);

    scans = 0;
    for (i = 0; i < 1000; i++)
        log_info("blocked %d", i);
    CHECK(scans <= 1, "%d directory scans for 1000 messages after a failed roll", scans);
    CHECK(count_lines(dir, "blocked") == 1000, "messages lost while rolling failed");

    /* unblock: after the retry interval, rolling works again */
    unlink(blocker);
    rolled = count_rolled(dir, "a.log");
    sleep(LOG_ROLL_RETRY_INTERVAL + 1);
    log_info("after wait");
    CHECK(count_rolled(dir, "a.log") == rolled + 1, "rolling did not resume");

    set_log_path(NULL);
    remove_dir(dir);
    CHECK_DONE();
}
