/* PebbleOS 2.0 extra apps: Browser, Customize, Files, Terminal, Tasks, SysMon, Sketch, Snake, Convert. */
#include "os.h"
#include <linux/input-event-codes.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <unistd.h>
#include <ctype.h>

#define BACK 1

/* ═══════════════════ 1. CUSTOMIZE STUDIO ═══════════════════ */
static float cust_scroll;
static float cust_sw[9];
static Surf *cust_wthumb[NWALL];

static void seg_row(Surf *s, int id_base, int y, const char *label, const char *const *opts, int n, int cur) {
  text(s, &F14, 28, y + 14, label, th.sub);
  y += 24;
  rrect(s, 16, y, 448, 52, ui_rad(18), th.card);
  int w = (448 - 12) / n;
  for (int i = 0; i < n; i++) {
    int x = 22 + i * w;
    int held = hit(s, id_base + i, x, y + 6, w - 2, 40);
    if (i == cur) rrect(s, x, y + 6, w - 2, 40, ui_rad(14), th.accent);
    else if (held) rrect(s, x, y + 6, w - 2, 40, ui_rad(14), th.sep);
    text_c(s, &F14, x + (w - 2) / 2, y + 31, opts[i], i == cur ? HEX(0xFFFFFF) : th.text);
  }
}

static void customize_draw(Surf *s) {
  scroll_area(&cust_scroll, 1280);
  header(s, "Customize", 0);
  clip_set(s, 0, 112, SW, SH - 112);
  int y = 122 - (int)cust_scroll;

  /* Live Mini Preview Card */
  if (!cust_wthumb[st.wallpaper]) { cust_wthumb[st.wallpaper] = surf_new(120, 160); art_scene(cust_wthumb[st.wallpaper], st.wallpaper); }
  rrect(s, 16, y, 448, 124, ui_rad(24), th.card);
  blit_scaled(s, cust_wthumb[st.wallpaper], 32, y + 14, 72, 96, ui_rad(14), 255);
  rrect(s, 44, y + 26, 48, 22, 6, 0x55FFFFFF);
  text_c(s, &F12, 68, y + 41, "12:00", HEX(0xFFFFFF));
  circle(s, 54, y + 84, st.icon_shape == 2 ? 9 : 6, th.accent);
  circle(s, 82, y + 84, st.icon_shape == 2 ? 9 : 6, HEX(0xFFFFFF));
  text(s, &F18, 124, y + 42, "Live Theme Preview", th.text);
  char info[64];
  snprintf(info, sizeof info, "%s  ·  %s  ·  %s",
           accent_name(st.accent),
           st.dark ? "Dark" : "Light",
           photo_name(st.wallpaper));
  text(s, &F14, 124, y + 70, info, th.sub);
  rrect(s, 124, y + 84, 96, 26, ui_rad(13), th.accent);
  text_c(s, &F12, 172, y + 101, "Accent", HEX(0xFFFFFF));
  y += 144;

  /* Accent Color Picker */
  text(s, &F14, 28, y + 14, "ACCENT COLOR", th.sub); y += 24;
  rrect(s, 16, y, 448, 134, ui_rad(24), th.card);
  for (int i = 0; i < NACCENT; i++) {
    int col = i % 4, row = i / 4;
    int cx = 74 + col * 110, cy = y + 36 + row * 60;
    int held = hit(s, 8000 + i, cx - 42, cy - 26, 84, 52);
    u32 ac = accent_hex(i, st.dark);
    if (st.accent == i) ring(s, cx, cy, 22, 3, 1, th.text);
    circle(s, cx, cy, held ? 15 : 17, ac);
    text_c(s, &F14, cx, cy + 32, accent_name(i), st.accent == i ? th.text : th.sub);
  }
  y += 154;

  /* Segmented Customization Controls */
  static const char *SHAPES[4] = {"Squircle", "Rounded", "Circle", "Sharp"};
  seg_row(s, 8020, y, "ICON SHAPE", SHAPES, 4, st.icon_shape); y += 94;

  static const char *CORNERS[3] = {"Soft", "Pill", "Sharp"};
  seg_row(s, 8030, y, "CORNER STYLE", CORNERS, 3, st.corner_mode); y += 94;

  static const char *LOCKS[3] = {"Classic", "Minimal", "Bold Left"};
  seg_row(s, 8040, y, "LOCK SCREEN STYLE", LOCKS, 3, st.lock_style); y += 94;

  static const char *DIMS[3] = {"Light", "Balanced", "Deep"};
  seg_row(s, 8050, y, "WALLPAPER DIM", DIMS, 3, st.wall_dim); y += 94;

  static const char *CURSORS[3] = {"Dot", "Ring", "Arrow"};
  seg_row(s, 8060, y, "MOUSE CURSOR (PI / USB)", CURSORS, 3, st.cursor_style); y += 98;

  /* All 12 Wallpapers */
  text(s, &F14, 28, y + 14, "WALLPAPER (12 SCENES)", th.sub); y += 24;
  rrect(s, 16, y, 448, 4 * 116 + 24, ui_rad(24), th.card);
  for (int i = 0; i < NWALL; i++) {
    if (!cust_wthumb[i]) { cust_wthumb[i] = surf_new(120, 160); art_scene(cust_wthumb[i], i); }
    int x = 36 + (i % 3) * 144, yy = y + 16 + (i / 3) * 116;
    int held = hit(s, 8100 + i, x, yy, 120, 102);
    if (st.wallpaper == i) rrect(s, x - 4, yy - 4, 128, 110, ui_rad(18), th.accent);
    blit_scaled(s, cust_wthumb[i], x + (held ? 3 : 0), yy + (held ? 3 : 0), held ? 114 : 120, held ? 96 : 102, ui_rad(14), 255);
    rrect(s, x + 6, yy + 74, 108, 22, 11, 0x88000000);
    text_c(s, &F14, x + 60, yy + 90, photo_name(i), HEX(0xFFFFFF));
  }
  y += 4 * 116 + 44;

  /* Toggles */
  text(s, &F14, 28, y + 14, "INTERFACE OPTIONS", th.sub); y += 24;
  static const char *TL[9] = {
    "Dark mode", "Night light", "Frosted glass blur",
    "Home greeting", "Clock seconds", "Battery percentage",
    "Date in status bar", "24-hour clock", "Reduce motion"
  };
  static const char *TS[9] = {
    "Switch between light and dark theme", "Warmer colors for evening", "Blurred wallpaper behind dock & cards",
    "Show Good morning / evening", "Display live seconds on Home", "Show numeric % beside battery icon",
    "Show weekday & day top-left", "Use 24h time format", "Snappier, faster animations"
  };
  int *TV[9] = {
    &st.dark, &st.night, &st.glass_blur,
    &st.home_greeting, &st.show_seconds, &st.show_battery_pct,
    &st.show_date_bar, &st.h24, &st.reduce_motion
  };
  rrect(s, 16, y, 448, 9 * 66, ui_rad(24), th.card);
  for (int i = 0; i < 9; i++) {
    app_row(s, y + i * 66, TL[i], TS[i]);
    toggle_widget(s, 8200 + i, 384, y + i * 66 + 17, *TV[i], &cust_sw[i]);
    if (i) fill(s, 40, y + i * 66, 408, 1, th.sep);
  }
  y += 9 * 66 + 24;

  button(s, 8300, 16, y, 448, 56, "Reset customization to defaults", th.card, HEX(0xE5484D));
  clip_reset(s);
}

static void customize_tap(int id) {
  if (id >= 8000 && id < 8000 + NACCENT) { st.accent = id - 8000; save_later(); toast(accent_name(st.accent)); }
  else if (id >= 8020 && id < 8024) { st.icon_shape = id - 8020; rebuild_icons(); save_later(); }
  else if (id >= 8030 && id < 8033) { st.corner_mode = id - 8030; save_later(); }
  else if (id >= 8040 && id < 8043) { st.lock_style = id - 8040; save_later(); }
  else if (id >= 8050 && id < 8053) { st.wall_dim = id - 8050; save_later(); }
  else if (id >= 8060 && id < 8063) { st.cursor_style = id - 8060; save_later(); }
  else if (id >= 8100 && id < 8100 + NWALL) { set_wallpaper(id - 8100); toast(photo_name(id - 8100)); }
  else if (id >= 8200 && id < 8209) {
    int *TV[9] = {
      &st.dark, &st.night, &st.glass_blur,
      &st.home_greeting, &st.show_seconds, &st.show_battery_pct,
      &st.show_date_bar, &st.h24, &st.reduce_motion
    };
    *TV[id - 8200] ^= 1; save_later();
  } else if (id == 8300) {
    reset_defaults();
  }
}

/* ═══════════════════ 2. WEB BROWSER ═══════════════════ */
#define MAX_BLINES 300
#define MAX_BHIST 24
typedef struct {
  char text[68];
  char href[URLLEN];
  int kind; /* 0 body, 1 h1, 2 h2, 3 link, 4 card-title, 5 muted, 6 code */
} BLine;

static BLine blines[MAX_BLINES];
static int nblines;
static char b_url[URLLEN] = "pebble://home";
static char b_edit[URLLEN];
static char b_title[64] = "Pebble Home";
static char b_status[64];
static char b_hist[MAX_BHIST][URLLEN];
static int b_hpos = -1, b_hcount = 0;
static int b_editing_url, b_shift, b_sym;
static float b_scroll;
static char raw_html[65536];

