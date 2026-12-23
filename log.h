/* SPDX-License-Identifier: MIT */
/*
 * Author: Jianhui Zhao <zhaojh329@gmail.com>
 */

#ifndef __LOG_H
#define __LOG_H

#include <stdbool.h>
#include <syslog.h>
#include <string.h>

enum {
    LOG_FLAG_LF   = 1 << 0, /* append a character '\n' to every log message */
    LOG_FLAG_FILE = 1 << 1, /* filename and line number */
    LOG_FLAG_PATH = 1 << 2  /* full file path and line number */
};

extern int __log_level__;
extern int __log_flags__;

/*
 * Deprecated: the library no longer uses __FILENAME__. GCC 12+ and clang 9+
 * have a built-in __FILE_NAME__ that gives the same result at no run-time
 * cost. It still works, silently, so code built with -Werror keeps building.
 * Before including this header, define LOG_WARN_DEPRECATED to get a warning
 * at each use, or LOG_NO_DEPRECATED to drop it. A __FILENAME__ defined by the
 * including code is left alone.
 */
#if !defined(LOG_NO_DEPRECATED) && !defined(__FILENAME__)
#ifdef LOG_WARN_DEPRECATED
#define __FILENAME__                                                                        \
    (_Pragma("GCC warning \"__FILENAME__ is deprecated: use __FILE_NAME__ or strrchr(__FILE__, '/')\"") \
     (strrchr(__FILE__, '/') ? strrchr(__FILE__, '/') + 1 : __FILE__))
#else
#define __FILENAME__ (strrchr(__FILE__, '/') ? strrchr(__FILE__, '/') + 1 : __FILE__)
#endif
#endif

/* This is useful. The code in the parameter is not executed when the log level is lower than the set value */
#define log(priority, fmt...)                               \
    do {                                                    \
        int __log_pri = LOG_PRI(priority);                  \
                                                            \
        if (__log_pri <= __log_level__)                     \
            ___log(__FILE__, __LINE__, __log_pri, fmt);     \
    } while (0)

#define log_debug(fmt...)     log(LOG_DEBUG, fmt)
#define log_info(fmt...)      log(LOG_INFO, fmt)
#define log_warn(fmt...)      log(LOG_WARNING, fmt)
#define log_err(fmt...)       log(LOG_ERR, fmt)

__attribute__((format(printf, 4, 5)))
void ___log(const char *filename, int line, int priority, const char *fmt, ...);

static inline void set_log_level(int level)
{
    __log_level__ = level;
}

void set_log_ident(const char *val);
void set_log_flags(int flags);

/*
 * Set log file path. Returns 0 on success, -1 on failure. A NULL or empty
 * path goes back to stdout/syslog. Rejected: a ".." component, a path ending
 * in '/', a file name of "." or "..", and a directory that isn't writable.
 */
int set_log_path(const char *path);

/* Set max file size in bytes. 0 disables log rolling. Default is 100KB. */
void set_log_roll_size(size_t size);

/*
 * Set max number of rolled files to keep. 0 keeps all of them (no limit).
 * A negative count restores the default, which is 10.
 */
void set_log_roll_count(int count);

#endif
