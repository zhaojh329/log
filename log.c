/* SPDX-License-Identifier: MIT */
/*
 * Author: Jianhui Zhao <zhaojh329@gmail.com>
 */

#include <linux/limits.h>
#include <sys/stat.h>
#include <stdbool.h>
#include <time.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <ctype.h>
#include <dirent.h>
#include <limits.h>
#include <errno.h>
#include <fcntl.h>

#include "log.h"

#define LOG_ROLL_DEFAULT_SIZE (100 * 1024)
#define LOG_ROLL_DEFAULT_COUNT 10

int __log_level__ = LOG_INFO;
int __log_flags__ = LOG_FLAG_LF;

static const char *log_path;
static const char *log_base;
static const char *log_dir;

static char ident[32];

static size_t log_roll_size = LOG_ROLL_DEFAULT_SIZE;
static int log_roll_count = LOG_ROLL_DEFAULT_COUNT;

static void (*log_write)(int priority, const char *prefix, const char *fmt, va_list ap);

static const char *prioritynames[] = {
    [LOG_EMERG] = "emerg",
    [LOG_ALERT] = "alert",
    [LOG_CRIT] = "crit",
    [LOG_ERR] = "err",
    [LOG_WARNING] = "warn",
    [LOG_NOTICE] = "notice",
    [LOG_INFO] = "info",
    [LOG_DEBUG] = "debug"
};

struct rolled_file {
    char *path;
    unsigned int seq;
};

static int cmp_rolled_file_desc(const void *a, const void *b)
{
    const struct rolled_file *fa = a;
    const struct rolled_file *fb = b;

    if (fa->seq > fb->seq)
        return -1;

    if (fa->seq < fb->seq)
        return 1;

    return strcmp(fb->path, fa->path);
}

static bool parse_rolled_seq(const char *name, size_t base_len, unsigned int *seq)
{
    const char *p;
    char *end;
    unsigned long n;

    if (strncmp(name, log_base, base_len))
        return false;

    if (name[base_len] != '.')
        return false;

    p = name + base_len + 1;
    if (!isdigit((unsigned char)*p))
        return false;

    errno = 0;
    n = strtoul(p, &end, 10);
    if (errno || n > UINT_MAX)
        return false;

    if (end == p || *end != '.' || !end[1])
        return false;

    *seq = (unsigned int)n;

    return true;
}

static unsigned int find_next_roll_seq(void)
{
    unsigned int max_seq = 0;
    struct dirent *entry;
    DIR *dp;

    dp = opendir(log_dir);
    if (!dp)
        return 0;

    while ((entry = readdir(dp)) != NULL) {
        unsigned int seq;

        if (!parse_rolled_seq(entry->d_name, strlen(log_base), &seq))
            continue;

        if (seq > max_seq)
            max_seq = seq;
    }

    closedir(dp);

    if (max_seq == UINT_MAX)
        return UINT_MAX;

    return max_seq + 1;
}

static bool should_roll()
{
    struct stat st;

    if (log_roll_size == 0)
        return false;

    if (stat(log_path, &st) < 0)
        return false;

    return st.st_size >= 0 && (size_t)st.st_size >= log_roll_size;
}

static void cleanup_rolled_files()
{
    struct rolled_file *files = NULL;
    struct dirent *entry;
    DIR *dp;
    int count = 0;

    if (log_roll_count == 0)
        return;

    dp = opendir(log_dir);
    if (!dp)
        return;

    while ((entry = readdir(dp)) != NULL) {
        struct rolled_file *tmp;
        char fullpath[PATH_MAX];
        struct stat st;
        unsigned int seq;
        int n;

        if (!parse_rolled_seq(entry->d_name, strlen(log_base), &seq))
            continue;

        n = snprintf(fullpath, sizeof(fullpath), "%s/%s", log_dir, entry->d_name);
        if (n < 0 || (size_t)n >= sizeof(fullpath))
            continue;

        if (stat(fullpath, &st) < 0 || !S_ISREG(st.st_mode))
            continue;

        tmp = realloc(files, sizeof(*files) * (count + 1));
        if (!tmp)
            break;
        files = tmp;

        files[count].path = strdup(fullpath);
        if (!files[count].path)
            break;
        files[count].seq = seq;
        count++;
    }

    closedir(dp);

    if (count > log_roll_count) {
        int i;

        qsort(files, count, sizeof(*files), cmp_rolled_file_desc);

        for (i = log_roll_count; i < count; i++)
            unlink(files[i].path);
    }

    if (files) {
        int i;

        for (i = 0; i < count; i++)
            free(files[i].path);

        free(files);
    }
}