static void b_clear(void) { nblines = 0; b_scroll = 0; }
static void b_add(int kind, const char *txt, const char *href) {
  if (nblines >= MAX_BLINES) return;
  blines[nblines].kind = kind;
  snprintf(blines[nblines].text, sizeof blines[nblines].text, "%s", txt ? txt : "");
  snprintf(blines[nblines].href, sizeof blines[nblines].href, "%s", href ? href : "");
  nblines++;
}
static void b_add_wrap(int kind, const char *txt, const char *href) {
  const Font *f = kind == 1 ? &F22 : kind == 2 ? &F18 : &F16;
  int maxw = 416;
  char line[68];
  const char *p = txt;
  while (*p && nblines < MAX_BLINES) {
    while (*p == ' ' || *p == '\t' || *p == '\r') p++;
    if (!*p) break;
    int k = 0, last_sp = -1, last_sp_p = 0;
    const char *start = p;
    while (*p && *p != '\n' && k < (int)sizeof(line) - 2) {
      if (*p == ' ') { last_sp = k; last_sp_p = (int)(p - start); }
      line[k++] = *p++;
      line[k] = 0;
      if (text_w(f, line) > maxw) {
        if (last_sp > 0) {
          line[last_sp] = 0;
          p = start + last_sp_p + 1;
        } else if (k > 1) {
          line[--k] = 0;
          p--;
        }
        break;
      }
    }
    if (*p == '\n') p++;
    b_add(kind, line, href);
  }
}

static int b_is_bookmarked(const char *url) {
  for (int i = 0; i < MAXBM; i++) if (st.bookmarks[i].used && !strcmp(st.bookmarks[i].url, url)) return i;
  return -1;
}
static void b_toggle_bookmark(void) {
  int idx = b_is_bookmarked(b_url);
  if (idx >= 0) {
    st.bookmarks[idx].used = 0;
    save_later();
    toast("Bookmark removed");
    return;
  }
  for (int i = 0; i < MAXBM; i++) if (!st.bookmarks[i].used) {
    snprintf(st.bookmarks[i].title, sizeof st.bookmarks[i].title, "%s", b_title[0] ? b_title : b_url);
    snprintf(st.bookmarks[i].url, sizeof st.bookmarks[i].url, "%s", b_url);
    st.bookmarks[i].used = 1;
    save_later();
    toast("Bookmarked!");
    return;
  }
  toast("Bookmarks full");
}

static void html_decode_entity(const char **pp, char *out, int *ok, int maxo) {
  const char *p = *pp;
  if (strncmp(p, "&amp;", 5) == 0) { if (*ok < maxo) out[(*ok)++] = '&'; *pp += 5; }
  else if (strncmp(p, "&lt;", 4) == 0) { if (*ok < maxo) out[(*ok)++] = '<'; *pp += 4; }
  else if (strncmp(p, "&gt;", 4) == 0) { if (*ok < maxo) out[(*ok)++] = '>'; *pp += 4; }
  else if (strncmp(p, "&quot;", 6) == 0) { if (*ok < maxo) out[(*ok)++] = '"'; *pp += 6; }
  else if (strncmp(p, "&#39;", 5) == 0) { if (*ok < maxo) out[(*ok)++] = '\''; *pp += 5; }
  else if (strncmp(p, "&nbsp;", 6) == 0) { if (*ok < maxo) out[(*ok)++] = ' '; *pp += 6; }
  else if (strncmp(p, "&mdash;", 7) == 0) { if (*ok < maxo) out[(*ok)++] = '-'; *pp += 7; }
  else if (strncmp(p, "&ndash;", 7) == 0) { if (*ok < maxo) out[(*ok)++] = '-'; *pp += 7; }
  else {
    const char *sc = strchr(p, ';');
    if (sc && sc - p < 10) {
      if (p[1] == '#') {
        int v = atoi(p + 2);
        if (v >= 32 && v < 127 && *ok < maxo) out[(*ok)++] = (char)v;
      }
      *pp = sc + 1;
    } else {
      if (*ok < maxo) out[(*ok)++] = *p;
      (*pp)++;
    }
  }
}

static void resolve_url(const char *base, const char *href, char *out, int maxo) {
  if (!href || !href[0]) { out[0] = 0; return; }
  if (strncmp(href, "http://", 7) == 0 || strncmp(href, "https://", 8) == 0 || strncmp(href, "pebble://", 9) == 0) {
    snprintf(out, maxo, "%s", href); return;
  }
  if (strncmp(href, "//", 2) == 0) { snprintf(out, maxo, "https:%s", href); return; }
  const char *p = strstr(base, "://");
  if (!p) { snprintf(out, maxo, "%s", href); return; }
  const char *slash = strchr(p + 3, '/');
  int host_len = slash ? (int)(slash - base) : (int)strlen(base);
  if (href[0] == '/') snprintf(out, maxo, "%.*s%s", host_len, base, href);
  else snprintf(out, maxo, "%.*s/%s", host_len, base, href);
}

static void parse_html(const char *html, const char *base_url) {
  b_clear();
  snprintf(b_title, sizeof b_title, "%s", base_url);
  const char *p = html;
  char buf[512]; int blen = 0;
  char cur_href[URLLEN] = "";
  int cur_kind = 0, in_skip = 0, in_title = 0;

  while (*p && nblines < MAX_BLINES) {
    if (*p == '<') {
      /* flush current buffer on block boundaries */
      char tag[64]; int tl = 0;
      const char *q = p + 1;
      int closing = 0;
      if (*q == '/') { closing = 1; q++; }
      while (*q && !isspace((unsigned char)*q) && *q != '>' && *q != '/' && tl < 60) {
        tag[tl++] = (char)tolower((unsigned char)*q++);
      }
      tag[tl] = 0;
      const char *gt = strchr(p, '>');
      if (!gt) break;

      if (!closing && (!strcmp(tag, "script") || !strcmp(tag, "style") || !strcmp(tag, "svg") || !strcmp(tag, "noscript"))) {
        in_skip = 1;
      } else if (closing && (!strcmp(tag, "script") || !strcmp(tag, "style") || !strcmp(tag, "svg") || !strcmp(tag, "noscript"))) {
        in_skip = 0;
      } else if (!in_skip) {
        if (!closing && !strcmp(tag, "title")) {
          in_title = 1; blen = 0;
        } else if (closing && !strcmp(tag, "title")) {
          buf[blen] = 0;
          if (blen > 0) snprintf(b_title, sizeof b_title, "%s", buf);
          in_title = 0; blen = 0;
        } else if (!strcmp(tag, "h1") || !strcmp(tag, "h2") || !strcmp(tag, "h3") ||
                   !strcmp(tag, "p") || !strcmp(tag, "br") || !strcmp(tag, "div") ||
                   !strcmp(tag, "li") || !strcmp(tag, "tr")) {
          if (blen > 0) { buf[blen] = 0; b_add_wrap(cur_kind, buf, cur_href); blen = 0; }
          if (!closing && !strcmp(tag, "h1")) cur_kind = 1;
          else if (!closing && (!strcmp(tag, "h2") || !strcmp(tag, "h3"))) cur_kind = 2;
          else if (!closing && !strcmp(tag, "li")) { cur_kind = 0; buf[0] = '-'; buf[1] = ' '; blen = 2; }
          else if (closing || !strcmp(tag, "br") || !strcmp(tag, "p")) cur_kind = 0;
        } else if (!closing && !strcmp(tag, "a")) {
          if (blen > 0) { buf[blen] = 0; b_add_wrap(cur_kind, buf, cur_href); blen = 0; }
          const char *hp = strstr(p, "href=");
          if (hp && hp < gt) {
            hp += 5;
            char qch = (*hp == '"' || *hp == '\'') ? *hp++ : 0;
            char rawh[URLLEN]; int rl = 0;
            while (*hp && hp < gt && rl < URLLEN - 1) {
              if (qch && *hp == qch) break;
              if (!qch && (isspace((unsigned char)*hp) || *hp == '>')) break;
              rawh[rl++] = *hp++;
            }
            rawh[rl] = 0;
            resolve_url(base_url, rawh, cur_href, sizeof cur_href);
            cur_kind = 3;
          }
        } else if (closing && !strcmp(tag, "a")) {
          if (blen > 0) { buf[blen] = 0; b_add_wrap(3, buf, cur_href); blen = 0; }
          cur_href[0] = 0; cur_kind = 0;
        }
      }
      p = gt + 1;
      continue;
    }

    if (in_skip) { p++; continue; }
    if (*p == '&') {
      html_decode_entity(&p, buf, &blen, (int)sizeof(buf) - 2);
      continue;
    }
    char ch = *p++;
    if (ch == '\r' || ch == '\n' || ch == '\t') ch = ' ';
    if (ch == ' ' && (blen == 0 || buf[blen - 1] == ' ')) continue;
    if (ch >= 32 && ch < 127 && blen < (int)sizeof(buf) - 2) buf[blen++] = ch;
    if (blen >= 480) { buf[blen] = 0; b_add_wrap(cur_kind, buf, cur_href); blen = 0; }
  }
  if (blen > 0 && !in_title) { buf[blen] = 0; b_add_wrap(cur_kind, buf, cur_href); }
  if (nblines == 0) b_add(5, "Page loaded (no readable text content).", "");
}

