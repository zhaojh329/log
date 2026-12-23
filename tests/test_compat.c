/* SPDX-License-Identifier: MIT */
/*
 * Code written against the original names keeps building (with -Werror)
 * and working. lua-eco uses the library this way.
 */

#include "check.h"
#include "log.h"

static void log_with_location(int priority, const char *file, int line, const char *msg)
{
    if (priority > __log_level__)
        return;

    ___log(file, line, priority, "%s", msg);
}

int main(void)
{
    const char *dir = test_dir();
    char path[PATH_MAX];

    snprintf(path, sizeof(path), "%s/a.log", dir);
    CHECK(set_log_path(path) == 0, "set_log_path");

    set_log_flags(LOG_FLAG_LF | LOG_FLAG_FILE);
    CHECK(__log_flags__ & LOG_FLAG_FILE, "__log_flags__ does not reflect set_log_flags()");

    __log_level__ = LOG_DEBUG;
    log_with_location(LOG_DEBUG, "script.lua", 42, "from script");
    CHECK(count_lines(dir, "(script.lua: 42) from script") == 1, "___log() with own location");

    CHECK(!strcmp(__FILENAME__, "test_compat.c"), "__FILENAME__ is \"%s\"", __FILENAME__);

    set_log_path(NULL);
    remove_dir(dir);
    CHECK_DONE();
}
