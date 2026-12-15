/**
 * @file    newlib_stubs.c
 * @brief   Minimal newlib system call stubs (GCC build only).
 *
 * The firmware does not use files, heap or stdio streams; console output
 * goes through console_printf() -> vsnprintf() -> uart_console_write().
 * These stubs only satisfy the linker.
 */
#include <errno.h>
#include <stddef.h>
#include <sys/stat.h>

int _close(int fd)                          { (void)fd; errno = EBADF; return -1; }
int _lseek(int fd, int off, int whence)     { (void)fd; (void)off; (void)whence; return 0; }
int _read(int fd, char *p, int n)           { (void)fd; (void)p; (void)n; return 0; }
int _write(int fd, const char *p, int n)    { (void)fd; (void)p; return n; }
int _fstat(int fd, struct stat *st)         { (void)fd; st->st_mode = S_IFCHR; return 0; }
int _isatty(int fd)                         { (void)fd; return 1; }
int _getpid(void)                           { return 1; }
int _kill(int pid, int sig)                 { (void)pid; (void)sig; errno = EINVAL; return -1; }
void _exit(int status)                      { (void)status; for (;;) { } }

/* No heap: any malloc() call fails */
void *_sbrk(ptrdiff_t incr)                 { (void)incr; errno = ENOMEM; return (void *)-1; }