static int http_fetch(const char *url, char *out, int out_max) {
  /* If HTTPS and curl is available (e.g. Raspberry Pi 3 A+), use curl cleanly */
  if (strncmp(url, "https://", 8) == 0) {
    if (access("/usr/bin/curl", X_OK) == 0 || access("/bin/curl", X_OK) == 0) {
      char cmd[256];
      /* sanitize URL against shell metacharacters */
      for (int i = 0; url[i]; i++) {
        if (strchr(";|&$`'\"<>()\\ \n\r", url[i])) return -2;
      }
      snprintf(cmd, sizeof cmd, "curl -sL --max-time 6 -A 'PebbleOS/2.0' '%s' 2>/dev/null", url);
      FILE *fp = popen(cmd, "r");
      if (fp) {
        int n = (int)fread(out, 1, out_max - 1, fp);
        out[n] = 0;
        pclose(fp);
        if (n > 0) return n;
      }
    }
    return -3; /* HTTPS needs curl / Pi OS */
  }

  /* Pure POSIX HTTP/1.0 GET client (works even in static binary with zero deps!) */
  const char *p = strncmp(url, "http://", 7) == 0 ? url + 7 : url;
  char host[128], path[256] = "/";
  const char *slash = strchr(p, '/');
  int hlen = slash ? (int)(slash - p) : (int)strlen(p);
  if (hlen <= 0 || hlen >= (int)sizeof host) return -1;
  memcpy(host, p, hlen); host[hlen] = 0;
  if (slash) snprintf(path, sizeof path, "%s", slash);
  char port[16] = "80";
  char *colon = strchr(host, ':');
  if (colon) { *colon = 0; snprintf(port, sizeof port, "%s", colon + 1); }

  struct addrinfo hints = {0}, *res = NULL;
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(host, port, &hints, &res) != 0 || !res) return -1;

  int sock = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
  if (sock < 0) { freeaddrinfo(res); return -1; }
  struct timeval tv = {.tv_sec = 4, .tv_usec = 0};
  setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);

  if (connect(sock, res->ai_addr, res->ai_addrlen) < 0) {
    close(sock); freeaddrinfo(res); return -1;
  }
  freeaddrinfo(res);

  char req[512];
  snprintf(req, sizeof req,
           "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: PebbleOS/2.0\r\nConnection: close\r\n\r\n",
           path, host);
  if (send(sock, req, strlen(req), 0) < 0) { close(sock); return -1; }

  int total = 0, n;
  while (total < out_max - 1 && (n = (int)recv(sock, out + total, out_max - 1 - total, 0)) > 0) {
    total += n;
  }
  out[total] = 0;
  close(sock);
  if (total <= 0) return -1;

  /* Strip HTTP headers */
  char *body = strstr(out, "\r\n\r\n");
  if (body) {
    body += 4;
    memmove(out, body, strlen(body) + 1);
  }
  return (int)strlen(out);
}

static void load_internal_page(const char *url) {
  b_clear();
  if (!strcmp(url, "pebble://home")) {
    strcpy(b_title, "Pebble Home");
    strcpy(b_status, "Built-in");
    b_add(1, "Welcome to Pebble Browser", "");
    b_add_wrap(0, "Browse built-in PebbleOS pages offline, or connect Wi-Fi on Raspberry Pi 3 A+ to fetch real web pages.", "");
    b_add(2, "Quick Links", "");
    b_add(3, "OS Manual & Gestures", "pebble://docs");
    b_add(3, "Live Network & Wi-Fi Status", "pebble://network");
    b_add(3, "About PebbleOS 2.0", "pebble://about");
    b_add(3, "Saved Bookmarks", "pebble://bookmarks");
    b_add(3, "Example.com (Live HTTP)", "http://example.com");
    b_add(2, "Your Bookmarks", "");
    for (int i = 0; i < MAXBM; i++) {
      if (st.bookmarks[i].used) b_add(3, st.bookmarks[i].title, st.bookmarks[i].url);
    }
  } else if (!strcmp(url, "pebble://about")) {
    strcpy(b_title, "About PebbleOS 2.0");
    strcpy(b_status, "Built-in");
    b_add(1, "PebbleOS 2.0", "");
    b_add_wrap(0, "A lightweight C software-rendered operating system designed for QEMU x86-64 and native Raspberry Pi 3 A+.", "");
    b_add(2, "What's New in 2.0", "");
    b_add_wrap(0, "- Customization Studio (8 accent colors, 12 wallpapers, icon shapes, corner styles, glass blur, lock styles)", "");
    b_add_wrap(0, "- Built-in Web Browser with HTTP fetching, curl HTTPS fallback on Pi, history & persistent bookmarks", "");
    b_add_wrap(0, "- File Manager, Interactive Terminal, Tasks, System Monitor, Sketch, Snake & Unit Converter", "");
    b_add_wrap(0, "- Native Raspberry Pi 3 A+ support with HDMI scaling, fbdev fallback & USB mouse cursor", "");
    b_add(3, "Back to Pebble Home", "pebble://home");
  } else if (!strcmp(url, "pebble://docs")) {
    strcpy(b_title, "OS Manual");
    strcpy(b_status, "Built-in");
    b_add(1, "PebbleOS User Guide", "");
    b_add(2, "Navigation & Gestures", "");
    b_add_wrap(0, "- Unlock: drag up on the lock screen or press Enter", "");
    b_add_wrap(0, "- Control Center: drag down from the status bar", "");
    b_add_wrap(0, "- Home: swipe up from the bottom bar or press Esc", "");
    b_add_wrap(0, "- Scroll: drag vertically or use mouse wheel", "");
    b_add(2, "Raspberry Pi 3 A+ Setup", "");
    b_add_wrap(0, "1. Flash Raspberry Pi OS Lite (64-bit) to microSD.", "");
    b_add_wrap(0, "2. Copy the PebbleOS folder onto the Pi.", "");
    b_add_wrap(0, "3. Run: sudo ./rpi/install-rpi.sh", "");
    b_add_wrap(0, "4. Reboot — PebbleOS starts natively on HDMI!", "");
    b_add(3, "Back to Pebble Home", "pebble://home");
  } else if (!strcmp(url, "pebble://bookmarks")) {
    strcpy(b_title, "Bookmarks");
    strcpy(b_status, "Saved");
    b_add(1, "Saved Bookmarks", "");
    int cnt = 0;
    for (int i = 0; i < MAXBM; i++) {
      if (st.bookmarks[i].used) {
        b_add(3, st.bookmarks[i].title, st.bookmarks[i].url);
        b_add(5, st.bookmarks[i].url, "");
        cnt++;
      }
    }
    if (!cnt) b_add(5, "No bookmarks yet. Tap the star icon on any page.", "");
    b_add(3, "Back to Pebble Home", "pebble://home");
  } else if (!strcmp(url, "pebble://network")) {
    strcpy(b_title, "Network Status");
    strcpy(b_status, "Live");
    b_add(1, "Network & Wi-Fi", "");
    char iface[32], ip[32], line[96];
    if (net_is_online(iface, sizeof iface, ip, sizeof ip)) {
      snprintf(line, sizeof line, "Status: CONNECTED (%s)", iface);
      b_add(2, line, "");
      snprintf(line, sizeof line, "IP Address: %s", ip);
      b_add(0, line, "");
      b_add_wrap(0, "You can fetch live websites in the address bar above (e.g. http://example.com).", "");
    } else {
      b_add(2, "Status: OFFLINE", "");
      b_add_wrap(0, "No active network interface with an IPv4 address was detected.", "");
      b_add_wrap(0, "In QEMU on Windows, run.bat uses -nic none for offline safety. On Raspberry Pi 3 A+, connect Wi-Fi using raspi-config or nmcli.", "");
    }
    b_add(3, "Test http://example.com", "http://example.com");
    b_add(3, "Refresh Network Status", "pebble://network");
    b_add(3, "Back to Pebble Home", "pebble://home");
  } else {
    strcpy(b_title, "Not Found");
    strcpy(b_status, "pebble://");
    b_add(1, "Page Not Found", "");
    b_add_wrap(0, "Unknown internal address. Try one of these:", "");
    b_add(3, "pebble://home", "pebble://home");
    b_add(3, "pebble://docs", "pebble://docs");
    b_add(3, "pebble://network", "pebble://network");
    b_add(3, "pebble://about", "pebble://about");
  }
}

