/* The store, after the iPhone OS 2 App Store: a grey status bar, the blue-grey navigation bar, grey
 * gradient rows, the glossy black tab bar. Three tabs:
 *
 *   Store      two banners and every game; New (latest release first) or What's Hot (most played)
 *   Installed  the games on the card, A to Z
 *   Updates    what GitHub has that the card hasn't; Check Now asks again
 *
 * A game's page has its icon, its release, what you need for it, its words and the release's notes,
 * and PLAY, GET or UPDATE.
 *
 * Wheel moves the highlight (clockwise down), Centre opens or presses, Return goes back, Prev/Next
 * change tab, Play/Pause plays the highlighted game. Touch: tap anything; drag a list. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "ip.h"

#define STATUS_H 18
#define NAV_Y STATUS_H
#define NAV_H 42
#define TOP (NAV_Y + NAV_H)   /* the content's top */
#define TAB_Y 274             /* the tab bar's top */
#define ROW_H 52
#define BANNER_H 64
#define BANNERS_H (BANNER_H + 12)
#define WHEEL_STEP 22         /* wheel travel a step (200 a turn) */

/* the colours of iPhone OS 2 */
#define C_TEXT 0x000000
#define C_GREY 0x5a5a60
#define C_SEL0 0x058cf5
#define C_SEL1 0x0160e5

enum { T_STORE, T_INSTALLED, T_UPDATES, T_COUNT };
static const char *tab_names[T_COUNT] = { "Store", "Installed", "Updates" };

static struct {
    int tab, detail;          /* detail: the game whose page is open, -1 none */
    int seg;                  /* Store: 0 New, 1 What's Hot */
    int sel[T_COUNT];         /* the highlighted item: -1 the bar's control, then banners and rows */
    float scroll[T_COUNT];
    int dsel;                 /* the highlighted button on a game's page: the top ones, then Uninstall */
    float pscroll;            /* how far the page is scrolled */
    int confirm, confirm_sel; /* the alert asks to uninstall game confirm-1: Cancel (0) or Uninstall (1) */
    int wheel;
    char alert_title[64], alert_msg[200];
    int alert;
    int touch, tx, ty, tmoved, ty0;
    float scroll0;
    long checked_at;          /* when GitHub last answered */
    int checking_shown;       /* the refresh was asked for by hand: say if it fails */
    int battery;
    uint64_t battery_at;
} ui = { .detail = -1, .battery = -1 };

static uint32_t frame[VIEW_W * VIEW_H];

static void alert(const char *title, const char *msg) {
    ui.confirm = 0;
    snprintf(ui.alert_title, sizeof ui.alert_title, "%s", title);
    snprintf(ui.alert_msg, sizeof ui.alert_msg, "%s", msg);
    ui.alert = 1;
}

/* ---------------------------------------------------------------------------------------------
 * Orders */

static int order[MAX_GAMES], n_order;
static int sort_tab;

static int cmp_games(const void *pa, const void *pb) {
    const Game *a = &games[*(const int *)pa], *b = &games[*(const int *)pb];
    int r = 0;
    if (sort_tab == T_UPDATES) {
        int ua = update_available(a) ? 0 : !a->installed && a->asset[0] ? 1 : 2;
        int ub = update_available(b) ? 0 : !b->installed && b->asset[0] ? 1 : 2;
        r = ua - ub;
        if (!r) r = *(const int *)pa - *(const int *)pb;
        return r;
    }
    if (sort_tab == T_INSTALLED) return strcasecmp(a->name, b->name);
    if (sort_tab == T_STORE && ui.seg == 1) {
        r = b->plays - a->plays;
        if (!r) r = b->last_played > a->last_played ? 1 : b->last_played < a->last_played ? -1 : 0;
    } else {
        r = strcmp(b->published, a->published);
        if (!r) r = b->year - a->year;
    }
    if (!r) r = strcmp(a->name, b->name);
    return r;
}

static void make_order(int tab) {
    n_order = 0;
    for (int i = 0; i < n_games; ++i)
        if (tab != T_INSTALLED || games[i].installed) order[n_order++] = i;
    sort_tab = tab;
    qsort(order, (size_t)n_order, sizeof order[0], cmp_games);
}

/* Store: banners for the first two, then the rows */
static int n_banners(int tab) { return tab == T_STORE ? (n_games >= 2 ? 2 : n_games) : 0; }
static int n_rows(int tab) {
    make_order(tab);
    return n_order;
}
static int n_items(int tab) { return n_banners(tab) + n_rows(tab); }
static int has_bar_item(int tab) { return tab == T_STORE || tab == T_UPDATES; }
static int list_top(int tab) { return tab == T_UPDATES ? 22 : 0; } /* the Updates tab's line above the rows */

/* an item's place in the content (from the content's top) */
static int item_y(int tab, int i, int *h) {
    int nb = n_banners(tab);
    if (i < nb) return *h = BANNERS_H, 0;
    *h = ROW_H;
    return (nb ? BANNERS_H : 0) + list_top(tab) + (i - nb) * ROW_H;
}
static int content_h(int tab) { return (n_banners(tab) ? BANNERS_H : 0) + list_top(tab) + n_rows(tab) * ROW_H; }
static int item_game(int tab, int i) {
    int nb = n_banners(tab);
    make_order(tab);
    return i < 0 ? -1 : i < nb ? order[i] : i - nb < n_order ? order[i - nb] : -1;
}

static void clamp_scroll(int tab) {
    float max = (float)(content_h(tab) - (TAB_Y - TOP));
    if (max < 0) max = 0;
    if (ui.scroll[tab] > max) ui.scroll[tab] = max;
    if (ui.scroll[tab] < 0) ui.scroll[tab] = 0;
}

static void show_selected(int tab) {
    int i = ui.sel[tab], h;
    if (i < 0) return;
    int y = item_y(tab, i, &h);
    int view = TAB_Y - TOP;
    if (i < n_banners(tab) || i == n_banners(tab)) y -= list_top(tab); /* the line above shows too */
    if (y < ui.scroll[tab]) ui.scroll[tab] = (float)y;
    if (y + h + (i < n_banners(tab) ? 0 : list_top(tab) * (i == n_banners(tab))) > ui.scroll[tab] + view)
        ui.scroll[tab] = (float)(item_y(tab, i, &h) + h - view);
    clamp_scroll(tab);
}

/* ---------------------------------------------------------------------------------------------
 * Pieces */

static int text_sh(int font, int x, int y, const char *s, uint32_t c, uint32_t sh, int dy) {
    text(font, x, y + dy, s, sh, 150);
    return text(font, x, y, s, c, 255);
}

