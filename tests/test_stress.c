/* SPDX-License-Identifier: MIT */
/*
 * Several processes with several threads each log numbered lines while the
 * file rolls every 4 KiB. Every line must end up in exactly one file.
 */

#include <pthread.h>
#include <sys/wait.h>
#include "check.h"
#include "log.h"

#define PROCS   4
#define THREADS 4
#define LINES   1000

static int proc;

static void *worker(void *arg)
{
    long t = (long)arg;
    int i;

    for (i = 0; i < LINES; i++)
        log_info("stress p%d t%ld n%d", proc, t, i);

    return NULL;
}

int main(void)
{
    static unsigned char seen[PROCS * THREADS * LINES];
    const char *dir = test_dir();
    char path[PATH_MAX], line[512];
    struct dirent *e;
    int total = 0, dup = 0, missing = 0;
    size_t i;
    DIR *dp;

    snprintf(path, sizeof(path), "%s/a.log", dir);
    CHECK(set_log_path(path) == 0, "set_log_path");
    set_log_roll_size(4096);
    set_log_roll_count(0);
    log_info("start");                      /* open the file before forking */

    for (proc = 0; proc < PROCS; proc++) {
        pid_t pid = fork();

        if (pid == 0) {
            pthread_t th[THREADS];
            long t;

            for (t = 0; t < THREADS; t++)
                pthread_create(&th[t], NULL, worker, (void *)t);
            for (t = 0; t < THREADS; t++)
                pthread_join(th[t], NULL);
            _exit(0);
        }
        CHECK(pid > 0, "fork");
    }
    while (wait(NULL) > 0)
        ;

    dp = opendir(dir);
    while (dp && (e = readdir(dp))) {
        FILE *fp;

        snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        if (e->d_name[0] == '.' || !(fp = fopen(path, "r")))
            continue;
        while (fgets(line, sizeof(line), fp)) {
            const char *s = strstr(line, "stress p");
            int p, t, n;

            if (!s || sscanf(s, "stress p%d t%d n%d", &p, &t, &n) != 3)
                continue;
            if (p < 0 || p >= PROCS || t < 0 || t >= THREADS || n < 0 || n >= LINES)
                continue;
            total++;
            if (seen[(p * THREADS + t) * LINES + n]++)
                dup++;
        }
        fclose(fp);
    }
    if (dp)
        closedir(dp);

    for (i = 0; i < sizeof(seen); i++)
        if (!seen[i])
            missing++;

    CHECK(!missing && !dup, "%d of %d lines missing, %d duplicated (%d read)",
          missing, PROCS * THREADS * LINES, dup, total);

    set_log_path(NULL);
    remove_dir(dir);
    CHECK_DONE();
}