void browser_navigate(const char *raw_url) {
  if (!raw_url || !raw_url[0]) return;
  char url[URLLEN];
  if (strstr(raw_url, "://")) snprintf(url, sizeof url, "%s", raw_url);
  else snprintf(url, sizeof url, "http://%s", raw_url);

  snprintf(b_url, sizeof b_url, "%s", url);
  snprintf(b_edit, sizeof b_edit, "%s", url);
  b_editing_url = 0;

  if (b_hpos < MAX_BHIST - 1) {
    b_hpos++;
    snprintf(b_hist[b_hpos], sizeof b_hist[b_hpos], "%s", url);
    b_hcount = b_hpos + 1;
  }

  if (strncmp(url, "pebble://", 9) == 0) {
    load_internal_page(url);
    return;
  }

  b_clear();
  snprintf(b_status, sizeof b_status, "Fetching...");
  int n = http_fetch(url, raw_html, sizeof raw_html);
  if (n > 0) {
    snprintf(b_status, sizeof b_status, "%d bytes", n);
    parse_html(raw_html, url);
  } else if (n == -3) {
    strcpy(b_title, "HTTPS Needs curl");
    strcpy(b_status, "Offline / No curl");
    b_add(1, "HTTPS Unavailable", "");
    b_add_wrap(0, "HTTPS pages use curl when running on Raspberry Pi 3 A+ / Linux. Try an HTTP URL like http://example.com or install curl.", "");
    b_add(3, "Try http://example.com", "http://example.com");
    b_add(3, "Back to Pebble Home", "pebble://home");
  } else {
    strcpy(b_title, "Connection Failed");
    strcpy(b_status, "Offline");
    b_add(1, "Could Not Connect", "");
    b_add_wrap(0, "Unable to reach the requested website. Make sure this device has an active Wi-Fi or Ethernet connection.", "");
    b_add_wrap(0, "Note: QEMU runs offline by default (-nic none). On Raspberry Pi 3 A+ with Wi-Fi, live websites load automatically.", "");
    b_add(3, "Check Network Status", "pebble://network");
    b_add(3, "Back to Pebble Home", "pebble://home");
  }
}

static void browser_draw(Surf *s) {
  /* Top browser toolbar */
  fill(s, 0, 0, SW, 114, th.card);
  fill(s, 0, 113, SW, 1, th.sep);

  /* Back, Forward, Home, Reload, Bookmark */
  int y0 = 50;
  int h_b = hit(s, 8400, 10, y0, 38, 42);
  text_c(s, &F22, 29, y0 + 28, "‹", b_hpos > 0 ? (h_b ? th.accent : th.text) : th.sep);

  int h_f = hit(s, 8401, 48, y0, 38, 42);
  text_c(s, &F22, 67, y0 + 28, "›", b_hpos + 1 < b_hcount ? (h_f ? th.accent : th.text) : th.sep);

  /* URL bar */
  int h_u = hit(s, 8402, 88, y0, 274, 42);
  rrect(s, 88, y0, 274, 42, ui_rad(21), b_editing_url ? mix(th.bg, th.accent, 0.14f) : h_u ? th.sep : th.bg);
  if (b_editing_url) rrect(s, 88, y0, 274, 42, ui_rad(21), alpha(th.accent, 0.15f));
  char disp[42];
  const char *src = b_editing_url ? b_edit : b_url;
  snprintf(disp, sizeof disp, "%s", src);
  if ((int)strlen(disp) > 28) strcpy(disp + 25, "...");
  text(s, &F14, 104, y0 + 26, disp, th.text);

  /* Bookmark star */
  int bm = b_is_bookmarked(b_url) >= 0;
  hit(s, 8403, 366, y0, 38, 42);
  text_c(s, &F22, 385, y0 + 28, bm ? "★" : "☆", bm ? HEX(0xF59E0B) : th.sub);

  /* Reload */
  hit(s, 8404, 404, y0, 36, 42);
  text_c(s, &F18, 422, y0 + 27, "↻", th.text);

  /* Home */
  hit(s, 8405, 440, y0, 34, 42);
  text_c(s, &F16, 457, y0 + 27, "⌂", th.text);

  /* Page content area */
  int bot_y = b_editing_url ? 648 : SH - 32;
  int view_h = bot_y - 122;
  int total_h = nblines * 28 + 100;
  scroll_area(&b_scroll, total_h > view_h ? total_h - view_h : 0);

  clip_set(s, 0, 114, SW, bot_y - 114);
  int y = 136 - (int)b_scroll;

  /* Compact title bar strip */
  rrect(s, 16, y - 10, 448, 34, ui_rad(12), th.card);
  text(s, &F14, 28, y + 12, b_title, th.sub);
  text_r(s, &F14, 452, y + 12, b_status, th.accent);
  y += 42;

  for (int i = 0; i < nblines; i++) {
    BLine *l = &blines[i];
    if (l->kind == 1) {
      y += 8;
      if (y > 80 && y < bot_y + 40) text(s, &F22, 24, y, l->text, th.text);
      y += 30;
    } else if (l->kind == 2) {
      y += 6;
      if (y > 80 && y < bot_y + 40) text(s, &F18, 24, y, l->text, th.text);
      y += 26;
    } else if (l->kind == 3) {
      if (y > 90 && y < bot_y + 40) {
        int held = hit(s, 8500 + i, 16, y - 18, 448, 30);
        if (held) rrect(s, 16, y - 18, 448, 28, 8, alpha(th.accent, 0.14f));
        text(s, &F16, 24, y, l->text, th.accent);
        fill(s, 24, y + 3, text_w(&F16, l->text), 1, alpha(th.accent, 0.6f));
      }
      y += 30;
    } else if (l->kind == 5) {
      if (y > 80 && y < bot_y + 40) text(s, &F14, 24, y, l->text, th.sub);
      y += 20;
    } else {
      if (y > 80 && y < bot_y + 40) text(s, &F16, 24, y, l->text, th.text);
      y += 26;
    }
  }
  clip_reset(s);

  if (b_editing_url) {
    soft_keyboard(s, b_shift, b_sym, 8600, 8410, 8411, 8412, 8413, "Go");
  }
}

static void browser_tap(int id) {
  if (id == 8400 && b_hpos > 0) {
    b_hpos--;
    snprintf(b_url, sizeof b_url, "%s", b_hist[b_hpos]);
    snprintf(b_edit, sizeof b_edit, "%s", b_url);
    if (strncmp(b_url, "pebble://", 9) == 0) load_internal_page(b_url);
    else { int n = http_fetch(b_url, raw_html, sizeof raw_html); if (n > 0) parse_html(raw_html, b_url); }
  } else if (id == 8401 && b_hpos + 1 < b_hcount) {
    b_hpos++;
    snprintf(b_url, sizeof b_url, "%s", b_hist[b_hpos]);
    snprintf(b_edit, sizeof b_edit, "%s", b_url);
    if (strncmp(b_url, "pebble://", 9) == 0) load_internal_page(b_url);
    else { int n = http_fetch(b_url, raw_html, sizeof raw_html); if (n > 0) parse_html(raw_html, b_url); }
  } else if (id == 8402) {
    b_editing_url = !b_editing_url;
    if (b_editing_url) snprintf(b_edit, sizeof b_edit, "%s", b_url);
  } else if (id == 8403) {
    b_toggle_bookmark();
  } else if (id == 8404) {
    browser_navigate(b_url);
  } else if (id == 8405) {
    browser_navigate("pebble://home");
  } else if (id >= 8500 && id < 8500 + nblines) {
    const char *href = blines[id - 8500].href;
    if (href[0]) browser_navigate(href);
  } else if (id == 8410) {
    b_shift = !b_shift;
  } else if (id == 8411) {
    int l = strlen(b_edit); if (l > 0) b_edit[l - 1] = 0;
  } else if (id == 8412) {
    b_sym = !b_sym;
  } else if (id == 8413) {
    browser_navigate(b_edit);
  } else if (id >= 8600) {
    int c = id - 8600;
    if (b_shift && !b_sym && c >= 'a' && c <= 'z') c -= 32;
    int l = strlen(b_edit);
    if (l < URLLEN - 2 && c >= 32 && c < 127) { b_edit[l] = (char)c; b_edit[l + 1] = 0; }
    b_shift = 0;
  }
}

static void browser_key(int code, int ch) {
  if (!b_editing_url) {
    if (code == KEY_ENTER) { b_editing_url = 1; snprintf(b_edit, sizeof b_edit, "%s", b_url); }
    return;
  }
  if (code == KEY_BACKSPACE) { int l = strlen(b_edit); if (l > 0) b_edit[l - 1] = 0; }
  else if (code == KEY_ENTER) browser_navigate(b_edit);
  else if (ch >= 32 && ch < 127) { int l = strlen(b_edit); if (l < URLLEN - 2) { b_edit[l] = (char)ch; b_edit[l + 1] = 0; } }
}

/* ═══════════════════ 3. FILE MANAGER ═══════════════════ */
typedef struct { char name[96]; int is_dir; long size; } FEntry;
static char f_dir[256] = "/";
static FEntry f_list[64];
static int nf_list;
static float f_scroll, f_view_scroll;
static int f_viewing;
static char f_view_name[96], f_view_buf[4096];

static void files_scan(const char *path) {
  nf_list = 0;
  DIR *d = opendir(path);
  if (!d) return;
  snprintf(f_dir, sizeof f_dir, "%s", path);
  struct dirent *de;
  while ((de = readdir(d)) != NULL && nf_list < 64) {
    if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
    char full[384];
    snprintf(full, sizeof full, "%s/%s", !strcmp(path, "/") ? "" : path, de->d_name);
    struct stat stt;
    int is_dir = 0; long sz = 0;
    if (stat(full, &stt) == 0) {
      is_dir = S_ISDIR(stt.st_mode);
      sz = (long)stt.st_size;
    }
    snprintf(f_list[nf_list].name, sizeof f_list[nf_list].name, "%s", de->d_name);
    f_list[nf_list].is_dir = is_dir;
    f_list[nf_list].size = sz;
    nf_list++;
  }
  closedir(d);
  f_scroll = 0;
}

