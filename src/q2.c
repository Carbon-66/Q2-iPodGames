/* iPod Classic: Collection's platform layer: the Shanling Q2 under Q2 Pod, as a card game (Vortex's and Challenger
 * Deep's, with a launcher's part added).
 *
 * Q2 Pod (github.com/DiamondBond/q2-pod, docs/internals.md "Card games") forks this binary from
 * Library -> Games when /mnt/mmc/.ipodgames/q2app holds game=1. While it runs, demo stops painting
 * and the store owns the screen and input:
 *
 *   screen  /dev/fb0: the portrait panel, 320 x 375, 32 bpp, red at bit 16, two pages. The UI's
 *           view is landscape, 375 x 320: view pixel (X, Y) is the panel's row X, column 319 - Y.
 *   input   text datagrams on /tmp/q2-ipodgames.input.sock: "k d CODE" / "k u CODE",
 *           "t d|m|u X Y" and "w N" (wheel travel, 200 a turn, rising anticlockwise). Return held
 *           700 ms is Q2 Pod's: it TERMs us.
 *   sound   audio=1: Q2 Pod stops the music and passes the output as argv[1] (and off the jack the
 *           volume as argv[2]). The store makes no sound itself: both go on to the game it starts.
 *
 * Starting a game: Q2 Pod only knows about us, so we fork the game's own binary (q2-<id> in its
 * folder, .ipodgames/games/<id>, run from there, with our argv[1] and argv[2]) and pass every datagram Q2 Pod sends us on to the
 * game's own socket, /tmp/q2-<id>.input.sock, untouched. The game draws to /dev/fb0 itself and
 * hands back the page we last showed when it ends; then the store is drawn again. A held Return
 * still ends everything, as in any card game: Q2 Pod TERMs us and we TERM the game (it also gets a
 * TERM from the kernel if we die first). */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "ip.h"

#define VERSION "1.7"
#define APP_DIR "/mnt/mmc/.ipodgames"
#define INPUT_SOCK "/tmp/q2-ipodgames.input.sock"
#define LOG_FILE "ipodgames.log"
#define FB_W 320
#define FB_H 375

#define FBIOGET_VSCREENINFO 0x4600
#define FBIOGET_FSCREENINFO 0x4602
#define FBIOPAN_DISPLAY 0x4606
#define PR_SET_PDEATHSIG 1

int prctl(int, unsigned long, unsigned long, unsigned long, unsigned long);
int store_main(void);

uint64_t now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)(t.tv_nsec / 1000);
}

static char dir[256], root[256];
static const char *snd_dev, *snd_vol;
const char *app_dir(void) { return dir; }
const char *card_root(void) { return root; }

static volatile sig_atomic_t quit_flag;
int quit_asked(void) { return quit_flag; }
static void on_term(int sig) {
    (void)sig;
    quit_flag = 1;
}

/* ---------------------------------------------------------------------------------------------
 * Screen */

static struct {
    int fd;
    unsigned var[40], fix[17];
    unsigned char *mem;
    unsigned line;
    unsigned y0, back;
    int open;
} fbd = { .fd = -1 };

static int fb_open(void) {
    fbd.fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
    if (fbd.fd < 0 || ioctl(fbd.fd, FBIOGET_VSCREENINFO, fbd.var) || ioctl(fbd.fd, FBIOGET_FSCREENINFO, fbd.fix))
        return 0;
    fbd.line = fbd.fix[11];
    if (fbd.var[0] != FB_W || fbd.var[1] != FB_H || fbd.var[3] < 2 * FB_H || fbd.var[6] != 32 ||
        fbd.var[8] != 16 || fbd.line < FB_W * 4 || 2 * FB_H * fbd.line > fbd.fix[5])
        return 0;
    fbd.mem = mmap(0, fbd.fix[5], PROT_READ | PROT_WRITE, MAP_SHARED, fbd.fd, 0);
    if (fbd.mem == MAP_FAILED) return 0;
    fbd.y0 = fbd.var[5];
    fbd.back = fbd.y0 ? 0 : FB_H;
    fbd.open = 1;
    return 1;
}

void present(const uint32_t *frame) {
    if (!fbd.open) return;
    unsigned char *page = fbd.mem + fbd.back * fbd.line;
    for (int x = 0; x < VIEW_W; ++x) {
        uint32_t *out = (uint32_t *)(page + (unsigned)x * fbd.line) + (FB_W - 1);
        const uint32_t *in = frame + x;
        for (int y = 0; y < VIEW_H; ++y, in += VIEW_W) out[-y] = *in | 0xff000000u;
    }
    fbd.var[5] = fbd.back;
    ioctl(fbd.fd, FBIOPAN_DISPLAY, fbd.var);
    fbd.back = fbd.back ? 0 : FB_H;
}