static int read_battery(void) {
    const char *paths[] = { "/sys/class/power_supply/battery/capacity", "/sys/class/power_supply/BAT0/capacity",
                            "/sys/class/power_supply/bq27426-0/capacity" };
    for (unsigned i = 0; i < sizeof paths / sizeof *paths; ++i) {
        FILE *f = fopen(paths[i], "r");
        int v = -1;
        if (f) {
            if (fscanf(f, "%d", &v) != 1) v = -1;
            fclose(f);
        }
        if (v >= 0 && v <= 100) return v;
    }
    DIR *d = opendir("/sys/class/power_supply");
    struct dirent *e;
    int v = -1;
    while (d && v < 0 && (e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char p[300];
        snprintf(p, sizeof p, "/sys/class/power_supply/%s/capacity", e->d_name);
        FILE *f = fopen(p, "r");
        if (f) {
            if (fscanf(f, "%d", &v) != 1 || v > 100) v = -1;
            fclose(f);
        }
    }
    if (d) closedir(d);
    return v;
}

static void spinner(int cx, int cy, int r, uint32_t c) {
    int phase = (int)(now_us() / 83333 % 12);
    for (int k = 0; k < 12; ++k) {
        static const float co[12] = { 0, .5f, .866f, 1, .866f, .5f, 0, -.5f, -.866f, -1, -.866f, -.5f };
        float dx = co[k], dy = co[(k + 9) % 12];
        int a = 60 + ((k - phase + 12) % 12) * 195 / 11;
        for (float t = r * 0.45f; t <= r; t += 0.5f)
            for (int w = -1; w <= 0; ++w) blend((int)(cx + dx * t + w * dy * 0.5f), (int)(cy + dy * t), c, a / 2 + 60);
    }
}

static void status_bar(void) {
    vgrad(0, 0, VIEW_W, STATUS_H, 0xd6dbe2, 0x9aa3b0);
    hline(0, VIEW_W, 0, 0xffffff, 110);
    hline(0, VIEW_W, STATUS_H - 1, 0x4a5260, 255);
    /* the network's name: the Q2 itself, and Wi-Fi bars; the spinner while GitHub is being asked */
    int x = text_sh(F_STATUS, 62, 13, "Q2", 0x202020, 0xffffff, 1) + 5;
    for (int k = 0; k < 3; ++k) rbox((float)(x + k * 4), (float)(12 - 3 * k), (float)(x + k * 4 + 3), 14, 0.5f, 0x202020, 0x202020, 0, 0, 255);
    if (net.state == NET_BUSY) spinner(x + 22, 8, 6, 0x303030);
    time_t t = time(0);
    struct tm lt;
    char clock[16];
    localtime_r(&t, &lt);
    int h12 = lt.tm_hour % 12 ? lt.tm_hour % 12 : 12;
    snprintf(clock, sizeof clock, "%d:%02d %s", h12, lt.tm_min, lt.tm_hour < 12 ? "AM" : "PM");
    text_sh(F_STATUS, (VIEW_W - text_w(F_STATUS, clock)) / 2, 13, clock, 0x202020, 0xffffff, 1);
    if (now_us() - ui.battery_at > 30000000 || !ui.battery_at) ui.battery = read_battery(), ui.battery_at = now_us() | 1;
    if (ui.battery >= 0) { /* the green battery */
        int bx = 290, by = 4;
        rbox((float)bx, (float)by, (float)(bx + 22), (float)(by + 10), 2, 0x202020, 0x202020, 0, 0, 255);
        rbox((float)(bx + 1), (float)(by + 1), (float)(bx + 21), (float)(by + 9), 1.5f, 0xe6e8ec, 0xc8ccd2, 0, 0, 255);
        fill(bx + 22, by + 3, bx + 24, by + 7, 0x202020);
        int w = 18 * ui.battery / 100;
        uint32_t c0 = ui.battery > 20 ? 0x9cf06e : 0xff8a70, c1 = ui.battery > 20 ? 0x2eb02e : 0xd02010;
        if (w > 0) rbox((float)(bx + 2), (float)(by + 2), (float)(bx + 2 + w), (float)(by + 8), 1, c0, c1, 0, 0, 255);
    }
}

static void nav_bar(void) {
    vgrad(0, NAV_Y, VIEW_W, NAV_Y + NAV_H, 0xb2bfd0, 0x6d84a2);
    hline(0, VIEW_W, NAV_Y, 0xd0d8e4, 255);
    hline(0, VIEW_W, NAV_Y + NAV_H - 1, 0x2d3642, 255);
}

static void nav_title(const char *s) {
    int w = text_w(F_NAV, s);
    if (w > 200) w = 200;
    int x = (VIEW_W - w) / 2;
    text(F_NAV, x, NAV_Y + 28 - 1, s, 0x4a5a70, 200);
    text_fit(F_NAV, x, NAV_Y + 28, 200, s, 0xffffff);
}

/* a bar button: iPhone OS's dark blue on the nav bar, lit when highlighted */
static void bar_button(int x0, int y0, int x1, int y1, const char *label, int point, int lit) {
    rbox((float)x0, (float)y0, (float)x1, (float)y1, 5, 0x3b4c66, 0x3b4c66, 0, point, 255);
    if (lit) rbox((float)x0 + 1, (float)y0 + 1, (float)x1 - 1, (float)y1 - 1, 4, 0x6ab0ff, C_SEL0, C_SEL1, point ? point - 1 : 0, 255);
    else rbox((float)x0 + 1, (float)y0 + 1, (float)x1 - 1, (float)y1 - 1, 4, 0x93a6c2, 0x7088ac, 0x5b7499, point ? point - 1 : 0, 255);
    int w = text_w(F_SEG, label);
    int tx = x0 + (point ? point / 2 : 0) + (x1 - x0 - (point ? point / 2 : 0) - w) / 2;
    text_sh(F_SEG, tx, (y0 + y1) / 2 + 5, label, 0xffffff, 0x2a3446, -1);
}

static void segmented(int lit) {
    const char *labels[2] = { "New", "What's Hot" };
    int x0 = 107, x1 = 268, y0 = NAV_Y + 7, y1 = NAV_Y + 35, mid = (x0 + x1) / 2;
    if (lit) rbox((float)x0 - 3, (float)y0 - 3, (float)x1 + 3, (float)y1 + 3, 8, 0x4ab0ff, 0x0a70f0, 0, 0, 255);
    rbox((float)x0, (float)y0, (float)x1, (float)y1, 5, 0x3b4c66, 0x3b4c66, 0, 0, 255);
    for (int k = 0; k < 2; ++k) {
        int a = k ? mid : x0 + 1, b = k ? x1 - 1 : mid;
        clip_set(a, y0, b, y1);
        if (ui.seg == k) rbox((float)x0 + 1, (float)y0 + 1, (float)x1 - 1, (float)y1 - 1, 4, 0x6f8fc0, 0x4d71a8, 0x3c6098, 0, 255);
        else rbox((float)x0 + 1, (float)y0 + 1, (float)x1 - 1, (float)y1 - 1, 4, 0xa8b8d0, 0x8fa3c0, 0x7d93b4, 0, 255);
        clip_reset();
        int w = text_w(F_SEG, labels[k]);
        text_sh(F_SEG, (a + b - w) / 2, y0 + 19, labels[k], 0xffffff, 0x2a3446, -1);
    }
    fill(mid, y0 + 1, mid + 1, y1 - 1, 0x3b4c66);
}

static void tab_bar(void) {
    vgrad(0, TAB_Y, VIEW_W, TAB_Y + 23, 0x3c3c3c, 0x1c1c1c);
    fill(0, TAB_Y + 23, VIEW_W, VIEW_H, 0x000000);
    hline(0, VIEW_W, TAB_Y, 0x5e5e5e, 255);
    const Mask *icons[T_COUNT] = { &art_tab_store, &art_tab_installed, &art_tab_updates };
    int updates = 0;
    for (int i = 0; i < n_games; ++i) updates += update_available(&games[i]);
    for (int t = 0; t < T_COUNT; ++t) {
        int cx = 107 + t * 80;
        if (t == ui.tab) rbox((float)(cx - 36), (float)(TAB_Y + 3), (float)(cx + 36), (float)(VIEW_H - 2), 3, 0x4a4a4a, 0x2a2a2a, 0, 0, 200);
        const Mask *m = icons[t];
        if (t == ui.tab) mask_fill(m, cx - m->w / 2, TAB_Y + 4, 0x9ee0ff, 0x1a7ee8, 255);
        else mask_fill(m, cx - m->w / 2, TAB_Y + 4, 0x9a9a9a, 0x6c6c6c, 255);
        int w = text_w(F_TAB, tab_names[t]);
        text(F_TAB, cx - w / 2, TAB_Y + 41, tab_names[t], t == ui.tab ? 0xffffff : 0x9a9a9a, 255);
        if (t == T_UPDATES && updates) { /* the red badge */
            char n[8];
            snprintf(n, sizeof n, "%d", updates);
            int bw = text_w(F_SMALLB, n) + 10, bx = cx + 6;
            rbox((float)bx - 1, (float)TAB_Y + 1, (float)(bx + bw + 1), (float)TAB_Y + 19, 9, 0xffffff, 0xffffff, 0, 0, 255);
            rbox((float)bx + 1, (float)TAB_Y + 3, (float)(bx + bw - 1), (float)TAB_Y + 17, 7, 0xff7b6b, 0xd8180a, 0, 0, 255);
            text(F_SMALLB, bx + 5, TAB_Y + 14, n, 0xffffff, 255);
        }
    }
}

/* the icon, with iPhone OS's gloss over it; a blank tile while GitHub hasn't sent it */
static void icon(const Game *g, int x, int y, int s) {
    float r = s * 0.18f;
    rbox((float)x, (float)y + 1, (float)(x + s), (float)(y + s + 1), r, 0x000000, 0x000000, 0, 0, 60);
    if (g->icon.w) img_draw(&g->icon, x, y, s, s, r, 255);
    else {
        rbox((float)x, (float)y, (float)(x + s), (float)(y + s), r, 0xe8eaee, 0xb0b6c0, 0, 0, 255);
        mask_fill(&art_star, x + (s - art_star.w) / 2, y + (s - art_star.h) / 2, 0xffffff, 0xd0d4dc, 255);
    }
    clip_set(x, y, x + s, y + s / 2);
    rbox((float)x - s * 0.2f, (float)y - s * 0.6f, (float)(x + s + s * 0.2f), (float)(y + s * 0.48f), s * 0.6f, 0xffffff, 0xffffff, 0, 0, 40);
    clip_reset();
}

static void fmt_size(unsigned n, char *out, size_t sz) {
    if (n >= 1 << 20) snprintf(out, sz, "%u.%u MB", n >> 20, (n % (1 << 20)) * 10 >> 20);
    else snprintf(out, sz, "%u KB", (n + 1023) >> 10);
}

static const char *action_label(const Game *g) {
    if (net.state == NET_BUSY && net.what == NJ_INSTALL && &games[net.game] == g) return "";
    if (update_available(g)) return "UPDATE";
    if (g->installed) return "OPEN";
    if (g->asset[0]) return "GET";
    return g->checked == 2 ? "SOON" : "";
}

static void row_meta(const Game *g, int tab, char *m, size_t n) {
    if (net.state == NET_BUSY && net.what == NJ_INSTALL && &games[net.game] == g)
        snprintf(m, n, "Installing\xe2\x80\xa6 %u%%", net.total ? (unsigned)(net.got * 100ull / net.total) : 0);
    else if (tab == T_UPDATES) {
        if (update_available(g)) snprintf(m, n, "Version %s \xe2\x86\x92 %s", g->version[0] ? g->version : "unknown", g->latest);
        else if (!g->installed && g->latest[0]) snprintf(m, n, "Not on your card \xc2\xb7 %s on GitHub", g->latest);
        else if (!g->installed) snprintf(m, n, g->checked == 2 ? "No release on GitHub yet" : "Not on your card");
        else if (g->version[0]) snprintf(m, n, "Up to date \xc2\xb7 %s", g->version);
        else if (g->latest[0]) snprintf(m, n, "Installed \xc2\xb7 GitHub has %s", g->latest);
        else snprintf(m, n, "Installed");
    } else if (!g->installed)
        snprintf(m, n, g->latest[0] ? "Not on your card \xc2\xb7 Free" : "Not on your card");
    else if (g->needs[0] && !g->has_ipg)
        snprintf(m, n, "Needs %s", g->needs);
    else if (tab == T_INSTALLED && g->version[0])
        snprintf(m, n, "Version %s \xc2\xb7 played %d time%s", g->version, g->plays, g->plays == 1 ? "" : "s");
    else if (g->plays)
        snprintf(m, n, "Played %d time%s", g->plays, g->plays == 1 ? "" : "s");
    else
        snprintf(m, n, "Installed \xc2\xb7 not played yet");
}

static void row(int tab, int i, int y, int lit) {
    const Game *g = &games[item_game(tab, i)];
    if (lit) vgrad(0, y, VIEW_W, y + ROW_H, C_SEL0, C_SEL1);
    else {
        vgrad(0, y, VIEW_W, y + ROW_H, 0xe4e5e8, 0xc4c6ca);
        hline(0, VIEW_W, y, 0xffffff, 140);
    }
    hline(0, VIEW_W, y + ROW_H - 1, lit ? 0x003a9a : 0x8c8f94, 255);
    uint32_t t0 = lit ? 0xffffff : C_TEXT, t1 = lit ? 0xe6f0ff : C_GREY;
    int x = 24;
    icon(g, x, y + 4, 44);
    int tx = x + 54;
    char m[160];
    row_meta(g, tab, m, sizeof m);
    const char *act = action_label(g);
    int right = 336, aw = text_w(F_SMALLB, act);
    text_fit(F_SMALL, tx, y + 15, right - tx - aw - 10, g->publisher, t1);
    text_fit(F_TITLE, tx, y + 32, right - tx - aw - 10, g->name, t0);
    if (net.state == NET_BUSY && net.what == NJ_INSTALL && &games[net.game] == g) { /* a progress bar */
        int pw = right - tx - 10, done = net.total ? (int)(pw * (unsigned long long)net.got / net.total) : 0;
        rbox((float)tx, (float)(y + 39), (float)(tx + pw), (float)(y + 46), 3.5f, 0x8a8e96, 0xb0b4ba, 0, 0, 255);
        if (done > 4) rbox((float)tx, (float)(y + 39), (float)(tx + done), (float)(y + 46), 3.5f, 0x9cd0ff, 0x2a86e8, 0, 0, 255);
    } else
        text_fit(F_SMALL, tx, y + 46, right - tx - 4, m, t1);
    if (*act) text(F_SMALLB, right - aw, y + 31, act, lit ? 0xffffff : 0x50545c, 255);
    mask_fill(&art_chevron, right + 6, y + 21, lit ? 0xffffff : 0x70747a, lit ? 0xffffff : 0x70747a, 255);
}

/* the icon's colour, made bright enough to carry white words */
static uint32_t banner_colour(const Game *g) {
    uint32_t c = g->icon.w ? img_average(&g->icon) : 0x4a6a9a;
    int r = c >> 16 & 255, gg = c >> 8 & 255, b = c & 255, mx = r > gg ? (r > b ? r : b) : (gg > b ? gg : b);
    int mn = r < gg ? (r < b ? r : b) : (gg < b ? gg : b);
    if (mx < 8) return 0x4a6a9a;
    /* more colour, then the brightest channel to 170 */
    r = mn + (r - mn) * 3 / 2, gg = mn + (gg - mn) * 3 / 2, b = mn + (b - mn) * 3 / 2;
    mx = r > gg ? (r > b ? r : b) : (gg > b ? gg : b);
    r = r * 170 / mx, gg = gg * 170 / mx, b = b * 170 / mx;
    return (uint32_t)(r > 255 ? 255 : r) << 16 | (uint32_t)(gg > 255 ? 255 : gg) << 8 | (uint32_t)(b > 255 ? 255 : b);
}

static void banner(int tab, int i, int x0, int y0, int x1, int y1, int lit) {
    const Game *g = &games[item_game(tab, i)];
    uint32_t avg = banner_colour(g);
    uint32_t top = mix(avg, 0xffffff, 110), mid = mix(avg, 0xffffff, 30), bot = mix(avg, 0x000000, 40);
    if (lit) rbox((float)x0 - 3, (float)y0 - 3, (float)x1 + 3, (float)y1 + 3, 9, 0x4ab0ff, 0x0a70f0, 0, 0, 255);
    rbox((float)x0, (float)y0, (float)x1, (float)y1, 7, 0x202428, 0x202428, 0, 0, 255);
    rbox((float)x0 + 1, (float)y0 + 1, (float)x1 - 1, (float)y1 - 1, 6, top, mid, bot, 0, 255);
    int s = y1 - y0 - 16, ix = x0 + 8, iy = y0 + 8;
    icon(g, ix, iy, s);
    int tx = ix + s + 9, w = x1 - 8 - tx;
    char sub[32];
    if (g->year) snprintf(sub, sizeof sub, "%d", g->year);
    else sub[0] = 0;
    clip_set(tx, y0, x1 - 4, y1);
    /* the name, on two lines if it needs them, with the shadow iPhone OS puts under white words */
    int font = text_w(F_BIG, g->name) <= w ? F_BIG : F_TITLE;
    int lines = font == F_TITLE ? text_lines(F_TITLE, w, g->name) : 1;
    if (lines > 2) lines = 2;
    int lh = 16, ny = lines == 2 ? y0 + 24 : y0 + 31;
    text_wrap(font, tx, ny + 1, w, lh, 2, g->name, 0x000000);
    text_wrap(font, tx, ny, w, lh, 2, g->name, 0xffffff);
    if (sub[0]) {
        int sy = ny + (lines - 1) * lh + 15;
        text(F_SMALLB, tx, sy + 1, sub, 0x000000, 90);
        text(F_SMALLB, tx, sy, sub, 0xf0f4ff, 255);
    }
    clip_reset();
}

/* ---------------------------------------------------------------------------------------------
 * The screens */

static void draw_list(void) {
    int tab = ui.tab;
    make_order(tab);
    nav_bar();
    if (tab == T_STORE) segmented(ui.sel[tab] == -1);
    else nav_title(tab_names[tab]);
    if (tab == T_UPDATES) {
        int lit = ui.sel[tab] == -1, busy = net.state == NET_BUSY && net.what == NJ_REFRESH;
        int w = text_w(F_SEG, "Check Now") + 18;
        if (busy) spinner(VIEW_W - 62 - w / 2, NAV_Y + 21, 8, 0xffffff);
        else bar_button(VIEW_W - 62 - w, NAV_Y + 7, VIEW_W - 62, NAV_Y + 35, "Check Now", 0, lit);
    }
    clip_area(0, TOP, VIEW_W, TAB_Y);
    vgrad(0, TOP, VIEW_W, TAB_Y, 0xa9afb7, 0x979da6);
    int sc = (int)ui.scroll[tab];
    if (!n_games) {
        text_wrap(F_BODYB, 40, TOP + 40, VIEW_W - 80, 17, 6,
                  "No games in the catalogue. Put catalog.txt back in the .ipodgames folder.", 0x30343a);
        clip_area(0, 0, VIEW_W, VIEW_H);
        return;
    }
    if (tab == T_INSTALLED && !n_rows(tab)) {
        text_wrap(F_BODYB, 50, TOP + 60, VIEW_W - 100, 17, 6,
                  "No games installed yet. Open one in Store and press GET.", 0x30343a);
        clip_area(0, 0, VIEW_W, VIEW_H);
        return;
    }
    int nb = n_banners(tab);
    if (nb) {
        int y0 = TOP - sc + 6, gap = 9, x0 = 22, x1 = VIEW_W - 22;
        if (nb == 1) banner(tab, 0, x0, y0, x1, y0 + BANNER_H, ui.sel[tab] == 0);
        else {
            int bw = (x1 - x0 - gap) / 2;
            banner(tab, 0, x0, y0, x0 + bw, y0 + BANNER_H, ui.sel[tab] == 0);
            banner(tab, 1, x1 - bw, y0, x1, y0 + BANNER_H, ui.sel[tab] == 1);
        }
    }
    if (tab == T_UPDATES) { /* the line above the rows: when GitHub last answered */
        int y = TOP - sc;
        vgrad(0, y, VIEW_W, y + 22, 0x8d96a2, 0x7a8390);
        char line[200];
        if (net.state == NET_BUSY && net.what == NJ_REFRESH) snprintf(line, sizeof line, "Checking GitHub\xe2\x80\xa6");
        else if (ui.checked_at) {
            struct tm lt;
            time_t t = ui.checked_at;
            localtime_r(&t, &lt);
            int n = 0;
            for (int i = 0; i < n_games; ++i) n += update_available(&games[i]);
            snprintf(line, sizeof line, "%s \xc2\xb7 checked %d:%02d %s", n ? (n == 1 ? "1 update" : "Updates available") : "Everything is up to date",
                     lt.tm_hour % 12 ? lt.tm_hour % 12 : 12, lt.tm_min, lt.tm_hour < 12 ? "AM" : "PM");
            if (n > 1) snprintf(line, sizeof line, "%d updates \xc2\xb7 checked %d:%02d %s", n, lt.tm_hour % 12 ? lt.tm_hour % 12 : 12,
                                lt.tm_min, lt.tm_hour < 12 ? "AM" : "PM");
        } else if (net.msg[0]) snprintf(line, sizeof line, "Offline: %s", net.msg);
        else snprintf(line, sizeof line, "Not checked yet: Check Now asks GitHub");
        text(F_SMALLB, 40, y + 15 + 1, line, 0x4a525e, 180);
        text_fit(F_SMALLB, 40, y + 15, VIEW_W - 80, line, 0xffffff);
    }
    for (int i = nb; i < n_items(tab); ++i) {
        int h, y = TOP - sc + item_y(tab, i, &h);
        if (y >= TAB_Y || y + h <= TOP) continue;
        row(tab, i, y, ui.sel[tab] == i);
    }
    clip_area(0, 0, VIEW_W, VIEW_H);
}

/* the page's buttons, in order: PLAY, UPDATE or GET */
enum { B_PLAY, B_UPDATE, B_GET };
static int page_buttons(const Game *g, int *b) {
    int n = 0;
    if (net.state == NET_BUSY && net.what == NJ_INSTALL && &games[net.game] == g) return 0;
    if (g->installed) b[n++] = B_PLAY;
    if (update_available(g)) b[n++] = B_UPDATE;
    else if (!g->installed && g->asset[0]) b[n++] = B_GET;
    return n;
}

static void fmt_date(const char *iso, char *out, size_t n) {
    static const char *mon[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    int y = 0, m = 0, d = 0;
    if (sscanf(iso, "%d-%d-%d", &y, &m, &d) == 3 && m >= 1 && m <= 12) snprintf(out, n, "%s %d, %d", mon[m - 1], d, y);
    else out[0] = 0;
}

/* where the page's buttons were drawn, on screen, for taps */
static int bx_of[2], bw_of[2], by0, by1, un_y0 = -1, un_y1 = -1;

/* the page's parts, from its top: the text box's lines, where Uninstall goes, the whole height */
typedef struct {
    int needs, box_y, blurb_lines, notes_lines, box_h, un_y, h;
} PageLayout;
#define PAGE_LH 15
#define BLURB_MAX 14
#define NOTES_MAX 16

static PageLayout page_layout(const Game *g) {
    PageLayout L = { 0 };
    L.needs = g->needs[0] != 0;
    L.box_y = 80 + (L.needs ? (g->installed && !g->has_ipg ? 42 : 28) : 0);
    L.blurb_lines = g->blurb[0] ? text_lines(F_BODY, VIEW_W - 72, g->blurb) : 0;
    if (L.blurb_lines > BLURB_MAX) L.blurb_lines = BLURB_MAX;
    L.notes_lines = g->notes[0] ? text_lines(F_BODY, VIEW_W - 72, g->notes) : 0;
    if (L.notes_lines > NOTES_MAX) L.notes_lines = NOTES_MAX;
    int lines = L.blurb_lines + (L.notes_lines ? L.notes_lines + 1 : 0);
    if (!lines) lines = 1;
    L.box_h = 12 + lines * PAGE_LH + (L.blurb_lines && L.notes_lines ? 5 : 0);
    L.un_y = g->installed ? L.box_y + L.box_h + 12 : -1;
    L.h = (g->installed ? L.un_y + 34 : L.box_y + L.box_h) + 12;
    return L;
}

static int page_max_scroll(const Game *g) {
    int m = page_layout(g).h - (TAB_Y - TOP);
    return m > 0 ? m : 0;
}

static void draw_page(void) {
    const Game *g = &games[ui.detail];
    int bb[2], nbb = page_buttons(g, bb);
    int last = nbb - 1 + (g->installed ? 1 : 0); /* Uninstall is after the top buttons */
    if (ui.dsel > last) ui.dsel = last > 0 ? last : 0;
    if (ui.pscroll > page_max_scroll(g)) ui.pscroll = (float)page_max_scroll(g);
    nav_bar();
    char back[24];
    snprintf(back, sizeof back, "%s", tab_names[ui.tab]);
    int bw = text_w(F_SEG, back) + 22;
    bar_button(46, NAV_Y + 7, 46 + bw, NAV_Y + 35, back, 11, 0);
    int tw = text_w(F_NAV, g->name);
    int tx = (VIEW_W - tw) / 2;
    if (tx < 46 + bw + 8) tx = 46 + bw + 8;
    text(F_NAV, tx, NAV_Y + 27, g->name, 0x4a5a70, 200);
    text_fit(F_NAV, tx, NAV_Y + 28, VIEW_W - 50 - tx, g->name, 0xffffff);

    clip_area(0, TOP, VIEW_W, TAB_Y);
    vgrad(0, TOP, VIEW_W, TAB_Y, 0xe2e5ea, 0xc9ced6);
    int o = TOP - (int)ui.pscroll; /* the page's top on screen */
    PageLayout L = page_layout(g);
    by0 = o + 10, by1 = o + 36;
    icon(g, 26, o + 8, 57);
    int x = 94;
    int b[2], nb = page_buttons(g, b);
    int right = 350;
    /* buttons, right to left */
    for (int k = nb - 1; k >= 0; --k) {
        const char *l = b[k] == B_PLAY ? "PLAY" : b[k] == B_UPDATE ? "UPDATE" : "GET";
        int w = text_w(F_BTN, l) + 26;
        int x0 = right - w, lit = ui.dsel == k;
        bx_of[k] = x0, bw_of[k] = w;
        uint32_t c0 = b[k] == B_PLAY ? 0x8ce06a : 0x8fb8f0, c1 = b[k] == B_PLAY ? 0x4cb830 : 0x5a8ad8, c2 = b[k] == B_PLAY ? 0x2a9a14 : 0x3a6cc4;
        if (lit) rbox((float)x0 - 3, (float)by0 - 3, (float)right + 3, (float)by1 + 3, 8, 0x4ab0ff, 0x0a70f0, 0, 0, 255);
        rbox((float)x0, (float)by0, (float)right, (float)by1, 5, 0x30363e, 0x30363e, 0, 0, 255);
        rbox((float)x0 + 1, (float)by0 + 1, (float)right - 1, (float)by1 - 1, 4, c0, c1, c2, 0, 255);
        text_sh(F_BTN, x0 + 13, by1 - 8, l, 0xffffff, 0x203020, -1);
        right = x0 - 8;
    }
    if (net.state == NET_BUSY && net.what == NJ_INSTALL && &games[net.game] == g) {
        int x0 = 252, x1 = 350, done = net.total ? (int)((x1 - x0) * (unsigned long long)net.got / net.total) : 0;
        text(F_SMALLB, x0, by0 + 8, "Installing\xe2\x80\xa6", 0x30343a, 255);
        rbox((float)x0, (float)by0 + 14, (float)x1, (float)by0 + 22, 4, 0x8a8e96, 0xb0b4ba, 0, 0, 255);
        if (done > 6) rbox((float)x0, (float)by0 + 14, (float)(x0 + done), (float)by0 + 22, 4, 0x9cd0ff, 0x2a86e8, 0, 0, 255);
        right = x0 - 8;
    }
    int tw2 = right - x;
    text_fit(F_BIG, x, o + 26, tw2, g->name, C_TEXT);
    text_fit(F_SMALL, x, o + 42, tw2, g->publisher, C_GREY);
    char line[160], date[24], size[24];
    fmt_date(g->published, date, sizeof date);
    fmt_size(g->asset_size, size, sizeof size);
    if (g->installed && !g->version[0] && g->latest[0]) snprintf(line, sizeof line, "Version not known \xc2\xb7 GitHub has %s", g->latest);
    else if (g->installed && g->version[0]) snprintf(line, sizeof line, "Version %s%s%s", g->version, date[0] && !update_available(g) ? " \xc2\xb7 " : "",
                                                 !update_available(g) ? date : "");
    else if (g->latest[0]) snprintf(line, sizeof line, "%s %s \xc2\xb7 %s%s%s", g->installed ? "GitHub has" : "Version", g->latest, size, date[0] ? " \xc2\xb7 " : "", date);
    else snprintf(line, sizeof line, g->checked == 2 ? "No release on GitHub yet" : "github.com/%s", g->repo);
    text_fit(F_SMALL, x, o + 56, VIEW_W - 30 - x, line, C_GREY);
    snprintf(line, sizeof line, "github.com/%s", g->repo);
    text_fit(F_SMALL, x, o + 70, VIEW_W - 30 - x, line, 0x3a68b0);

    /* what the player brings, then the words and the release's notes, in a white box */
    if (L.needs) {
        int y = o + 80;
        snprintf(line, sizeof line, "Needs %s", g->needs);
        int ok = g->installed && g->has_ipg, where = g->installed && !ok;
        rbox(24, (float)y, VIEW_W - 24, (float)(y + (where ? 36 : 22)), 6, ok ? 0xdff3d4 : 0xfff2c8, ok ? 0xcfe9c0 : 0xf6e2a6, 0, 0, 255);
        if (where) { /* the folder it goes in, from the card's root */
            const char *rel = g->dir;
            size_t rl = strlen(card_root());
            if (!strncmp(rel, card_root(), rl) && rel[rl] == '/') rel += rl + 1;
            char w[360];
            snprintf(w, sizeof w, "Copy it to %s", rel);
            text_fit(F_SMALL, 34, y + 29, VIEW_W - 68, w, 0x5a4a20);
        }
        const char *st = !g->installed ? "" : ok ? "Found" : "Not there yet";
        int sw = text_w(F_SMALLB, st);
        text(F_SMALLB, VIEW_W - 34 - sw, y + 15, st, ok ? 0x2a7a18 : 0x9a5a00, 255);
        text_fit(F_SMALLB, 34, y + 15, VIEW_W - 34 - sw - 10 - 34, line, 0x3a3a30);
    }
    int y = o + L.box_y;
    rbox(24, (float)y, VIEW_W - 24, (float)(y + L.box_h), 8, 0xb4b8be, 0xb4b8be, 0, 0, 255);
    rbox(25, (float)y + 1, VIEW_W - 25, (float)(y + L.box_h - 1), 7, 0xffffff, 0xf6f6f8, 0, 0, 255);
    int ty = y + 17;
    if (L.blurb_lines) {
        text_wrap(F_BODY, 36, ty, VIEW_W - 72, PAGE_LH, L.blurb_lines, g->blurb, 0x202020);
        ty += L.blurb_lines * PAGE_LH + 5;
    }
    if (L.notes_lines) {
        char h[64];
        snprintf(h, sizeof h, "What's New in %s", g->latest);
        text(F_BODYB, 36, ty, h, 0x202020, 255);
        text_wrap(F_BODY, 36, ty + PAGE_LH, VIEW_W - 72, PAGE_LH, L.notes_lines, g->notes, 0x404448);
    }
    /* Uninstall: iPhone OS's red button, at the very bottom */
    un_y0 = un_y1 = -1;
    if (g->installed) {
        int uy = o + L.un_y, lit = ui.dsel == nbb;
        un_y0 = uy, un_y1 = uy + 34;
        if (lit) rbox(21, (float)uy - 3, VIEW_W - 21, (float)uy + 37, 9, 0x4ab0ff, 0x0a70f0, 0, 0, 255);
        rbox(24, (float)uy, VIEW_W - 24, (float)uy + 34, 7, 0x5a1010, 0x5a1010, 0, 0, 255);
        rbox(25, (float)uy + 1, VIEW_W - 25, (float)uy + 33, 6, 0xf4a0a0, 0xdc3a3a, 0xc41a1c, 0, 255);
        int w = text_w(F_BTN, "Uninstall");
        text_sh(F_BTN, (VIEW_W - w) / 2, uy + 23, "Uninstall", 0xffffff, 0x501010, -1);
    }
    clip_area(0, 0, VIEW_W, VIEW_H);
}

static int alert_by; /* where the alert's buttons were drawn */

static void draw_alert(void) {
    for (int i = 0; i < VIEW_W * VIEW_H; ++i) frame[i] = mix(frame[i], 0, 110);
    int lines = text_lines(F_BODY, 210, ui.alert_msg);
    if (lines > 5) lines = 5;
    int h = 40 + lines * 16 + 48, x0 = 70, x1 = VIEW_W - 70, y0 = (VIEW_H - h) / 2, y1 = y0 + h;
    rbox((float)x0 - 1, (float)y0 - 1, (float)x1 + 1, (float)y1 + 1, 11, 0xdfe6f2, 0x8090b0, 0, 0, 255);
    rbox((float)x0 + 1, (float)y0 + 1, (float)x1 - 1, (float)y1 - 1, 10, 0x2f4a7c, 0x142a58, 0, 0, 235);
    clip_set(x0, y0, x1, y0 + 26);
    rbox((float)x0 - 40, (float)y0 - 60, (float)x1 + 40, (float)y0 + 26, 60, 0xffffff, 0xffffff, 0, 0, 30);
    clip_reset();
    int tw = text_w(F_BODYB, ui.alert_title);
    text_sh(F_BODYB, (VIEW_W - tw) / 2, y0 + 24, ui.alert_title, 0xffffff, 0x000000, -1);
    text_wrap(F_BODY, (VIEW_W - 210) / 2, y0 + 44, 210, 16, 5, ui.alert_msg, 0xffffff);
    int bx0 = x0 + 14, bx1 = x1 - 14, by = y1 - 40;
    alert_by = by;
    if (!ui.confirm) {
        rbox((float)bx0, (float)by, (float)bx1, (float)(by + 28), 6, 0x0a1430, 0x0a1430, 0, 0, 255);
        rbox((float)bx0 + 1, (float)by + 1, (float)bx1 - 1, (float)(by + 27), 5, 0x9aacd0, 0x6a82b4, 0x4e6aa4, 0, 255);
        text_sh(F_BTN, (VIEW_W - text_w(F_BTN, "OK")) / 2, by + 19, "OK", 0xffffff, 0x101830, -1);
        return;
    }
    const char *labels[2] = { "Cancel", "Uninstall" };
    int mid = VIEW_W / 2;
    for (int k = 0; k < 2; ++k) {
        int a = k ? mid + 4 : bx0, b = k ? bx1 : mid - 4;
        if (ui.confirm_sel == k) rbox((float)a - 3, (float)by - 3, (float)b + 3, (float)(by + 31), 8, 0x8ad0ff, 0x3aa0ff, 0, 0, 255);
        rbox((float)a, (float)by, (float)b, (float)(by + 28), 6, 0x0a1430, 0x0a1430, 0, 0, 255);
        if (k) rbox((float)a + 1, (float)by + 1, (float)b - 1, (float)(by + 27), 5, 0xf4a0a0, 0xdc3a3a, 0xc41a1c, 0, 255);
        else rbox((float)a + 1, (float)by + 1, (float)b - 1, (float)(by + 27), 5, 0x9aacd0, 0x6a82b4, 0x4e6aa4, 0, 255);
        text_sh(F_BTN, (a + b - text_w(F_BTN, labels[k])) / 2, by + 19, labels[k], 0xffffff, 0x101830, -1);
    }
}

static void draw(void) {
    fb = frame;
    clip_area(0, 0, VIEW_W, VIEW_H);
    status_bar();
    if (ui.detail >= 0) draw_page();
    else draw_list();
    tab_bar();
    if (ui.alert) draw_alert();
    present(frame);
}

/* ---------------------------------------------------------------------------------------------
 * Doing things */

static void play(int gi) {
    Game *g = &games[gi];
    /* a check with GitHub carries on underneath; only a game being installed has to wait */
    if (net.state == NET_BUSY && net.what == NJ_INSTALL) {
        alert("One Moment", net.game == gi ? "This game is still being installed." :
              "Another game is being installed. Try again when it has finished.");
        return;
    }
    if (!g->installed) {
        alert("Not Installed", g->asset[0] ? "Press GET to install it from GitHub first." : "It isn't on your card, and GitHub hasn't given a release to install.");
        return;
    }
    int status = run_game(g->dir, g->id);
    if (status < 0) {
        char m[200];
        snprintf(m, sizeof m, "%s couldn't be started. Its folder may be incomplete: GET it again from its page.", g->name);
        alert("Cannot Open", m);
        return;
    }
    g->plays++;
    g->last_played = (long)time(0);
    card_scan();
    state_save();
}

static void install(int gi) {
    if (net.state == NET_BUSY) return;
    net_install(gi);
    if (net.state == NET_FAILED) {
        alert("Cannot Install", net.msg);
        net.state = NET_IDLE;
    }
}

static void refresh(int by_hand) {
    if (net.state == NET_BUSY) return;
    ui.checking_shown = by_hand;
    net_refresh();
    if (net.state == NET_FAILED) {
        if (by_hand) alert("Cannot Connect", net.msg);
        net.state = NET_IDLE;
    }
}

static void ask_uninstall(int gi) {
    const Game *g = &games[gi];
    if (net.state == NET_BUSY && net.what == NJ_INSTALL) {
        alert("One Moment", "A game is being installed. Try again when it has finished.");
        return;
    }
    char m[200];
    snprintf(m, sizeof m, "%s and its saves will be deleted from your card. Your .ipg stays, so GET puts it back ready to play.", g->name);
    alert("Uninstall?", m);
    snprintf(ui.alert_title, sizeof ui.alert_title, "Uninstall %s?", g->name);
    ui.confirm = gi + 1, ui.confirm_sel = 0;
}

static void confirm_press(void) {
    int gi = ui.confirm - 1, yes = ui.confirm_sel == 1;
    ui.alert = 0, ui.confirm = 0;
    if (!yes || gi < 0 || gi >= n_games) return;
    char err[160];
    if (!game_uninstall(gi, err, sizeof err)) {
        char m[220];
        snprintf(m, sizeof m, "%s couldn't be uninstalled: %s", games[gi].name, err);
        alert("Cannot Uninstall", m);
    }
    ui.dsel = 0, ui.pscroll = 0;
}

static void page_press(int k) {
    const Game *g = &games[ui.detail];
    int b[2], n = page_buttons(g, b);
    if (k == n && g->installed) {
        ask_uninstall(ui.detail);
        return;
    }
    if (k < 0 || k >= n) return;
    if (b[k] == B_PLAY) play(ui.detail);
    else install(ui.detail);
}

static void open_item(int tab, int i) {
    if (i == -1) {
        if (tab == T_STORE) ui.seg ^= 1;
        else if (tab == T_UPDATES) refresh(1);
        return;
    }
    int gi = item_game(tab, i);
    if (gi < 0) return;
    ui.detail = gi;
    ui.dsel = 0, ui.pscroll = 0;
}

static void move(int d) {
    if (ui.detail >= 0) {
        const Game *g = &games[ui.detail];
        int b[2], n = page_buttons(g, b), un = g->installed ? n : -1;
        float max = (float)page_max_scroll(g), step = 30;
        if (d > 0) {
            if (ui.dsel < n - 1 && ui.pscroll == 0) ++ui.dsel;
            else if (ui.pscroll < max) {
                ui.pscroll = ui.pscroll + step < max ? ui.pscroll + step : max;
                if (ui.pscroll >= max && un >= 0) ui.dsel = un;
            } else if (un >= 0)
                ui.dsel = un;
        } else {
            if (ui.dsel == un && un >= 0) ui.dsel = n > 0 ? n - 1 : 0;
            else if (ui.pscroll > 0) ui.pscroll = ui.pscroll - step > 0 ? ui.pscroll - step : 0;
            else if (ui.dsel > 0) --ui.dsel;
        }
        return;
    }
    int tab = ui.tab, lo = has_bar_item(tab) ? -1 : 0, hi = n_items(tab) - 1;
    int s = ui.sel[tab] + d;
    if (s < lo) s = lo;
    if (s > hi) s = hi;
    ui.sel[tab] = s;
    show_selected(tab);
    if (s == -1 || s == 0) ui.scroll[tab] = 0;
}

static void set_tab(int t) {
    ui.detail = -1;
    ui.tab = (t + T_COUNT) % T_COUNT;
    if (ui.sel[ui.tab] >= n_items(ui.tab)) ui.sel[ui.tab] = n_items(ui.tab) - 1;
    clamp_scroll(ui.tab);
}

static int hit(int x, int y, int x0, int y0, int x1, int y1) { return x >= x0 && x < x1 && y >= y0 && y < y1; }

static void tap(int x, int y) {
    if (ui.alert) {
        if (!ui.confirm) ui.alert = 0;
        else if (y >= alert_by - 6 && y < alert_by + 34 && x >= 70 && x < VIEW_W - 70) ui.confirm_sel = x >= VIEW_W / 2, confirm_press();
        return;
    }
    if (y >= TAB_Y) {
        for (int t = 0; t < T_COUNT; ++t)
            if (hit(x, y, 107 + t * 80 - 40, TAB_Y, 107 + t * 80 + 40, VIEW_H)) set_tab(t);
        return;
    }
    if (ui.detail >= 0) {
        if (hit(x, y, 30, NAV_Y, 160, NAV_Y + NAV_H)) {
            ui.detail = -1;
            return;
        }
        const Game *g = &games[ui.detail];
        int b[2], n = page_buttons(g, b);
        if (y < TOP) return;
        for (int k = 0; k < n; ++k)
            if (hit(x, y, bx_of[k] - 4, by0 - 6, bx_of[k] + bw_of[k] + 4, by1 + 6)) ui.dsel = k, page_press(k);
        if (g->installed && un_y0 >= 0 && hit(x, y, 24, un_y0, VIEW_W - 24, un_y1)) ui.dsel = n, page_press(n);
        return;
    }
    int tab = ui.tab;
    if (y < TOP) {
        if (tab == T_STORE && hit(x, y, 107, NAV_Y, 268, NAV_Y + NAV_H)) ui.seg = x >= 188;
        if (tab == T_UPDATES && hit(x, y, VIEW_W - 170, NAV_Y, VIEW_W - 40, NAV_Y + NAV_H)) refresh(1);
        return;
    }
    int cy = y - TOP + (int)ui.scroll[tab];
    int nb = n_banners(tab);
    if (nb && cy < BANNERS_H) {
        int i = nb == 2 && x >= VIEW_W / 2 ? 1 : 0;
        ui.sel[tab] = i;
        open_item(tab, i);
        return;
    }
    for (int i = nb; i < n_items(tab); ++i) {
        int h, iy = item_y(tab, i, &h);
        if (cy >= iy && cy < iy + h) {
            ui.sel[tab] = i;
            open_item(tab, i);
        }
    }
}

static int handle(int kind, int a, int b, int c) {
    if (kind == 'w') {
        if (ui.alert) {
            if (!ui.confirm) return 0;
            ui.wheel += a;
            if (ui.wheel >= WHEEL_STEP || ui.wheel <= -WHEEL_STEP) ui.confirm_sel = ui.wheel < 0, ui.wheel = 0;
            return 1;
        }
        ui.wheel += a;
        int moved = 0;
        while (ui.wheel >= WHEEL_STEP) ui.wheel -= WHEEL_STEP, move(-1), moved = 1; /* anticlockwise: up */
        while (ui.wheel <= -WHEEL_STEP) ui.wheel += WHEEL_STEP, move(1), moved = 1;
        return moved;
    }
    if (kind == 'k') {
        if (!a) return 0;
        if (ui.alert) {
            if (ui.confirm) {
                if (b == K_CENTRE) confirm_press();
                else if (b == K_RETURN) ui.alert = 0, ui.confirm = 0;
                else if (b == K_PREV || b == K_NEXT) ui.confirm_sel = b == K_NEXT;
            } else if (b == K_CENTRE || b == K_RETURN || b == K_PLAY)
                ui.alert = 0;
            return 1;
        }
        switch (b) {
        case K_CENTRE:
            if (ui.detail >= 0) page_press(ui.dsel);
            else open_item(ui.tab, ui.sel[ui.tab]);
            break;
        case K_RETURN:
            if (ui.detail >= 0) ui.detail = -1;
            break;
        case K_PREV: set_tab(ui.tab - 1); break;
        case K_NEXT: set_tab(ui.tab + 1); break;
        case K_PLAY: {
            int gi = ui.detail >= 0 ? ui.detail : item_game(ui.tab, ui.sel[ui.tab]);
            if (gi >= 0) play(gi);
            else if (ui.tab == T_UPDATES) refresh(1);
            break;
        }
        default: return 0;
        }
        return 1;
    }
    if (kind == 't') {
        if (a == 'd') ui.touch = 1, ui.tx = b, ui.ty = c, ui.ty0 = c, ui.tmoved = 0, ui.scroll0 = ui.detail >= 0 ? ui.pscroll : ui.scroll[ui.tab];
        else if (a == 'm' && ui.touch) {
            if (abs(c - ui.ty0) > 8 || abs(b - ui.tx) > 8) ui.tmoved = 1;
            if (ui.tmoved && ui.detail >= 0 && !ui.alert && ui.ty0 > TOP && ui.ty0 < TAB_Y) {
                float s = ui.scroll0 - (float)(c - ui.ty0), max = (float)page_max_scroll(&games[ui.detail]);
                ui.pscroll = s < 0 ? 0 : s > max ? max : s;
                return 1;
            }
            if (ui.tmoved && ui.detail < 0 && !ui.alert && ui.ty0 > TOP && ui.ty0 < TAB_Y) {
                ui.scroll[ui.tab] = ui.scroll0 - (float)(c - ui.ty0);
                clamp_scroll(ui.tab);
                return 1;
            }
        } else if (a == 'u' && ui.touch) {
            ui.touch = 0;
            if (!ui.tmoved) tap(ui.tx, ui.ty);
            return 1;
        }
        return 0;
    }
    return 0;
}

int store_main(void) {
    catalogue_load();
    ui.sel[T_STORE] = 0, ui.sel[T_INSTALLED] = 0, ui.sel[T_UPDATES] = 0;
    draw();
    refresh(0);
    uint64_t last = now_us();
    int last_state = net.state;
    unsigned icons_seen = net.icons;
    while (!quit_asked()) {
        int busy = net.state == NET_BUSY;
        wait_event(busy ? 80 : 500);
        int dirty = 0, kind, a, b, c;
        while (next_event(&kind, &a, &b, &c)) dirty |= handle(kind, a, b, c) | (kind == 't' && a == 'u');
        if (net.icons != icons_seen) icons_seen = net.icons, icons_reload(), dirty = 1; /* tiles fill in as icons land */
        if (net.state == NET_DONE || net.state == NET_FAILED) {
            int what = net.what, failed = net.state == NET_FAILED;
            char msg[160];
            snprintf(msg, sizeof msg, "%s", net.msg);
            int gi = net.game;
            net_finish();
            if (what == NJ_REFRESH) {
                if (!failed) ui.checked_at = (long)time(0), net.msg[0] = 0;
                else if (ui.checking_shown) alert("Cannot Connect to GitHub", msg);
                if (!failed) snprintf(net.msg, sizeof net.msg, "%s", "");
                else snprintf(net.msg, sizeof net.msg, "%s", msg);
            } else if (failed) {
                char m[220];
                snprintf(m, sizeof m, "%s couldn't be installed: %s", games[gi].name, msg);
                alert("Cannot Install", m);
            }
            for (int t = 0; t < T_COUNT; ++t) {
                if (ui.sel[t] >= n_items(t)) ui.sel[t] = n_items(t) - 1;
                clamp_scroll(t);
            }
            if (ui.detail >= n_games) ui.detail = -1;
            dirty = 1;
        }
        if (quit_asked()) break; /* Q2 Pod is ending us (maybe from inside a game): draw nothing more */
        if (dirty || busy || net.state != last_state || now_us() - last > 1000000) {
            draw();
            last = now_us();
            last_state = net.state;
        }
    }
    state_save();
    return 0;
}