static void files_draw(Surf *s) {
  if (f_viewing) {
    header(s, f_view_name, 1);
    button(s, 9001, 336, 50, 128, 44, "Save Note", th.accent, HEX(0xFFFFFF));
    clip_set(s, 16, 112, 448, SH - 140);
    rrect(s, 16, 116, 448, SH - 150, ui_rad(20), th.card);
    int lines = 0;
    const char *p = f_view_buf;
    int y = 144 - (int)f_view_scroll;
    while (*p && lines < 120) {
      char ln[56]; int k = 0;
      while (*p && *p != '\n' && k < 52) {
        char c = *p++;
        ln[k++] = (c >= 32 && c < 127) ? c : ' ';
      }
      ln[k] = 0;
      if (*p == '\n') p++;
      if (y > 100 && y < SH - 20) text(s, &F14, 28, y, ln, th.text);
      y += 22; lines++;
    }
    scroll_area(&f_view_scroll, lines * 20 > 700 ? lines * 20 - 700 : 0);
    clip_reset(s);
    return;
  }

  header(s, "Files", 0);
  rrect(s, 16, 112, 448, 40, ui_rad(14), th.card);
  text(s, &F14, 30, 138, f_dir, th.sub);
  if (strcmp(f_dir, "/") != 0) button(s, 9002, 392, 116, 66, 32, "Up", th.sep, th.text);

  int max = nf_list * 62 - 740;
  scroll_area(&f_scroll, max > 0 ? max : 0);
  clip_set(s, 0, 162, SW, SH - 190);
  for (int i = 0; i < nf_list; i++) {
    int y = 166 + i * 62 - (int)f_scroll;
    if (y + 56 < 160 || y > SH) continue;
    int held = hit(s, 9010 + i, 16, y, 448, 56);
    rrect(s, 16, y, 448, 56, ui_rad(16), held ? th.sep : th.card);
    circle(s, 44, y + 28, 12, f_list[i].is_dir ? th.accent : th.sub);
    text(s, &F16, 68, y + 34, f_list[i].name, th.text);
    char sz[24];
    if (f_list[i].is_dir) strcpy(sz, "Folder");
    else if (f_list[i].size < 1024) snprintf(sz, sizeof sz, "%ld B", f_list[i].size);
    else snprintf(sz, sizeof sz, "%ld KB", f_list[i].size / 1024);
    text_r(s, &F14, 448, y + 34, sz, th.sub);
  }
  if (!nf_list) text_c(s, &F16, 240, 320, "Empty directory", th.sub);
  clip_reset(s);
}

static void files_tap(int id) {
  if (f_viewing) {
    if (id == BACK) f_viewing = 0;
    else if (id == 9001) {
      for (int i = 0; i < MAXNOTES; i++) if (!st.notes[i].used) {
        snprintf(st.notes[i].text, NOTELEN, "%s\n%s", f_view_name, f_view_buf);
        st.notes[i].used = 1; st.notes[i].stamp = time(NULL);
        save_later(); toast("Saved to Notes"); return;
      }
      toast("Notes full");
    }
    return;
  }
  if (id == 9002) {
    char *ls = strrchr(f_dir, '/');
    if (ls && ls != f_dir) *ls = 0;
    else strcpy(f_dir, "/");
    files_scan(f_dir);
  } else if (id >= 9010 && id < 9010 + nf_list) {
    FEntry *fe = &f_list[id - 9010];
    char full[384];
    snprintf(full, sizeof full, "%s/%s", !strcmp(f_dir, "/") ? "" : f_dir, fe->name);
    if (fe->is_dir) files_scan(full);
    else {
      FILE *fp = fopen(full, "r");
      if (!fp) { toast("Cannot open file"); return; }
      int n = (int)fread(f_view_buf, 1, sizeof(f_view_buf) - 1, fp);
      fclose(fp);
      f_view_buf[n] = 0;
      snprintf(f_view_name, sizeof f_view_name, "%s", fe->name);
      f_view_scroll = 0;
      f_viewing = 1;
    }
  }
}

/* ═══════════════════ 4. TERMINAL ═══════════════════ */
#define MAX_TLINES 32
static char term_lines[MAX_TLINES][64];
static int nterm;
static char term_in[64];
static int t_shift, t_sym, t_kb = 1;

static void t_print(const char *s) {
  if (!s) return;
  while (*s) {
    char ln[64]; int k = 0;
    while (*s && *s != '\n' && k < 56) {
      char c = *s++;
      ln[k++] = (c >= 32 && c < 127) ? c : ' ';
    }
    ln[k] = 0;
    if (*s == '\n') s++;
    if (nterm < MAX_TLINES) strcpy(term_lines[nterm++], ln);
    else {
      for (int i = 1; i < MAX_TLINES; i++) strcpy(term_lines[i - 1], term_lines[i]);
      strcpy(term_lines[MAX_TLINES - 1], ln);
    }
  }
}

static void term_exec(const char *cmd) {
  char prompt[68];
  snprintf(prompt, sizeof prompt, "$ %s", cmd);
  t_print(prompt);
  if (!cmd[0]) return;
  if (!strcmp(cmd, "clear")) { nterm = 0; return; }
  if (!strcmp(cmd, "help")) {
    t_print("Built-in commands:");
    t_print("  neofetch  uname  date  uptime  free");
    t_print("  ip        ls     cat   echo    whoami");
    t_print("  theme     open <app>   clear   poweroff");
    return;
  }
  if (!strcmp(cmd, "whoami")) { t_print(is_pid1 ? "root (pebble-init)" : "pi (pebble-user)"); return; }
  if (!strcmp(cmd, "uname")) {
    struct utsname u;
    if (uname(&u) == 0) {
      char b[96]; snprintf(b, sizeof b, "%s %s %s", u.sysname, u.release, u.machine); t_print(b);
    } else t_print("Linux PebbleOS");
    return;
  }
  if (!strcmp(cmd, "date")) {
    struct tm t = local_now(); char b[64];
    strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", &t); t_print(b); return;
  }
  if (!strcmp(cmd, "neofetch")) {
    char b[64], iface[24], ip[24];
    struct utsname u; uname(&u);
    t_print("   .--.    PebbleOS 2.0");
    snprintf(b, sizeof b, "  ( o  )   Arch: %s", u.machine); t_print(b);
    snprintf(b, sizeof b, "   '--'    Display: %dx%d", disp_w, disp_h); t_print(b);
    snprintf(b, sizeof b, "  Backend: %s", disp_backend); t_print(b);
    if (net_is_online(iface, sizeof iface, ip, sizeof ip)) {
      snprintf(b, sizeof b, "  Net: %s (%s)", iface, ip); t_print(b);
    } else t_print("  Net: offline");
    float ct = read_cpu_temp();
    if (ct > 0) { snprintf(b, sizeof b, "  CPU Temp: %.1f C", ct); t_print(b); }
    return;
  }
  if (!strcmp(cmd, "ip")) {
    char iface[24], ip[24], b[64];
    if (net_is_online(iface, sizeof iface, ip, sizeof ip)) {
      snprintf(b, sizeof b, "%s: %s", iface, ip); t_print(b);
    } else t_print("No active network interface");
    return;
  }
  if (!strcmp(cmd, "theme")) { st.dark ^= 1; save_later(); t_print(st.dark ? "Dark mode ON" : "Dark mode OFF"); return; }
  if (!strcmp(cmd, "poweroff")) { shutdown_os(); return; }
  if (strncmp(cmd, "echo ", 5) == 0) { t_print(cmd + 5); return; }
  if (strncmp(cmd, "open ", 5) == 0) {
    const char *name = cmd + 5;
    for (int i = 0; i < NAPPS; i++) {
      if (strcasecmp(APP_NAME[i], name) == 0) { open_app(i); return; }
    }
    t_print("Unknown app name"); return;
  }
  if (!strcmp(cmd, "uptime")) {
    FILE *f = fopen("/proc/uptime", "r");
    if (f) { double up = 0; if (fscanf(f, "%lf", &up) == 1) { char b[64]; snprintf(b, sizeof b, "up %d min %d sec", (int)up / 60, (int)up % 60); t_print(b); } fclose(f); }
    else t_print("uptime unavailable");
    return;
  }
  if (!strcmp(cmd, "free")) {
    FILE *f = fopen("/proc/meminfo", "r");
    if (f) {
      long tot = 0, av = 0; char k[32]; long v;
      while (fscanf(f, "%31s %ld %*s", k, &v) == 2) {
        if (!strcmp(k, "MemTotal:")) tot = v;
        if (!strcmp(k, "MemAvailable:")) av = v;
      }
      fclose(f);
      char b[64]; snprintf(b, sizeof b, "RAM: %ld MB / %ld MB used", (tot - av) / 1024, tot / 1024); t_print(b);
    } else t_print("meminfo unavailable");
    return;
  }
  if (!strcmp(cmd, "ls") || strncmp(cmd, "ls ", 3) == 0) {
    const char *p = cmd[2] == ' ' ? cmd + 3 : "/";
    DIR *d = opendir(p);
    if (!d) { t_print("ls: cannot open directory"); return; }
    struct dirent *de; int cnt = 0;
    while ((de = readdir(d)) != NULL && cnt < 20) {
      if (de->d_name[0] == '.') continue;
      t_print(de->d_name); cnt++;
    }
    closedir(d); return;
  }
  if (strncmp(cmd, "cat ", 4) == 0) {
    FILE *f = fopen(cmd + 4, "r");
    if (!f) { t_print("cat: cannot open file"); return; }
    char buf[512]; int n = (int)fread(buf, 1, sizeof(buf) - 1, f); buf[n] = 0; fclose(f);
    t_print(buf); return;
  }

  /* If running on real Linux / Raspberry Pi OS, run command via /bin/sh */
  if (access("/bin/sh", X_OK) == 0) {
    char scmd[128]; snprintf(scmd, sizeof scmd, "%s 2>&1", cmd);
    FILE *fp = popen(scmd, "r");
    if (fp) {
      char buf[512];
      while (fgets(buf, sizeof buf, fp)) t_print(buf);
      pclose(fp);
      return;
    }
  }
  t_print("Command not found. Type 'help'.");
}

