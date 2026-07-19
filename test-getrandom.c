#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/random.h>

int main(void)
{
    unsigned char a[32] = {0};
    unsigned char b[32] = {0};
    unsigned int different = 0;
    size_t i;

    if (getrandom(a, sizeof(a), 0) != (ssize_t)sizeof(a)) {
        fprintf(stderr, "getrandom failed: %s\n", strerror(errno));
        return 1;
    }
    if (getentropy(b, sizeof(b)) != 0) {
        fprintf(stderr, "getentropy failed: %s\n", strerror(errno));
        return 1;
    }
    for (i = 0; i < sizeof(a); i++)
        different |= (unsigned int)(a[i] ^ b[i]);
    if (different == 0) {
        fprintf(stderr, "independent calls unexpectedly matched\n");
        return 1;
    }
    errno = 0;
    if (getrandom(a, sizeof(a), 0x80000000U) != -1 || errno != EINVAL) {
        fprintf(stderr, "unknown flag validation failed\n");
        return 1;
    }
    puts("getrandom/getentropy compatibility shim: PASS");
    return 0;
}
