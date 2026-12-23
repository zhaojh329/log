/* SPDX-License-Identifier: MIT */
/* Minimal helpers for the log tests: each test is a program, exit 0 = pass */

#ifndef LOG_TEST_CHECK_H_
#define LOG_TEST_CHECK_H_

#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int check_failures;

#define CHECK(cond, ...)                                                    \
    do {                                                                    \
        if (!(cond)) {                                                      \
            fprintf(stderr, "%s:%d: CHECK(%s) failed: ", __FILE__, __LINE__, #cond); \
            fprintf(stderr, __VA_ARGS__);                                   \
            fputc('\n', stderr);                                            \
            check_failures++;                                               \
        }                                                                   \
    } while (0)

#define CHECK_DONE() return check_failures ? EXIT_FAILURE : EXIT_SUCCESS

/* A fresh, empty directory under $TMPDIR (or /tmp) */
static inline const char *test_dir(void)
{
    static char dir[PATH_MAX];
    const char *tmp = getenv("TMPDIR");

    snprintf(dir, sizeof(dir), "%s/logtest.XXXXXX", tmp && tmp[0] ? tmp : "/tmp");
    if (!mkdtemp(dir)) {
        perror("mkdtemp");
        exit(EXIT_FAILURE);
    }

    return dir;
}

/* Remove every regular file in dir (tests use flat directories) */
static inline void clear_dir(const char *dir)
{
    char path[PATH_MAX];
    struct dirent *e;
    DIR *dp = opendir(dir);

    if (!dp)
        return;

    while ((e = readdir(dp))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        unlink(path);
    }

    closedir(dp);
}

static inline void remove_dir(const char *dir)
{
    clear_dir(dir);
    rmdir(dir);
}

/* Number of rolled files of base in dir: "<base>.<digits>.<timestamp>" */
static inline int count_rolled(const char *dir, const char *base)
{
    size_t len = strlen(base);
    struct dirent *e;
    int n = 0;
    DIR *dp = opendir(dir);

    if (!dp)
        return -1;

    while ((e = readdir(dp)))
        if (!strncmp(e->d_name, base, len) && e->d_name[len] == '.' &&
            e->d_name[len + 1] >= '0' && e->d_name[len + 1] <= '9')
            n++;

    closedir(dp);

    return n;
}

/* Number of lines in all files of dir that contain needle */
static inline int count_lines(const char *dir, const char *needle)
{
    char path[PATH_MAX], line[1024];
    struct dirent *e;
    int n = 0;
    DIR *dp = opendir(dir);

    if (!dp)
        return -1;

    while ((e = readdir(dp))) {
        FILE *fp;

        if (e->d_name[0] == '.' && (!e->d_name[1] || (e->d_name[1] == '.' && !e->d_name[2])))
            continue;
        snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        if (!(fp = fopen(path, "r")))
            continue;
        while (fgets(line, sizeof(line), fp))
            if (strstr(line, needle))
                n++;
        fclose(fp);
    }

    closedir(dp);

    return n;
}

#endif