static void term_draw(Surf *s) {
  fill(s, 0, 0, SW, SH, HEX(0x0D1117));
  text(s, &F22, 22, 82, "Terminal", HEX(0xE6EDF3));
  button(s, 9100, 354, 52, 108, 38, t_kb ? "Hide KB" : "Show KB", HEX(0x21262D), HEX(0x58A6FF));

  int bot = t_kb ? 644 : SH - 36;
  fill(s, 12, 98, SW - 24, bot - 144, HEX(0x161B22));
  clip_set(s, 18, 104, SW - 36, bot - 156);
  int max_vis = (bot - 166) / 21;
  int start = nterm > max_vis ? nterm - max_vis : 0;
  int y = 124;
  for (int i = start; i < nterm; i++) {
    u32 col = term_lines[i][0] == '$' ? HEX(0x4ADE80) : HEX(0xC9D1D9);
    text(s, &F14, 24, y, term_lines[i], col);
    y += 21;
  }
  clip_reset(s);

  /* Input bar */
  rrect(s, 12, bot - 40, SW - 24, 36, 10, HEX(0x21262D));
  char pr[70];
  snprintf(pr, sizeof pr, "$ %s_", term_in);
  text(s, &F14, 24, bot - 17, pr, HEX(0x58A6FF));

  if (t_kb) soft_keyboard(s, t_shift, t_sym, 9200, 9101, 9102, 9103, 9104, "Run");
}

static void term_tap(int id) {
  if (id == 9100) t_kb = !t_kb;
  else if (id == 9101) t_shift = !t_shift;
  else if (id == 9102) { int l = strlen(term_in); if (l > 0) term_in[l - 1] = 0; }
  else if (id == 9103) t_sym = !t_sym;
  else if (id == 9104) { term_exec(term_in); term_in[0] = 0; }
  else if (id >= 9200) {
    int c = id - 9200;
    if (t_shift && !t_sym && c >= 'a' && c <= 'z') c -= 32;
    int l = strlen(term_in);
    if (l < 60 && c >= 32 && c < 127) { term_in[l] = (char)c; term_in[l + 1] = 0; }
    t_shift = 0;
  }
}

static void term_key(int code, int ch) {
  if (code == KEY_BACKSPACE) { int l = strlen(term_in); if (l > 0) term_in[l - 1] = 0; }
  else if (code == KEY_ENTER) { term_exec(term_in); term_in[0] = 0; }
  else if (ch >= 32 && ch < 127) { int l = strlen(term_in); if (l < 60) { term_in[l] = (char)ch; term_in[l + 1] = 0; } }
}

/* ═══════════════════ 5. TASKS (TO-DO LIST) ═══════════════════ */
static float task_scroll;
static int task_adding, tk_shift, tk_sym;
static char task_new[TASKLEN];

static void tasks_draw(Surf *s) {
  header(s, "Tasks", 0);
  int total = 0, done = 0;
  for (int i = 0; i < MAXTASKS; i++) if (st.tasks[i].used) { total++; if (st.tasks[i].done) done++; }
  char sub[48]; snprintf(sub, sizeof sub, "%d of %d completed", done, total);
  text(s, &F14, 26, 124, sub, th.sub);
  button(s, 9300, 356, 54, 108, 42, task_adding ? "Cancel" : "+ New", th.accent, HEX(0xFFFFFF));

  /* Progress bar */
  rrect(s, 24, 138, 432, 10, 5, th.sep);
  if (total > 0) rrect(s, 24, 138, 432 * done / total, 10, 5, th.accent);

  int bot = task_adding ? 644 : SH - 32;
  if (task_adding) {
    rrect(s, 16, 160, 448, 56, ui_rad(18), th.card);
    text(s, &F18, 32, 195, task_new[0] ? task_new : "Type a new task…", task_new[0] ? th.text : th.sub);
  }

  int list_y = task_adding ? 228 : 164;
  int max = total * 68 - (bot - list_y);
  scroll_area(&task_scroll, max > 0 ? max : 0);
  clip_set(s, 0, list_y, SW, bot - list_y);
  int row_i = 0;
  for (int i = 0; i < MAXTASKS; i++) {
    if (!st.tasks[i].used) continue;
    int y = list_y + row_i * 68 - (int)task_scroll; row_i++;
    if (y + 60 < list_y || y > bot) continue;
    rrect(s, 16, y, 448, 58, ui_rad(18), th.card);
    hit(s, 9310 + i, 16, y, 390, 58);
    if (st.tasks[i].done) {
      circle(s, 48, y + 29, 13, th.accent);
      line(s, 42, y + 29, 46, y + 34, 2.8f, HEX(0xFFFFFF));
      line(s, 46, y + 34, 54, y + 24, 2.8f, HEX(0xFFFFFF));
    } else {
      ring(s, 48, y + 29, 12, 2.4f, 1, th.sub);
    }
    text(s, &F16, 74, y + 35, st.tasks[i].text, st.tasks[i].done ? th.sub : th.text);
    hit(s, 9350 + i, 412, y, 52, 58);
    text_c(s, &F18, 438, y + 35, "×", th.sub);
  }
  clip_reset(s);

  if (task_adding) soft_keyboard(s, tk_shift, tk_sym, 9400, 9301, 9302, 9303, 9304, "Add");
}

static void task_submit(void) {
  if (!task_new[0]) { task_adding = 0; return; }
  for (int i = 0; i < MAXTASKS; i++) if (!st.tasks[i].used) {
    snprintf(st.tasks[i].text, TASKLEN, "%s", task_new);
    st.tasks[i].done = 0; st.tasks[i].used = 1;
    task_new[0] = 0; task_adding = 0; save_later(); toast("Task added"); return;
  }
  toast("Task list full");
}
static void tasks_tap(int id) {
  if (id == 9300) { task_adding = !task_adding; task_new[0] = 0; }
  else if (id >= 9310 && id < 9310 + MAXTASKS) { st.tasks[id - 9310].done ^= 1; save_later(); }
  else if (id >= 9350 && id < 9350 + MAXTASKS) { st.tasks[id - 9350].used = 0; save_later(); toast("Task deleted"); }
  else if (id == 9301) tk_shift = !tk_shift;
  else if (id == 9302) { int l = strlen(task_new); if (l > 0) task_new[l - 1] = 0; }
  else if (id == 9303) tk_sym = !tk_sym;
  else if (id == 9304) task_submit();
  else if (id >= 9400) {
    int c = id - 9400;
    if (tk_shift && !tk_sym && c >= 'a' && c <= 'z') c -= 32;
    int l = strlen(task_new);
    if (l < TASKLEN - 2 && c >= 32 && c < 127) { task_new[l] = (char)c; task_new[l + 1] = 0; }
    tk_shift = 0;
  }
}
static void tasks_key(int code, int ch) {
  if (!task_adding) return;
  if (code == KEY_BACKSPACE) { int l = strlen(task_new); if (l > 0) task_new[l - 1] = 0; }
  else if (code == KEY_ENTER) task_submit();
  else if (ch >= 32 && ch < 127) { int l = strlen(task_new); if (l < TASKLEN - 2) { task_new[l] = (char)ch; task_new[l + 1] = 0; } }
}

/* ═══════════════════ 6. SYSTEM MONITOR ═══════════════════ */
static float cpu_hist[40], ram_hist[40];
static float cpu_pct, ram_pct;
static long ram_used_mb, ram_tot_mb, uptime_sec;
static double last_sys_poll;
static unsigned long long prev_idle, prev_total;

static void sys_poll(void) {
  FILE *f = fopen("/proc/stat", "r");
  if (f) {
    unsigned long long user = 0, nice = 0, sys = 0, idle = 0, iow = 0, irq = 0, sirq = 0;
    if (fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu", &user, &nice, &sys, &idle, &iow, &irq, &sirq) >= 4) {
      unsigned long long tot = user + nice + sys + idle + iow + irq + sirq;
      unsigned long long d_tot = tot - prev_total;
      unsigned long long d_idle = (idle + iow) - prev_idle;
      if (prev_total && d_tot > 0) cpu_pct = clampf(100.0f * (d_tot - d_idle) / d_tot, 0, 100);
      prev_total = tot; prev_idle = idle + iow;
    }
    fclose(f);
  }
  f = fopen("/proc/meminfo", "r");
  if (f) {
    long tot = 0, av = 0; char k[32]; long v;
    while (fscanf(f, "%31s %ld %*s", k, &v) == 2) {
      if (!strcmp(k, "MemTotal:")) tot = v;
      if (!strcmp(k, "MemAvailable:")) av = v;
    }
    fclose(f);
    if (tot > 0) {
      ram_tot_mb = tot / 1024;
      ram_used_mb = (tot - av) / 1024;
      ram_pct = clampf(100.0f * (tot - av) / tot, 0, 100);
    }
  }
  f = fopen("/proc/uptime", "r");
  if (f) { double up = 0; if (fscanf(f, "%lf", &up) == 1) uptime_sec = (long)up; fclose(f); }
  for (int i = 1; i < 40; i++) { cpu_hist[i - 1] = cpu_hist[i]; ram_hist[i - 1] = ram_hist[i]; }
  cpu_hist[39] = cpu_pct; ram_hist[39] = ram_pct;
}

