/* A stand-in card game for the host tests: run as .<id>/q2-<id>, it binds /tmp/q2-<id>.input.sock as
 * a real one does, writes its argv and working folder to started.txt, every datagram it gets to
 * received.txt, and ends on Play/Pause ("k d 171") with status 0, or on TERM. With $FAKE_DRAW it
 * also does what a real game does with the panel: draws a red frame on the page not showing, pans
 * to it, and at the end pans back to the page it found. */
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static volatile sig_atomic_t quit;
static void on_term(int s) { (void)s, quit = 1; }

int main(int argc, char **argv) {
    signal(SIGTERM, on_term);
    const char *base = strrchr(argv[0], '/');
    base = base ? base + 1 : argv[0];
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    snprintf(a.sun_path, sizeof a.sun_path, "/tmp/%s.input.sock", base);
    int s = socket(AF_UNIX, SOCK_DGRAM, 0);
    unlink(a.sun_path);
    bind(s, (struct sockaddr *)&a, sizeof a);
    unsigned var[40], fix[17], y0 = 0;
    int fd = getenv("FAKE_DRAW") ? open("/dev/fb0", O_RDWR) : -1;
    if (fd >= 0 && !ioctl(fd, 0x4600, var) && !ioctl(fd, 0x4602, fix)) {
        uint32_t *mem = mmap(0, fix[5], PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        y0 = var[5];
        unsigned page = y0 ? 0 : 375;
        for (unsigned i = 0; i < 320 * 375; ++i) mem[page * 320 + i] = 0xffff0000u;
        var[5] = page;
        ioctl(fd, 0x4606, var);
    }
    char cwd[256];
    FILE *f = fopen("started.txt", "w");
    fprintf(f, "cwd %s\nargc %d\n", getcwd(cwd, sizeof cwd), argc);
    for (int i = 0; i < argc; ++i) fprintf(f, "argv%d %s\n", i, argv[i]);
    fclose(f);
    FILE *r = fopen("received.txt", "a");
    struct timeval tv = { 0, 100000 };
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    while (!quit) {
        char m[64];
        ssize_t n = recv(s, m, sizeof m - 1, 0);
        if (n <= 0) continue;
        m[n] = 0;
        fprintf(r, "%s\n", m), fflush(r);
        if (!strcmp(m, "k d 171")) break;
    }
    fclose(r);
    if (fd >= 0) var[5] = y0, ioctl(fd, 0x4606, var);
    close(s), unlink(a.sun_path);
    return quit ? 143 : 0;
}
