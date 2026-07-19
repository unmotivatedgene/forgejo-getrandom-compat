#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/random.h>
#include <sys/types.h>
#include <unistd.h>

#ifndef GRND_NONBLOCK
#define GRND_NONBLOCK 0x0001
#endif
#ifndef GRND_RANDOM
#define GRND_RANDOM 0x0002
#endif

/*
 * LD_PRELOAD compatibility shim for Linux kernels without getrandom(2).
 * It intentionally services getrandom()/getentropy() from the traditional
 * random devices. Build it inside the target image so its libc/architecture
 * ABI matches that image.
 */
ssize_t getrandom(void *buffer, size_t length, unsigned int flags)
{
    const unsigned int supported = GRND_NONBLOCK | GRND_RANDOM;
    const char *device;
    unsigned char *out = buffer;
    size_t done = 0;
    int fd;
    int open_flags = O_RDONLY | O_CLOEXEC;

    if ((flags & ~supported) != 0) {
        errno = EINVAL;
        return -1;
    }
    if (length == 0)
        return 0;
    if (buffer == NULL) {
        errno = EFAULT;
        return -1;
    }

    device = (flags & GRND_RANDOM) ? "/dev/random" : "/dev/urandom";
    if (flags & GRND_NONBLOCK)
        open_flags |= O_NONBLOCK;

    do {
        fd = open(device, open_flags);
    } while (fd < 0 && errno == EINTR);
    if (fd < 0)
        return -1;

    while (done < length) {
        ssize_t count = read(fd, out + done, length - done);
        if (count > 0) {
            done += (size_t)count;
            continue;
        }
        if (count < 0 && errno == EINTR)
            continue;
        if (count == 0)
            errno = EIO;
        {
            int saved_errno = errno;
            close(fd);
            errno = saved_errno;
        }
        return done > 0 ? (ssize_t)done : -1;
    }

    close(fd);
    return (ssize_t)done;
}

int getentropy(void *buffer, size_t length)
{
    ssize_t count;

    if (length > 256) {
        errno = EIO;
        return -1;
    }
    count = getrandom(buffer, length, 0);
    if (count < 0)
        return -1;
    if ((size_t)count != length) {
        errno = EIO;
        return -1;
    }
    return 0;
}
