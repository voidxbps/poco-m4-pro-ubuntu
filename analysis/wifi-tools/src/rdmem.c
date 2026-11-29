/* rdmem <phys-addr-hex> [count] — read 32-bit words from /dev/mem */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: rdmem <hex-addr> [words]\n"); return 2; }
    uint64_t phys = strtoull(argv[1], NULL, 0);
    int n = argc > 2 ? atoi(argv[2]) : 1;
    int fd = open("/dev/mem", O_RDONLY);
    if (fd < 0) { perror("open /dev/mem"); return 1; }
    uint64_t page = phys & ~(uint64_t)4095;
    uint64_t off = phys - page;
    void *p = mmap(NULL, 4096, PROT_READ, MAP_SHARED, fd, page);
    if (p == MAP_FAILED) { perror("mmap"); return 1; }
    for (int i = 0; i < n; i++) {
        uint32_t v = *(volatile uint32_t *)((char *)p + off + i*4);
        printf("%08llx: %08x\n", (unsigned long long)(phys + i*4), v);
    }
    munmap(p, 4096); close(fd);
    return 0;
}