/* A held Return during a game: Q2 Pod TERMs us, we TERM the game, the game pans back to the page
 * we last showed, and we pan back to Q2 Pod's own before Q2 Pod repaints. Both pages had the store
 * on them, which flashed up for a moment. So the game's last frame is copied onto the page not
 * showing first: every pan from here on shows that frame, until Q2 Pod draws its own. */
static void fb_hide_store(void) {
    if (!fbd.open) return;
    unsigned var[40];
    if (ioctl(fbd.fd, FBIOGET_VSCREENINFO, var)) return;
    unsigned shown = var[5], other = shown ? 0 : FB_H;
    printf("quit during the game: its frame (page %u) copied to page %u\n", shown, other);
    if (shown == 0 || shown == FB_H) memcpy(fbd.mem + other * fbd.line, fbd.mem + shown * fbd.line, (size_t)FB_H * fbd.line);
}

static void fb_close(void) {
    if (!fbd.open) return;
    if (fbd.var[5] != fbd.y0) fbd.var[5] = fbd.y0, ioctl(fbd.fd, FBIOPAN_DISPLAY, fbd.var);
    fbd.open = 0;
}

/* ---------------------------------------------------------------------------------------------
 * Input */

static int sock = -1;

static int parse(const char *m, int *kind, int *a, int *b, int *c) {
    char ch = 0;
    int x = 0, y = 0;
    if (sscanf(m, "k %c %d", &ch, &x) == 2 && (ch == 'd' || ch == 'u')) return *kind = 'k', *a = ch == 'd', *b = x, *c = 0, 1;
    if (sscanf(m, "t %c %d %d", &ch, &x, &y) == 3 && (ch == 'd' || ch == 'm' || ch == 'u')) return *kind = 't', *a = ch, *b = x, *c = y, 1;
    if (sscanf(m, "w %d", &x) == 1) return *kind = 'w', *a = x, *b = *c = 0, 1;
    return 0;
}

int next_event(int *kind, int *a, int *b, int *c) {
    char m[64];
    ssize_t n;
    while (sock >= 0 && (n = recv(sock, m, sizeof m - 1, MSG_DONTWAIT)) > 0) {
        m[n] = 0;
        if (parse(m, kind, a, b, c)) return 1;
    }
    return 0;
}

int wait_event(int ms) {
    if (sock < 0) return usleep((unsigned)ms * 1000), 0;
    struct pollfd p = { sock, POLLIN, 0 };
    return poll(&p, 1, ms) > 0;
}

static int input_open(void) {
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof addr);
    addr.sun_family = AF_UNIX;
    strcpy(addr.sun_path, INPUT_SOCK);
    sock = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    unlink(INPUT_SOCK);
    return sock >= 0 && !bind(sock, (const struct sockaddr *)&addr, sizeof addr);
}

/* ---------------------------------------------------------------------------------------------
 * Starting a game */