static bool copy_log_to_roll(const char *rolled_path)
{
    char buf[8192];
    FILE *src = NULL;
    FILE *dst = NULL;
    struct stat st;
    bool ok = false;
    int dst_fd = -1;

    if (stat(log_path, &st) < 0 || !S_ISREG(st.st_mode))
        return false;

    src = fopen(log_path, "rb");
    if (!src)
        return false;

    dst_fd = open(rolled_path, O_WRONLY | O_CREAT | O_EXCL, st.st_mode & 0777);
    if (dst_fd < 0)
        goto out;

    dst = fdopen(dst_fd, "wb");
    if (!dst) {
        close(dst_fd);
        dst_fd = -1;
        goto out;
    }
    dst_fd = -1;

    while (1) {
        size_t n = fread(buf, 1, sizeof(buf), src);

        if (n > 0 && fwrite(buf, 1, n, dst) != n)
            goto out;

        if (n < sizeof(buf)) {
            if (ferror(src))
                goto out;
            break;
        }
    }

    if (fflush(dst))
        goto out;

    ok = true;

out:
    if (src && fclose(src))
        ok = false;

    if (dst) {
        if (fclose(dst))
            ok = false;
    } else if (dst_fd >= 0) {
        close(dst_fd);
    }

    if (!ok)
        unlink(rolled_path);

    return ok;
}

static void rotate_log(void)
{
    char rolled_path[PATH_MAX];
    char seq_buf[16];
    char ts[32];
    unsigned int seq;
    struct tm tm;
    time_t now;
    int n;

    now = time(NULL);
    localtime_r(&now, &tm);
    strftime(ts, sizeof(ts), "%Y%m%d-%H%M%S", &tm);

    seq = find_next_roll_seq();
    if (seq == UINT_MAX)
        return;

    if (seq < 10000)
        snprintf(seq_buf, sizeof(seq_buf), "%04u", seq);
    else
        snprintf(seq_buf, sizeof(seq_buf), "%u", seq);

    n = snprintf(rolled_path, sizeof(rolled_path), "%s.%s.%s", log_path, seq_buf, ts);
    if (n < 0 || (size_t)n >= sizeof(rolled_path))
        return;

    if (!copy_log_to_roll(rolled_path))
        return;

    if (truncate(log_path, 0)) {
        unlink(rolled_path);
        return;
    }

    cleanup_rolled_files();
}

static void __log_to_file(FILE *fp, int priority, const char *prefix, const char *fmt, va_list ap)
{
    time_t now;
    struct tm tm;
    char buf[32];

    now = time(NULL);
    localtime_r(&now, &tm);
    strftime(buf, sizeof(buf), "%Y/%m/%d %H:%M:%S", &tm);

    fprintf(fp, "%s %-5s %s[%d]: %s", buf, prioritynames[priority], ident, getpid(), prefix);
    vfprintf(fp, fmt, ap);

    if (__log_flags__ & LOG_FLAG_LF)
        fputc('\n', fp);
}

static inline void log_to_file(int priority, const char *prefix, const char *fmt, va_list ap)
{
    /* rolling and fopen() change errno: keep the caller's value for %m */
    int saved_errno = errno;
    FILE *fp;

    if (should_roll())
        rotate_log();

    fp = fopen(log_path, "a");
    if (!fp)
        return;

    errno = saved_errno;
    __log_to_file(fp, priority, prefix, fmt, ap);

    fclose(fp);
}

void ___log(const char *filename, int line, int priority, const char *fmt, ...)
{
    /*
     * The file:line prefix is passed to the writers separately rather than
     * spliced into fmt: that way the caller's format string is never
     * truncated, and a '%' in a file name is never read as a conversion.
     * Truncating the prefix itself is harmless.
     */
    char prefix[256] = "";
    int saved_errno = errno;
    va_list ap;

    priority = LOG_PRI(priority);

    if (priority > __log_level__)
        return;

    if (__log_flags__ & LOG_FLAG_FILE || __log_flags__ & LOG_FLAG_PATH) {
        if (!(__log_flags__ & LOG_FLAG_PATH)) {
            const char *slash = strrchr(filename, '/');

            if (slash)
                filename = slash + 1;
        }
        snprintf(prefix, sizeof(prefix), "(%s:%3d) ", filename, line);
    }

    /* building the prefix must not change what %m prints */
    errno = saved_errno;

    va_start(ap, fmt);
    log_write(priority, prefix, fmt, ap);
    va_end(ap);
}

