/* Minimal module loader using finit_module() with MODULE_INIT_IGNORE_* flags.
 * usage: forceinsmod <file.ko>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sys/syscall.h>

#ifndef MODULE_INIT_IGNORE_MODVERSIONS
#define MODULE_INIT_IGNORE_MODVERSIONS 1
#endif
#ifndef MODULE_INIT_IGNORE_VERMAGIC
#define MODULE_INIT_IGNORE_VERMAGIC 2
#endif
#ifndef SYS_finit_module
#define SYS_finit_module 313
#endif

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s <file.ko> [flags]\n", argv[0]);
        return 2;
    }
    int fd = open(argv[1], O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        fprintf(stderr, "open %s: %s\n", argv[1], strerror(errno));
        return 2;
    }
    int flags = (argc > 2) ? atoi(argv[2]) : (MODULE_INIT_IGNORE_MODVERSIONS | MODULE_INIT_IGNORE_VERMAGIC);
    long rc = syscall(SYS_finit_module, fd, "", flags);
    if (rc < 0) {
        fprintf(stderr, "finit_module(%s, flags=%d): %s (errno %d)\n",
                argv[1], flags, strerror(errno), errno);
        close(fd);
        return 1;
    }
    printf("loaded %s (finit_module flags=%d)\n", argv[1], flags);
    close(fd);
    return 0;
}
