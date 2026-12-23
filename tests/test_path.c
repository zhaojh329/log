/* SPDX-License-Identifier: MIT */
/* Which log paths set_log_path() accepts, and that rolling works for the accepted ones */

#include <sys/stat.h>
#include "check.h"
#include "log.h"

static const char *dir;

static void expect(const char *rel, int ok)
{
    char path[PATH_MAX];
    int ret, i;

    /* absolute below dir, unless rel is meant to be relative */
    if (rel[0] == '=')
        snprintf(path, sizeof(path), "%s", rel + 1);
    else
        snprintf(path, sizeof(path), "%s/%s", dir, rel);

    ret = set_log_path(path);
    CHECK((ret == 0) == ok, "set_log_path(\"%s\") returned %d, expected %s", path, ret,
          ok ? "success" : "failure");

    if (ret == 0 && ok) {
        set_log_roll_size(50);
        set_log_roll_count(0);
        for (i = 0; i < 4; i++)
            log_info("roll check %d ................................", i);
    }
}

int main(void)
{
    char sub[PATH_MAX];

    dir = test_dir();
    CHECK(chdir(dir) == 0, "chdir");
    snprintf(sub, sizeof(sub), "%s/sub", dir);
    mkdir(sub, 0755);

    /* accepted */
    expect(".hidden.log", 1);
    expect("app..log", 1);
    expect("./dot.log", 1);
    expect("/dbl.log", 1);          /* "<dir>//dbl.log" */
    expect("...", 1);
    expect("=./rel.log", 1);
    expect("=plain.log", 1);
    expect("sub/nested.log", 1);

    /* rejected */
    expect("../up.log", 0);
    expect("sub/../x.log", 0);
    expect("=../up.log", 0);
    expect("sub/..", 0);
    expect(".", 0);
    expect("sub/", 0);
    expect("=/", 0);
    expect("=.", 0);
    expect("=..", 0);
    expect("missing/a.log", 0);

    if (geteuid() != 0) {           /* root can write anywhere */
        char ro[PATH_MAX];

        snprintf(ro, sizeof(ro), "%s/ro", dir);
        mkdir(ro, 0555);
        expect("ro/a.log", 0);
        rmdir(ro);
    }

    /* rolling worked for every accepted name */
    CHECK(count_rolled(dir, ".hidden.log") == 3, ".hidden.log");
    CHECK(count_rolled(dir, "app..log") == 3, "app..log");
    CHECK(count_rolled(dir, "dot.log") == 3, "dot.log");
    CHECK(count_rolled(dir, "dbl.log") == 3, "dbl.log");
    CHECK(count_rolled(dir, "...") == 3, "...");
    CHECK(count_rolled(dir, "rel.log") == 3, "rel.log");
    CHECK(count_rolled(dir, "plain.log") == 3, "plain.log");
    CHECK(count_rolled(sub, "nested.log") == 3, "nested.log");

    set_log_path(NULL);
    remove_dir(sub);
    remove_dir(dir);
    CHECK_DONE();
}