int run_game(const char *gdir, const char *id) {
    char bin[360];
    snprintf(bin, sizeof bin, "%s/q2-%s", gdir, id);
    if (access(bin, F_OK)) return -1;
    struct sockaddr_un to;
    memset(&to, 0, sizeof to);
    to.sun_family = AF_UNIX;
    snprintf(to.sun_path, sizeof to.sun_path, "/tmp/q2-%s.input.sock", id);
    printf("starting %s\n", bin);
    fflush(stdout);
    uint64_t t0 = now_us();
    pid_t pid = fork();
    if (pid < 0) return printf("fork failed (errno %d)\n", errno), -1;
    if (!pid) {
        prctl(PR_SET_PDEATHSIG, SIGTERM, 0, 0, 0); /* the game goes if we do */
        signal(SIGSEGV, SIG_DFL), signal(SIGBUS, SIG_DFL), signal(SIGILL, SIG_DFL), signal(SIGFPE, SIG_DFL);
        signal(SIGTERM, SIG_DFL), signal(SIGINT, SIG_DFL), signal(SIGHUP, SIG_DFL), signal(SIGPIPE, SIG_DFL);
        if (chdir(gdir)) _exit(126);
        char *argv[] = { bin, (char *)(snd_dev ? snd_dev : ""), (char *)snd_vol, 0 };
        if (!snd_dev) argv[1] = 0;
        execv(bin, argv);
        _exit(127);
    }
    int status = 0, forwarded = 0, term_sent = 0;
    unsigned char down[256] = { 0 }; /* keys pressed since the game started: a key's release is only passed on after its press */
    uint64_t term_at = 0;
    for (;;) {
        pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid) break;
        if (quit_flag && !term_sent) fb_hide_store(), kill(pid, SIGTERM), term_sent = 1, term_at = now_us();
        if (term_sent && now_us() - term_at > 3000000) kill(pid, SIGKILL);
        struct pollfd p = { sock, POLLIN, 0 };
        if (sock >= 0 && poll(&p, 1, 40) > 0) {
            char m[64];
            ssize_t n;
            while ((n = recv(sock, m, sizeof m - 1, MSG_DONTWAIT)) > 0) {
                int kind, a, b, c;
                m[n] = 0;
                if (parse(m, &kind, &a, &b, &c) && kind == 'k' && b >= 0 && b < 256) {
                    if (!a && !down[b]) continue; /* the release of what started the game */
                    down[b] = (unsigned char)a;
                }
                if (sendto(sock, m, (size_t)n, MSG_DONTWAIT, (const struct sockaddr *)&to, sizeof to) == n) ++forwarded;
            }
        } else if (sock < 0)
            usleep(40000);
    }
    int code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + (status & 127);
    printf("%s ended with %d after %llu s, %d events passed on\n", id, code,
           (unsigned long long)((now_us() - t0) / 1000000), forwarded);
    /* what was pressed to leave the game isn't for the store */
    char m[64];
    while (sock >= 0 && recv(sock, m, sizeof m, MSG_DONTWAIT) > 0) {}
    return code == 126 || code == 127 ? -1 : code;
}

/* ---------------------------------------------------------------------------------------------
 * Start and end */

/* a crash: what was happening goes in the log, the panel goes back to Q2 Pod, and we go */
static void on_crash(int sig) {
    char line[400];
    const char *what = net_doing();
    int n = snprintf(line, sizeof line, "crash: signal %d%s%s\n", sig, what ? " while fetching " : "", what ? what : "");
    if (n > 0) write(1, line, (size_t)n);
    if (fbd.open && fbd.var[5] != fbd.y0) fbd.var[5] = fbd.y0, ioctl(fbd.fd, FBIOPAN_DISPLAY, fbd.var);
    unlink(INPUT_SOCK);
    _exit(128 + sig);
}

static void cleanup(void) {
    fb_close();
    if (sock >= 0) close(sock), sock = -1, unlink(INPUT_SOCK);
}

int main(int argc, char **argv) {
    signal(SIGTERM, on_term);
    signal(SIGINT, on_term);
    signal(SIGHUP, on_term);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGSEGV, on_crash);
    signal(SIGBUS, on_crash);
    signal(SIGILL, on_crash);
    signal(SIGFPE, on_crash);

    snprintf(dir, sizeof dir, "%s", argv[0]);
    char *slash = strrchr(dir, '/');
    if (slash) *slash = 0;
    else snprintf(dir, sizeof dir, "%s", APP_DIR);
    snprintf(root, sizeof root, "%s", dir);
    slash = strrchr(root, '/');
    if (slash && slash != root) *slash = 0;
    else snprintf(root, sizeof root, "/mnt/mmc");
    chdir(dir);
    if (freopen(LOG_FILE, "w", stdout)) setvbuf(stdout, 0, _IOLBF, 0);
    if (freopen(LOG_FILE, "a", stderr)) setvbuf(stderr, 0, _IONBF, 0);
    snd_dev = argc > 1 ? argv[1] : 0;
    snd_vol = argc > 2 ? argv[2] : 0;
    printf("ipodgames %s: started in %s (card %s), sound %s %s\n", VERSION, dir, root, snd_dev ? snd_dev : "-",
           snd_vol ? snd_vol : "-");

    if (!fb_open()) {
        fprintf(stderr, "No Q2 framebuffer (errno %d)\n", errno);
        return 1;
    }
    if (!input_open()) fprintf(stderr, "No input socket at %s (errno %d)\n", INPUT_SOCK, errno);
    FILE *oom = fopen("/proc/self/oom_score_adj", "w");
    if (oom) fputs("1000", oom), fclose(oom);

    int status = store_main();
    cleanup();
    printf("ended\n");
    return status;
}
