#ifndef OS_H
#define OS_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <time.h>

#define SW 480
#define SH 960
#define STATUS_H 40
#define NAV_H 30

typedef uint32_t u32;
typedef struct { int w, h; u32 *px; int cx0, cy0, cx1, cy1; } Surf;
typedef struct { int cp, off, w, h, x, y, adv; } Glyph;
typedef struct { const unsigned char *data; const Glyph *g; int n, cap; } Font;
extern const Font F12, F14, F16, F18, F22, F28, F36, F56, F128;

#define RGB(r,g,b) (0xFF000000u | ((r)<<16) | ((g)<<8) | (b))
#define HEX(x) (0xFF000000u | (x))
static inline u32 alpha(u32 c, float a) { if (a < 0) a = 0; if (a > 1) a = 1; return (c & 0xFFFFFF) | ((u32)((c >> 24) * a) << 24); }
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline int inside(int px, int py, int x, int y, int w, int h) { return px >= x && py >= y && px < x + w && py < y + h; }
u32 mix(u32 a, u32 b, float t);

/* gfx.c */
Surf *surf_new(int w, int h);
void clip_set(Surf *s, int x, int y, int w, int h);
void clip_reset(Surf *s);
void fill(Surf *s, int x, int y, int w, int h, u32 c);
void rrect(Surf *s, float x, float y, float w, float h, float r, u32 c);
void rrect_grad(Surf *s, int x, int y, int w, int h, int r, u32 top, u32 bot);
void circle(Surf *s, float cx, float cy, float r, u32 c);
void ring(Surf *s, float cx, float cy, float r, float th, float frac, u32 c);
void line(Surf *s, float x0, float y0, float x1, float y1, float th, u32 c);
void poly(Surf *s, const float *pts, int n, u32 c);
void shadow(Surf *s, int x, int y, int w, int h, int r, int spread, int strength);
int text_w(const Font *f, const char *t);
int text(Surf *s, const Font *f, int x, int base, const char *t, u32 c);
void text_c(Surf *s, const Font *f, int cx, int base, const char *t, u32 c);
void text_r(Surf *s, const Font *f, int rx, int base, const char *t, u32 c);
void blit(Surf *d, const Surf *s, int x, int y, int a);
void blit_scaled(Surf *d, const Surf *s, float x, float y, float w, float h, float r, int a);
void blur(Surf *s, int radius);

/* art.c */
#define NWALL 12
#define NPHOTO 12
#define NACCENT 8
void art_scene(Surf *s, int kind);
const char *photo_name(int i);
void icon_draw(Surf *s, int app);
u32 accent_hex(int i, int dark);
const char *accent_name(int i);

/* persistent state */
#define MAXNOTES 24
#define NOTELEN 1000
#define MAXTASKS 32
#define TASKLEN 80
#define MAXBM 12
#define URLLEN 128

typedef struct { char text[NOTELEN]; long long stamp; int used; } Note;
typedef struct { char text[TASKLEN]; int done; int used; } TaskItem;
typedef struct { char title[32]; char url[URLLEN]; int used; } Bookmark;

/* legacy v1 layout for automatic migration */
typedef struct {
  u32 magic;
  int dark, wallpaper, h24, reduce_motion, night, dnd, brightness, best;
  Note notes[MAXNOTES];
} StateV1;

#define STATE_MAGIC 0x50424C32u /* PBL2 */
typedef struct {
  u32 magic;
  int dark, wallpaper, h24, reduce_motion, night, dnd, brightness, best;
  /* v2 customization & OS features */
  int accent;          /* 0..NACCENT-1 */
  int icon_shape;      /* 0 squircle, 1 rounded, 2 circle, 3 sharp */
  int corner_mode;     /* 0 soft, 1 pill, 2 sharp */
  int glass_blur;      /* 0 solid, 1 frosted glass */
  int lock_style;      /* 0 classic, 1 minimal, 2 bold left */
  int home_greeting;   /* 1 show greeting */
  int show_seconds;    /* 1 show seconds on clock widget */
  int show_battery_pct;/* 1 show battery % in status bar */
  int show_date_bar;   /* 1 show short date on status bar */
  int cursor_style;    /* 0 dot, 1 ring, 2 arrow */
  int wall_dim;        /* 0 light, 1 balanced, 2 deep */
  int snake_best;      /* high score for Snake */
  int pad[4];
  Note notes[MAXNOTES];
  TaskItem tasks[MAXTASKS];
  Bookmark bookmarks[MAXBM];
} State;
extern State st;
void save_later(void);
void reset_defaults(void);

/* shell */
enum {
  APP_CALC, APP_NOTES, APP_PHOTOS, APP_SETTINGS, APP_CLOCK, APP_GAME, APP_CAL,
  APP_BROWSER, APP_CUSTOMIZE, APP_FILES, APP_TERM, APP_TASKS, APP_SYSMON,
  APP_SKETCH, APP_SNAKE, APP_CONVERT,
  NAPPS
};
extern const char *APP_NAME[NAPPS];
typedef struct { u32 bg, card, text, sub, sep, key, accent, dark_board; } Theme;
extern Theme th;
extern double now;
extern float dt;
extern int is_pid1;
extern int disp_w, disp_h;
extern const char *disp_backend;
extern const char *data_path_used;

/* tiny custom UI layer: widgets register hit areas while drawing */
int hit(Surf *s, int id, int x, int y, int w, int h); /* returns 1 while held */
void scroll_area(float *pos, int max);
void animate(void);                 /* request another frame */
float approach(float *v, float target, float speed);
void toggle_widget(Surf *s, int id, int x, int y, int on, float *anim);
void set_wallpaper(int i);
void rebuild_icons(void);
void toast(const char *msg);
void shutdown_os(void);
void lock_now(void);
void pin_start_setup(void);
void pin_disable(void);
void open_app(int app);
void open_browser_url(const char *url);
struct tm local_now(void);
int get_pointer(int *x, int *y, int *is_down);
int ui_rad(int base);
int net_is_online(char *iface_out, int iface_len, char *ip_out, int ip_len);
float read_cpu_temp(void);

/* shared UI helpers (apps.c) */
void header(Surf *s, const char *title, int back);
int button(Surf *s, int id, int x, int y, int w, int h, const char *label, u32 bg, u32 fg);
void soft_keyboard(Surf *s, int shift_on, int sym_on, int id_base, int id_shift, int id_bs, int id_sym, int id_ret, const char *ret_label);
void app_row(Surf *s, int y, const char *t, const char *sub);

/* apps.c */
void app_opened(int app);
void app_draw(int app, Surf *s);
void app_tap(int app, int id, int x, int y);
void app_key(int app, int code, int ch);
int app_swipe(int app, int dx, int dy);  /* 1 = consumed */
void apps_tick(void);
int view_is_open(void);
extern int timer_ringing;
void timer_dismiss(void);
int timer_left(void);                    /* seconds, -1 if idle */

/* apps_extra.c */
void extra_opened(int app);
void extra_draw(int app, Surf *s);
void extra_tap(int app, int id, int x, int y);
void extra_key(int app, int code, int ch);
int extra_swipe(int app, int dx, int dy);
void extra_tick(void);
void browser_navigate(const char *url);
#endif
