/* iPod Classic: Collection for the Shanling Q2 under Q2 Pod: a store-style front end, after the iPhone OS 2 App
 * Store, for the card ports of the click-wheel iPod games. The games aren't built in: each is a
 * GitHub repository in the catalogue, installed, updated and launched from its latest release.
 *
 * Shared declarations for every file in src/. */
#ifndef IP_H
#define IP_H
#include <stddef.h>
#include <stdint.h>

#define VIEW_W 375 /* the UI's landscape view: the portrait panel turned */
#define VIEW_H 320

/* Q2 Pod's AWTK key codes */
#define K_RETURN 170
#define K_PLAY 171
#define K_CENTRE 218
#define K_PREV 222
#define K_NEXT 223

#define MAX_GAMES 32

/* ---------------------------------------------------------------------------------------------
 * q2.c: the platform */
uint64_t now_us(void);
void present(const uint32_t *frame); /* a VIEW_W x VIEW_H XRGB frame onto the panel */
int quit_asked(void);
int next_event(int *kind, int *a, int *b, int *c); /* 'k' (a 1 down/0 up, b code), 't' (a 'd'/'m'/'u', b x, c y), 'w' (a travel) */
int wait_event(int ms);                            /* 1 if input is waiting, after at most ms */
const char *app_dir(void);                         /* this card app's folder */
const char *card_root(void);                       /* the card's root, /mnt/mmc on the Q2 */
int run_game(const char *dir, const char *id);     /* runs dir/q2-<id> with Q2 Pod's input relayed to it; its exit status, -1 if it didn't start */

/* ---------------------------------------------------------------------------------------------
 * gfx.c: drawing onto a VIEW_W x VIEW_H frame */
typedef struct {
    int w, h;
    uint32_t *px; /* ARGB, straight alpha */
} Img;

typedef struct {
    int w, h;
    const unsigned char *a;
} Mask;

typedef struct {
    short cp, w, h, x, y, adv16; /* adv16: advance in 1/16 px */
    int off;
} Glyph;

typedef struct {
    const Glyph *g;
    int n, asc, desc;
    const unsigned char *a;
} Font;

enum { F_STATUS, F_NAV, F_SEG, F_TITLE, F_SMALL, F_SMALLB, F_TAB, F_BODY, F_BIG, F_BTN, F_BODYB, F_COUNT };
extern const Font fonts[F_COUNT];
extern const Mask art_tab_store, art_tab_installed, art_tab_updates, art_chevron, art_star;

extern uint32_t *fb; /* the frame being drawn */
void clip_set(int x0, int y0, int x1, int y1);
void clip_reset(void);
void clip_area(int x0, int y0, int x1, int y1); /* clip_set and clip_reset stay inside it */
uint32_t mix(uint32_t a, uint32_t b, int t); /* t 0..256 from a to b */
void blend(int x, int y, uint32_t c, int a); /* a 0..255 */
void fill(int x0, int y0, int x1, int y1, uint32_t c);
void vgrad(int x0, int y0, int x1, int y1, uint32_t top, uint32_t bot);
void hline(int x0, int x1, int y, uint32_t c, int a);
/* a rounded box, anti-aliased, filled top to bottom from c0 to c1 (and from c1 to c2 below mid,
 * if c2 isn't 0: iPhone OS's two-tone gloss). point: a left arrow of that depth (a Back button) */
void rbox(float x0, float y0, float x1, float y1, float r, uint32_t c0, uint32_t c1, uint32_t c2, int point, int alpha);
void mask_fill(const Mask *m, int x, int y, uint32_t top, uint32_t bot, int alpha);
void img_draw(const Img *im, int x, int y, int w, int h, float radius, int alpha); /* scaled, corners rounded */
int text_w(int font, const char *s);
int text(int font, int x, int y, const char *s, uint32_t c, int alpha); /* y: the baseline; returns the end x */
int text_fit(int font, int x, int y, int maxw, const char *s, uint32_t c); /* cut with an ellipsis */
int text_wrap(int font, int x, int y, int w, int lh, int max_lines, const char *s, uint32_t c); /* the lines drawn */
int text_lines(int font, int w, const char *s);
Img png_load(const char *path); /* w 0 if it can't */
void img_free(Img *i);
uint32_t img_average(const Img *im);
int inflate_raw(const uint8_t *in, unsigned inlen, uint8_t *out, unsigned outlen); /* 0 ok */

/* ---------------------------------------------------------------------------------------------
 * net.c: the catalogue on GitHub, releases, downloads and installs (libcurl, opened at run time) */
typedef struct {
    char repo[80];     /* owner/name, as on GitHub */
    char id[16];       /* the card folder less its dot: the repository's name less q2-, lower case */
    char name[40];
    char publisher[40];
    int year;          /* the iPod game it comes from */
    char needs[80];    /* what the player supplies, e.g. "your Vortex .ipg (2006)" */
    char blurb[400];
    /* from GitHub */
    char latest[32];   /* the latest release's tag, "" unknown */
    char published[24];
    char notes[600];
    char asset[300];   /* the release's card zip */
    unsigned asset_size;
    int checked;       /* 1 asked GitHub, 2 got an answer */
    /* on the card */
    int installed, has_ipg;
    char version[32];  /* the release this store installed, "" if not known */
    int at_root;       /* catalog.txt's "root: yes": always installed at the card's root */
    char dir[320];     /* its folder: .ipodgames/games/<id>, or .<id> at the card's root */
    int plays;
    long last_played;
    Img icon;
} Game;

extern Game games[MAX_GAMES];
extern int n_games;

void catalogue_load(void);       /* the cached catalogue, else the bundled one; then the card's state */
void card_scan(void);            /* installed, has_ipg, icons */
void icons_reload(void);
void game_dir(const char *id, char *out, size_t n); /* where a game lives (or would be installed) */         /* the icons that were missing, from cache/ */
void state_save(void);

enum { NET_IDLE, NET_BUSY, NET_DONE, NET_FAILED };
typedef struct {
    volatile int state;
    volatile int what;     /* NJ_* */
    volatile int game;     /* the game an install is for */
    volatile unsigned got, total;
    volatile unsigned icons; /* moves on each time an icon lands in cache/ */
    char msg[160];
} NetJob;
enum { NJ_REFRESH = 1, NJ_INSTALL };
extern NetJob net;
int net_available(void);
const char *net_doing(void);     /* the address being fetched, for a crash report */
void net_refresh(void);          /* the catalogue, then each game's latest release and missing icons */
void net_install(int game);      /* download the latest release's card zip and unpack it as .<id> */
void net_finish(void);           /* after NET_DONE/NET_FAILED: join, take the results */
int update_available(const Game *g);
int game_uninstall(int game, char *err, size_t errn); /* .<id> deleted but for the player's .ipg files; 0 and err if it can't */

#endif
