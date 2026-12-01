/* Compile only into the test agent, in place of the ordinary persistence object. */
#define _GNU_SOURCE
#define _DARWIN_C_SOURCE
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int fault(const char *name) {
    const char *selected = getenv("THERMAL_TEST_PUBLICATION");
    return selected && !strcmp(name, selected);
}
static ssize_t test_write(int fd, const void *bytes, size_t length) {
    if (fault("exit")) {
        if (write(fd, bytes, 1) != 1) _exit(2);
        _exit(75);
    }
    if (fault("short") && length > 7) length = 7;
    return write(fd, bytes, length);
}
static int test_close(int fd) {
    int result = close(fd);
    if (!result && fault("close")) { errno = EIO; return -1; }
    return result;
}
static int test_sync(int fd) {
    struct stat file, parent;
    if (fault("parent") && !fstat(fd, &file) &&
        !stat(getenv("THERMAL_TEST_PARENT"), &parent) &&
        file.st_dev == parent.st_dev && file.st_ino == parent.st_ino) {
        errno = EIO;
        return -1;
    }
    return fsync(fd);
}
#define write test_write
#define close test_close
#define fsync test_sync
#include "../src/assembly/persistence.c"