static void draw_graph(Surf *s, int x, int y, int w, int h, const float *vals, u32 col) {
  rrect(s, x, y, w, h, 10, th.bg);
  for (int i = 1; i < 40; i++) {
    float x0 = x + (i - 1) * (w / 39.0f), y0 = y + h - 8 - (vals[i - 1] / 100.0f) * (h - 16);
    float x1 = x + i * (w / 39.0f), y1 = y + h - 8 - (vals[i] / 100.0f) * (h - 16);
    line(s, x0, y0, x1, y1, 2.5f, col);
  }
}

static void sysmon_draw(Surf *s) {
  if (now - last_sys_poll > 0.8) { sys_poll(); last_sys_poll = now; }
  animate();
  header(s, "SysMon", 0);
  text(s, &F14, 26, 124, "Live hardware & kernel telemetry", th.sub);

  char b[64];
  /* CPU Card */
  rrect(s, 16, 144, 448, 176, ui_rad(24), th.card);
  text(s, &F18, 36, 180, "CPU Usage", th.text);
  snprintf(b, sizeof b, "%.1f%%", cpu_pct);
  text_r(s, &F28, 444, 186, b, th.accent);
  draw_graph(s, 36, 202, 408, 96, cpu_hist, th.accent);

  /* RAM Card */
  rrect(s, 16, 336, 448, 176, ui_rad(24), th.card);
  text(s, &F18, 36, 372, "Memory", th.text);
  snprintf(b, sizeof b, "%ld / %ld MB", ram_used_mb, ram_tot_mb);
  text_r(s, &F18, 444, 372, b, HEX(0x10B981));
  draw_graph(s, 36, 394, 408, 96, ram_hist, HEX(0x10B981));

  /* Info Card */
  rrect(s, 16, 528, 448, 250, ui_rad(24), th.card);
  float ctemp = read_cpu_temp();
  char tstr[24], ustr[32], iface[24], ip[24], nstr[48];
  if (ctemp > 0) snprintf(tstr, sizeof tstr, "%.1f °C", ctemp); else strcpy(tstr, "N/A (VM)");
  snprintf(ustr, sizeof ustr, "%ldm %lds", uptime_sec / 60, uptime_sec % 60);
  if (net_is_online(iface, sizeof iface, ip, sizeof ip)) snprintf(nstr, sizeof nstr, "%s (%s)", iface, ip);
  else strcpy(nstr, "Offline");

  struct utsname u; uname(&u);
  const char *rows[5][2] = {
    {"CPU Temp", tstr},
    {"Uptime", ustr},
    {"Architecture", u.machine},
    {"Network", nstr},
    {"Display", disp_backend}
  };
  for (int i = 0; i < 5; i++) {
    text(s, &F16, 36, 566 + i * 44, rows[i][0], th.text);
    text_r(s, &F16, 444, 566 + i * 44, rows[i][1], th.sub);
    if (i) fill(s, 36, 538 + i * 44, 408, 1, th.sep);
  }
}

/* ═══════════════════ 7. SKETCH PAD ═══════════════════ */
static Surf *sk_canvas;
static int sk_col, sk_size = 4, sk_last_x = -1, sk_last_y = -1;
static const u32 SK_PAL[8] = {
  HEX(0x111827), HEX(0xEF4444), HEX(0xF97316), HEX(0xEAB308),
  HEX(0x22C55E), HEX(0x3B82F6), HEX(0x8B5CF6), HEX(0xFFFFFF)
};

static void sketch_clear(void) {
  if (!sk_canvas) sk_canvas = surf_new(448, 636);
  fill(sk_canvas, 0, 0, 448, 636, HEX(0xFFFFFF));
}

static void sketch_draw(Surf *s) {
  if (!sk_canvas) sketch_clear();
  header(s, "Sketch", 0);
  button(s, 9500, 364, 52, 100, 42, "Clear", th.card, HEX(0xE5484D));

  int px, py, pdown;
  get_pointer(&px, &py, &pdown);
  if (pdown && inside(px, py, 16, 118, 448, 636)) {
    int cx = px - 16, cy = py - 118;
    if (sk_last_x >= 0) line(sk_canvas, sk_last_x, sk_last_y, cx, cy, sk_size * 2.0f, SK_PAL[sk_col]);
    else circle(sk_canvas, cx, cy, sk_size, SK_PAL[sk_col]);
    sk_last_x = cx; sk_last_y = cy;
    animate();
  } else {
    sk_last_x = -1; sk_last_y = -1;
  }

  rrect(s, 14, 116, 452, 640, ui_rad(22), th.sep);
  blit_scaled(s, sk_canvas, 16, 118, 448, 636, ui_rad(20), 255);

  /* Color palette */
  rrect(s, 16, 770, 448, 66, ui_rad(22), th.card);
  for (int i = 0; i < 8; i++) {
    int cx = 48 + i * 54, cy = 803;
    hit(s, 9510 + i, cx - 22, cy - 22, 44, 44);
    if (sk_col == i) ring(s, cx, cy, 19, 3, 1, th.accent);
    circle(s, cx, cy, 14, SK_PAL[i]);
    if (i == 7) ring(s, cx, cy, 14, 1.5f, 1, th.sep);
  }

  /* Brush size */
  rrect(s, 16, 848, 448, 58, ui_rad(22), th.card);
  static const int SZ[3] = {3, 7, 14};
  static const char *SN[3] = {"Thin", "Medium", "Thick"};
  for (int i = 0; i < 3; i++) {
    int x = 28 + i * 144;
    hit(s, 9520 + i, x, 854, 136, 46);
    if (sk_size == SZ[i]) rrect(s, x, 854, 136, 46, 16, th.accent);
    text_c(s, &F14, x + 68, 882, SN[i], sk_size == SZ[i] ? HEX(0xFFFFFF) : th.text);
  }
}

static void sketch_tap(int id) {
  if (id == 9500) { sketch_clear(); toast("Canvas cleared"); }
  else if (id >= 9510 && id < 9518) sk_col = id - 9510;
  else if (id == 9520) sk_size = 3;
  else if (id == 9521) sk_size = 7;
  else if (id == 9522) sk_size = 14;
}

/* ═══════════════════ 8. SNAKE GAME ═══════════════════ */
#define SN_W 16
#define SN_H 16
static int sn_x[256], sn_y[256], sn_len, sn_dx = 1, sn_dy = 0, sn_food_x, sn_food_y, sn_score, sn_over, sn_init;
static double sn_next;

static void sn_spawn_food(void) {
  for (int tries = 0; tries < 200; tries++) {
    int fx = rand() % SN_W, fy = rand() % SN_H, bad = 0;
    for (int i = 0; i < sn_len; i++) if (sn_x[i] == fx && sn_y[i] == fy) bad = 1;
    if (!bad) { sn_food_x = fx; sn_food_y = fy; return; }
  }
}
static void sn_reset(void) {
  sn_len = 4; sn_dx = 1; sn_dy = 0; sn_score = 0; sn_over = 0; sn_init = 1;
  for (int i = 0; i < sn_len; i++) { sn_x[i] = 8 - i; sn_y[i] = 8; }
  sn_spawn_food();
  sn_next = now + 0.16;
}
static void sn_dir(int dx, int dy) {
  if (dx == -sn_dx && dy == -sn_dy) return;
  sn_dx = dx; sn_dy = dy;
}
static void snake_tick(void) {
  if (!sn_init || sn_over) return;
  if (now < sn_next) return;
  sn_next = now + 0.15;
  int nx = sn_x[0] + sn_dx, ny = sn_y[0] + sn_dy;
  if (nx < 0 || ny < 0 || nx >= SN_W || ny >= SN_H) { sn_over = 1; animate(); return; }
  for (int i = 0; i < sn_len; i++) if (sn_x[i] == nx && sn_y[i] == ny) { sn_over = 1; animate(); return; }
  int eat = (nx == sn_food_x && ny == sn_food_y);
  if (eat && sn_len < 250) sn_len++;
  for (int i = sn_len - 1; i > 0; i--) { sn_x[i] = sn_x[i - 1]; sn_y[i] = sn_y[i - 1]; }
  sn_x[0] = nx; sn_y[0] = ny;
  if (eat) {
    sn_score += 10;
    if (sn_score > st.snake_best) { st.snake_best = sn_score; save_later(); }
    sn_spawn_food();
  }
  animate();
}
static void snake_draw(Surf *s) {
  if (!sn_init) sn_reset();
  if (!sn_over) animate();
  header(s, "Snake", 0);
  char b[32];
  rrect(s, 24, 126, 126, 72, ui_rad(20), th.card);
  text_c(s, &F12, 87, 150, "SCORE", th.sub);
  snprintf(b, sizeof b, "%d", sn_score); text_c(s, &F28, 87, 184, b, th.text);
  rrect(s, 162, 126, 126, 72, ui_rad(20), th.card);
  text_c(s, &F12, 225, 150, "BEST", th.sub);
  snprintf(b, sizeof b, "%d", st.snake_best); text_c(s, &F28, 225, 184, b, th.text);
  button(s, 9600, 322, 134, 134, 56, "New game", th.accent, HEX(0xFFFFFF));

  rrect(s, 24, 222, 432, 432, ui_rad(24), HEX(0x0F172A));
  int cell = 25, ox = 40, oy = 238;
  circle(s, ox + sn_food_x * cell + cell / 2, oy + sn_food_y * cell + cell / 2, 10, HEX(0xEF4444));
  for (int i = sn_len - 1; i >= 0; i--) {
    rrect(s, ox + sn_x[i] * cell + 2, oy + sn_y[i] * cell + 2, cell - 4, cell - 4, 7,
          i == 0 ? HEX(0x4ADE80) : HEX(0x22C55E));
  }
  if (sn_over) {
    rrect(s, 24, 222, 432, 432, ui_rad(24), 0xB0000000);
    text_c(s, &F36, 240, 420, "Game Over", HEX(0xFFFFFF));
    button(s, 9600, 150, 456, 180, 56, "Play again", th.accent, HEX(0xFFFFFF));
  }

  /* Touch D-pad */
  button(s, 9601, 195, 686, 90, 56, "▲", th.card, th.text);
  button(s, 9602, 95, 752, 90, 56, "◀", th.card, th.text);
  button(s, 9603, 195, 752, 90, 56, "▼", th.card, th.text);
  button(s, 9604, 295, 752, 90, 56, "▶", th.card, th.text);
}