void set_log_ident(const char *val)
{
    if (!val)
        val = "";

    snprintf(ident, sizeof(ident), "%s", val);

    if (isatty(STDOUT_FILENO))
        return;

    closelog();
    openlog(ident, LOG_PID, LOG_DAEMON);
}

static inline void log_to_stdout(int priority, const char *prefix, const char *fmt, va_list ap)
{
    __log_to_file(stdout, priority, prefix, fmt, ap);
}

static void log_to_syslog(int priority, const char *prefix, const char *fmt, va_list ap)
{
    char buf[512];
    char *msg = buf;
    va_list aq;
    int n;

    if (!prefix[0]) {
        vsyslog(priority, fmt, ap);
        return;
    }

    /* syslog takes one message, so format it first, then add the prefix */
    va_copy(aq, ap);
    n = vsnprintf(buf, sizeof(buf), fmt, aq);
    va_end(aq);

    if (n < 0)
        return;

    if ((size_t)n >= sizeof(buf)) {
        msg = malloc(n + 1);
        if (msg)
            vsnprintf(msg, n + 1, fmt, ap);
        else
            msg = buf; /* out of memory: log the truncated message */
    }

    syslog(priority, "%s%s", prefix, msg);

    if (msg != buf)
        free(msg);
}

static void init_log_write()
{
    if (isatty(STDOUT_FILENO)) {
        log_write = log_to_stdout;
    } else {
        log_write = log_to_syslog;

        openlog(ident, LOG_PID, LOG_DAEMON);
    }
}

int set_log_path(const char *path)
{
    char *new_path = NULL;
    char *new_dir = NULL;
    const char *new_base = NULL;

    /*
     * Build and check the new path before touching the current one, so a
     * rejected path leaves the existing log destination working.
     */
    if (path && path[0]) {
        size_t len = strlen(path);
        char *slash;

        if (len >= PATH_MAX)
            return -1;

        if (strstr(path, "..") ||
            strstr(path, "./") ||
            strstr(path, "/.") ||
            strstr(path, "//"))
            return -1;

        if (path[len - 1] == '/')
            return -1;

        new_path = strdup(path);
        if (!new_path)
            return -1;

        slash = strrchr(new_path, '/');
        if (!slash) {
            new_base = new_path;
            new_dir = strdup(".");
        } else {
            new_base = slash + 1;

            if (slash == new_path)
                new_dir = strdup("/");
            else
                new_dir = strndup(new_path, slash - new_path);
        }

        if (!new_dir || access(new_dir, W_OK) < 0) {
            free(new_dir);
            free(new_path);
            return -1;
        }
    }

    free((void *)log_path);
    free((void *)log_dir);

    log_path = new_path;
    log_dir = new_dir;
    log_base = new_base;

    if (!log_path) {
        init_log_write();
        return 0;
    }

    log_write = log_to_file;

    if (!isatty(STDOUT_FILENO))
        closelog();

    return 0;
}

void set_log_flags(int flags)
{
    __log_flags__ = flags;
}

void set_log_roll_size(size_t size)
{
    log_roll_size = size;
}

void set_log_roll_count(int count)
{
    log_roll_count = count >= 0 ? count : LOG_ROLL_DEFAULT_COUNT;
}

static void __attribute__((constructor)) init()
{
    static char line[64];
    FILE *self;
    const char *p = "";
    char *sbuf;

    if ((self = fopen("/proc/self/status", "r")) != NULL) {
        while (fgets(line, sizeof(line), self)) {
            if (!strncmp(line, "Name:", 5)) {
                strtok_r(line, "\t\n", &sbuf);
                {
                    char *name = strtok_r(NULL, "\t\n", &sbuf);
                    if (name && name[0])
                        p = name;
                }
                break;
            }
        }
        fclose(self);
    }

    snprintf(ident, sizeof(ident), "%s", p);

    init_log_write();
}
