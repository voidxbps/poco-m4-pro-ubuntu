/* setuid root command launcher for the fleur Ubuntu port */
#include <unistd.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s cmd [args...]\n", argv[0]); return 2; }
    if (setuid(0) != 0) { perror("setuid"); return 1; }
    execvp(argv[1], &argv[1]);
    perror("execvp");
    return 1;
}