/* ═══════════════════ 9. UNIT CONVERTER ═══════════════════ */
static int cv_cat; /* 0 Temp, 1 Length, 2 Weight, 3 Speed, 4 Data, 5 Time */
static char cv_in[16] = "100";

static void convert_draw(Surf *s) {
  header(s, "Convert", 0);
  static const char *CATS[6] = {"Temp", "Length", "Weight", "Speed", "Data", "Time"};
  for (int i = 0; i < 6; i++) {
    int x = 16 + (i % 3) * 152, y = 122 + (i / 3) * 48;
    int held = hit(s, 9700 + i, x, y, 144, 40);
    rrect(s, x, y, 144, 40, ui_rad(14), cv_cat == i ? th.accent : held ? th.sep : th.card);
    text_c(s, &F14, x + 72, y + 25, CATS[i], cv_cat == i ? HEX(0xFFFFFF) : th.text);
  }

  double v = atof(cv_in);
  const char *u1 = "", *u2 = "", *u3 = "";
  double r1 = 0, r2 = 0, r3 = 0;
  if (cv_cat == 0) { u1 = "°C -> °F"; r1 = v * 9.0 / 5.0 + 32.0; u2 = "°F -> °C"; r2 = (v - 32.0) * 5.0 / 9.0; u3 = "°C -> K"; r3 = v + 273.15; }
  else if (cv_cat == 1) { u1 = "km -> mi"; r1 = v * 0.621371; u2 = "m -> ft"; r2 = v * 3.28084; u3 = "cm -> in"; r3 = v * 0.393701; }
  else if (cv_cat == 2) { u1 = "kg -> lb"; r1 = v * 2.20462; u2 = "g -> oz"; r2 = v * 0.035274; u3 = "lb -> kg"; r3 = v * 0.453592; }
  else if (cv_cat == 3) { u1 = "km/h -> mph"; r1 = v * 0.621371; u2 = "m/s -> km/h"; r2 = v * 3.6; u3 = "mph -> km/h"; r3 = v * 1.60934; }
  else if (cv_cat == 4) { u1 = "GB -> MB"; r1 = v * 1024.0; u2 = "MB -> KB"; r2 = v * 1024.0; u3 = "GB -> GiB"; r3 = v * 0.931323; }
  else { u1 = "hr -> min"; r1 = v * 60.0; u2 = "day -> hr"; r2 = v * 24.0; u3 = "wk -> day"; r3 = v * 7.0; }

  rrect(s, 16, 228, 448, 76, ui_rad(22), th.card);
  text(s, &F14, 34, 256, "INPUT VALUE", th.sub);
  text_r(s, &F36, 446, 282, cv_in[0] ? cv_in : "0", th.accent);

  char b[48];
  const char *us[3] = {u1, u2, u3}; double rs[3] = {r1, r2, r3};
  for (int i = 0; i < 3; i++) {
    int y = 318 + i * 64;
    rrect(s, 16, y, 448, 54, ui_rad(18), th.card);
    text(s, &F16, 34, y + 33, us[i], th.sub);
    snprintf(b, sizeof b, "%.3f", rs[i]);
    text_r(s, &F22, 446, y + 35, b, th.text);
  }

  /* Numeric keypad */
  static const char *KP[12] = {"7","8","9","4","5","6","1","2","3",".","0","⌫"};
  for (int i = 0; i < 12; i++) {
    int x = 24 + (i % 3) * 148, y = 528 + (i / 3) * 90;
    int held = hit(s, 9720 + i, x, y, 136, 78);
    rrect(s, x, y, 136, 78, ui_rad(22), held ? th.sep : th.key);
    text_c(s, &F28, x + 68, y + 48, KP[i], i == 11 ? th.accent : th.text);
  }
}

static void convert_tap(int id) {
  if (id >= 9700 && id < 9706) cv_cat = id - 9700;
  else if (id >= 9720 && id < 9732) {
    static const char KC[12] = {'7','8','9','4','5','6','1','2','3','.','0','<'};
    char c = KC[id - 9720];
    int l = strlen(cv_in);
    if (c == '<') { if (l > 0) cv_in[l - 1] = 0; }
    else if (c == '.' && strchr(cv_in, '.')) return;
    else if (l < 12) { cv_in[l] = c; cv_in[l + 1] = 0; }
  }
}

/* ═══════════════════ DISPATCH HOOKS ═══════════════════ */
void extra_opened(int app) {
  if (app == APP_CUSTOMIZE) cust_scroll = 0;
  else if (app == APP_BROWSER) { if (!nblines) browser_navigate(b_url); }
  else if (app == APP_FILES) { f_viewing = 0; files_scan(f_dir); }
  else if (app == APP_TERM) {
    if (!nterm) {
      t_print("PebbleOS 2.0 Terminal — type 'help'");
      t_print("Runs built-in commands & Linux shell on Pi.");
    }
  } else if (app == APP_SYSMON) {
    sys_poll(); last_sys_poll = now;
  } else if (app == APP_SKETCH) {
    if (!sk_canvas) sketch_clear();
  }
}

void extra_draw(int app, Surf *s) {
  switch (app) {
  case APP_CUSTOMIZE: customize_draw(s); break;
  case APP_BROWSER: browser_draw(s); break;
  case APP_FILES: files_draw(s); break;
  case APP_TERM: term_draw(s); break;
  case APP_TASKS: tasks_draw(s); break;
  case APP_SYSMON: sysmon_draw(s); break;
  case APP_SKETCH: sketch_draw(s); break;
  case APP_SNAKE: snake_draw(s); break;
  case APP_CONVERT: convert_draw(s); break;
  }
}

void extra_tap(int app, int id, int x, int y) {
  (void)x; (void)y;
  switch (app) {
  case APP_CUSTOMIZE: customize_tap(id); break;
  case APP_BROWSER: browser_tap(id); break;
  case APP_FILES: files_tap(id); break;
  case APP_TERM: term_tap(id); break;
  case APP_TASKS: tasks_tap(id); break;
  case APP_SKETCH: sketch_tap(id); break;
  case APP_SNAKE:
    if (id == 9600) sn_reset();
    else if (id == 9601) sn_dir(0, -1);
    else if (id == 9602) sn_dir(-1, 0);
    else if (id == 9603) sn_dir(0, 1);
    else if (id == 9604) sn_dir(1, 0);
    break;
  case APP_CONVERT: convert_tap(id); break;
  }
}

void extra_key(int app, int code, int ch) {
  if (app == APP_BROWSER) browser_key(code, ch);
  else if (app == APP_TERM) term_key(code, ch);
  else if (app == APP_TASKS) tasks_key(code, ch);
  else if (app == APP_SNAKE) {
    if (code == KEY_LEFT) sn_dir(-1, 0);
    else if (code == KEY_RIGHT) sn_dir(1, 0);
    else if (code == KEY_UP) sn_dir(0, -1);
    else if (code == KEY_DOWN) sn_dir(0, 1);
  }
}

int extra_swipe(int app, int dx, int dy) {
  if (app == APP_SNAKE && (abs(dx) > 25 || abs(dy) > 25)) {
    if (abs(dx) > abs(dy)) sn_dir(dx > 0 ? 1 : -1, 0);
    else sn_dir(0, dy > 0 ? 1 : -1);
    return 1;
  }
  return 0;
}

void extra_tick(void) {
  snake_tick();
}
