/* ttytype <tty> <string> — inject keystrokes via TIOCSTI */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <termios.h>

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    int fd = open(argv[1], O_RDWR);
    if (fd < 0) { perror("open"); return 1; }
    const char *s = argv[2];
    for (; *s; s++) {
        char c = *s;
        if (c == '\\' && s[1]) {
            s++;
            c = (*s == 'n') ? '\n' : (*s == 'r') ? '\r' : *s;
        }
        if (ioctl(fd, TIOCSTI, &c) < 0) { perror("TIOCSTI"); return 1; }
    }
    close(fd);
    return 0;
}
