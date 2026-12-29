/* Core built-in applications + shared UI helpers + dispatch. */
#include "os.h"
#include <linux/input-event-codes.h>

#define BACK 1
void header(Surf *s, const char *title, int back) {
  if (back) {
    int held = hit(s, BACK, 12, 48, 56, 48);
    circle(s, 38, 72, 21, held ? th.sep : th.card);
    line(s, 42, 63, 33, 72, 3, th.text); line(s, 33, 72, 42, 81, 3, th.text);
    text(s, &F28, 72, 83, title, th.text);
  } else text(s, &F36, 24, 96, title, th.text);
}
int button(Surf *s, int id, int x, int y, int w, int h, const char *label, u32 bg, u32 fg) {
  int held = hit(s, id, x, y, w, h);
  int in = held ? 2 : 0;
  int r = st.corner_mode == 2 ? 6 : (h - 2 * in) / 2;
  rrect(s, x + in, y + in, w - 2 * in, h - 2 * in, r, held ? mix(bg, th.text, .12f) : bg);
  text_c(s, &F18, x + w / 2, y + h / 2 + 7, label, fg);
  return held;
}
void app_row(Surf *s, int y, const char *t, const char *sub) {
  text(s, &F18, 40, y + (sub ? 30 : 41), t, th.text);
  if (sub) text(s, &F14, 40, y + 54, sub, th.sub);
}

static const char *KB_ROWS[2][3] = {
  {"qwertyuiop", "asdfghjkl", "zxcvbnm"},
  {"1234567890", "-/:;()$&@.", ".,?!'\"_#"}
};
void soft_keyboard(Surf *s, int shift_on, int sym_on, int id_base, int id_shift, int id_bs, int id_sym, int id_ret, const char *ret_label) {
  int top = 660;
  fill(s, 0, top - 10, SW, SH - top + 10, mix(th.bg, th.sep, .6f));
  for (int r = 0; r < 3; r++) {
    const char *k = KB_ROWS[sym_on ? 1 : 0][r]; int n = strlen(k), x0 = (SW - n * 47) / 2;
    for (int i = 0; i < n; i++) {
      int x = x0 + i * 47, y = top + r * 62; char l[2] = {k[i], 0};
      if (shift_on && !sym_on && l[0] >= 'a' && l[0] <= 'z') l[0] -= 32;
      int held = hit(s, id_base + (unsigned char)k[i], x, y, 47, 60);
      rrect(s, x + 3, y + 2, 41, 52, st.corner_mode == 2 ? 4 : 9, held ? th.accent : th.key);
      text_c(s, &F22, x + 23, y + 36, l, held ? HEX(0xFFFFFF) : th.text);
    }
  }
  int y = top + 124;
  if (!sym_on) {
    int held = hit(s, id_shift, 4, y, 62, 60);
    rrect(s, 7, y + 2, 56, 52, st.corner_mode == 2 ? 4 : 9, shift_on ? th.text : held ? th.sub : th.sep);
    u32 c = shift_on ? th.bg : th.text;
    float a[] = {35,y+15, 48,y+29, 41,y+29, 41,y+41, 29,y+41, 29,y+29, 22,y+29}; poly(s, a, 7, c);
  }
  int held = hit(s, id_bs, 414, y, 62, 60);
  rrect(s, 417, y + 2, 56, 52, st.corner_mode == 2 ? 4 : 9, held ? th.sub : th.sep);
  float p[] = {429,y+28, 439,y+18, 463,y+18, 463,y+38, 439,y+38};
  for (int k = 0; k < 5; k++) line(s, p[k*2], p[k*2+1], p[(k+1)%5*2], p[(k+1)%5*2+1], 2.2f, th.text);
  line(s, 445, y+23, 455, y+33, 2.2f, th.text); line(s, 455, y+23, 445, y+33, 2.2f, th.text);
  button(s, id_sym, 7, top + 188, 90, 52, sym_on ? "ABC" : "123", th.sep, th.text);
  button(s, id_base + ' ', 104, top + 188, 256, 52, "space", th.key, th.sub);
  button(s, id_ret, 367, top + 188, 106, 52, ret_label ? ret_label : "return", th.accent, HEX(0xFFFFFF));
}

/* ───────────── calculator (with recent history) ───────────── */
static char expr[64], result[48];
static char calc_hist[3][48];
static int ncalc_hist, calc_done;
static double parse_num(const char **p) {
  int neg = 0; while (**p == '-') { neg = !neg; (*p)++; }
  char *e; double v = strtod(*p, &e); *p = e;
  while (**p == '%') { v /= 100; (*p)++; }
  return neg ? -v : v;
}
static int evaluate(const char *p, double *out) {
  double sum = 0, term, sign = 1;
  if (!*p) return 0;
  term = parse_num(&p);
  while (*p) {
    char op = *p++;
    if (!*p) break;
    double v = parse_num(&p);
    if (op == '*') term *= v;
    else if (op == '/') term /= v;
    else { sum += sign * term; sign = op == '+' ? 1 : -1; term = v; }
  }
  *out = sum + sign * term; return 1;
}
static void fmt(char *b, int n, double v) {
  if (!isfinite(v)) snprintf(b, n, "Error"); else snprintf(b, n, "%.12g", v == 0 ? 0 : v);
}
static int isop(char c) { return c == '+' || c == '-' || c == '*' || c == '/'; }
static void pretty(const char *in, char *out, int n) {
  int k = 0;
  for (; *in && k < n - 4; in++) {
    const char *r = *in == '*' ? "×" : *in == '/' ? "÷" : *in == '-' ? "−" : NULL;
    if (r) { strcpy(out + k, r); k += strlen(r); } else out[k++] = *in;
  }
  out[k] = 0;
}
static void calc_input(char c) {
  int n = strlen(expr);
  if (c == 'C') { expr[0] = result[0] = 0; calc_done = 0; return; }
  if (c == '<') { if (calc_done) { calc_done = 0; result[0] = 0; } else if (n) expr[n - 1] = 0; return; }
  if (c == '=') {
    double v;
    if (evaluate(expr, &v)) {
      fmt(result, sizeof result, v);
      char pe[64]; pretty(expr, pe, sizeof pe);
      if (ncalc_hist < 3) ncalc_hist++;
      for (int i = ncalc_hist - 1; i > 0; i--) strcpy(calc_hist[i], calc_hist[i - 1]);
      snprintf(calc_hist[0], sizeof calc_hist[0], "%.26s = %.16s", pe, result);
      calc_done = 1;
    }
    return;
  }
  if (calc_done) {
    if (isop(c) && strcmp(result, "Error")) snprintf(expr, sizeof expr, "%s", result);
    else if (c != 'n' && c != '%') expr[0] = 0;
    calc_done = 0; result[0] = 0; n = strlen(expr);
  }
  int start = n; while (start && !(isop(expr[start - 1]) && !(expr[start - 1] == '-' && (start == 1 || isop(expr[start - 2]))))) start--;
  if (c == 'n') {
    if (expr[start] == '-') memmove(expr + start, expr + start + 1, n - start);
    else if (n < 60) { memmove(expr + start + 1, expr + start, n - start + 1); expr[start] = '-'; }
    return;
  }
  if (n >= 60) return;
  if (c == '.') { if (strchr(expr + start, '.')) return; if (!expr[start] || (expr[start] == '-' && !expr[start + 1])) expr[n++] = '0'; }
  if (c == '%' && (!n || (!(expr[n - 1] >= '0' && expr[n - 1] <= '9') && expr[n - 1] != '%'))) return;
  if (isop(c)) {
    if (!n) { if (c != '-') return; }
    else if (isop(expr[n - 1])) { while (n && isop(expr[n - 1])) n--; if (!n && c != '-') { expr[0] = 0; return; } }
  }
  expr[n++] = c; expr[n] = 0;
}
static const char *CK[20] = {"C","±","%","÷","7","8","9","×","4","5","6","−","1","2","3","+","0",".","<","="};
static const char CC[20] = {'C','n','%','/','7','8','9','*','4','5','6','-','1','2','3','+','0','.','<','='};
static void calc_draw(Surf *s) {
  for (int i = 0; i < ncalc_hist; i++)
    text_r(s, &F14, 450, 96 + (ncalc_hist - 1 - i) * 24, calc_hist[i], alpha(th.sub, 0.8f - i * 0.18f));
  char a[160], r[80]; double v;
  pretty(expr, a, sizeof a);
  if (calc_done) {
    text_r(s, &F22, 450, 230, a, th.sub);
    pretty(result, r, sizeof r);
    text_r(s, text_w(&F56, r) < 430 ? &F56 : &F36, 450, 320, r, th.text);
  } else {
    const char *show = expr[0] ? a : "0";
    const Font *f = text_w(&F56, show) < 430 ? &F56 : text_w(&F36, show) < 430 ? &F36 : &F22;
    text_r(s, f, 450, 320, show, th.text);
    int hasop = 0; for (int i = 1; expr[i]; i++) if (isop(expr[i])) hasop = 1;
    if (hasop && evaluate(expr, &v)) { fmt(result, sizeof result, v); pretty(result, r, sizeof r); text_r(s, &F22, 450, 366, r, th.sub); result[0] = 0; }
  }
  for (int i = 0; i < 20; i++) {
    int x = 24 + (i % 4) * 112, y = 400 + (i / 4) * 102;
    int held = hit(s, 100 + i, x, y, 96, 90);
    int op = i % 4 == 3, fn = i < 3;
    u32 bg = i == 19 ? th.accent : op ? mix(th.key, th.accent, .22f) : fn ? th.sep : th.key;
    float in = held ? 4 : 0;
    rrect(s, x + in, y + in, 96 - 2 * in, 90 - 2 * in, ui_rad(28), held ? mix(bg, th.text, .15f) : bg);
    u32 fg = i == 19 ? HEX(0xFFFFFF) : op ? th.accent : th.text;
    if (CC[i] == '<') {
      float p[] = {x+32,y+45, x+43,y+33, x+68,y+33, x+68,y+57, x+43,y+57};
      for (int k = 0; k < 5; k++) line(s, p[k*2], p[k*2+1], p[(k+1)%5*2], p[(k+1)%5*2+1], 2.6f, fg);
      line(s, x+49, y+40, x+59, y+50, 2.6f, fg); line(s, x+59, y+40, x+49, y+50, 2.6f, fg);
    } else text_c(s, &F36, x + 48, y + 59, CK[i], fg);
  }
}

/* ───────────── notes ───────────── */
static int note_open = -1, cursor, shift, symbols;
static float note_slide, notes_scroll;
static int note_order(int *idx) {
  int n = 0;
  for (int i = 0; i < MAXNOTES; i++) if (st.notes[i].used) idx[n++] = i;
  for (int i = 1; i < n; i++) { int v = idx[i], j = i; while (j && st.notes[idx[j-1]].stamp < st.notes[v].stamp) { idx[j] = idx[j-1]; j--; } idx[j] = v; }
  return n;
}
static void note_close(void) {
  if (note_open >= 0 && !st.notes[note_open].text[0]) { st.notes[note_open].used = 0; save_later(); }
  note_open = -1;
}
static void note_edit(int ch) {
  if (note_open < 0) return;
  Note *n = &st.notes[note_open]; int len = strlen(n->text);
  if (cursor > len) cursor = len;
  if (ch == 8) { if (!cursor) return; memmove(n->text + cursor - 1, n->text + cursor, len - cursor + 1); cursor--; }
  else { if (len >= NOTELEN - 1) return; memmove(n->text + cursor + 1, n->text + cursor, len - cursor + 1); n->text[cursor++] = ch; }
  n->stamp = time(NULL); save_later();
}
static void first_line(const char *t, char *out, int max, const Font *f, int width, const char **rest) {
  int k = 0;
  while (*t && *t != '\n' && k < max - 5) { out[k++] = *t++; out[k] = 0; if (text_w(f, out) > width) { while (*t && *t != '\n') t++; strcpy(out + k - 1, "…"); k += 2; break; } }
  out[k] = 0; if (*t == '\n') t++;
  if (rest) *rest = t;
}
static void note_layout(Surf *s, const char *t, int draw, int qx, int qy) {
  int x = 28, y = 140, len = strlen(t), best = len; float bd = 1e9f;
  for (int i = 0; i <= len; i++) {
    char c[2] = {t[i], 0};
    if (t[i] && t[i] != ' ' && t[i] != '\n' && (!i || t[i-1] == ' ' || t[i-1] == '\n')) {
      char word[64]; int k = 0;
      while (t[i+k] && t[i+k] != ' ' && t[i+k] != '\n' && k < 62) { word[k] = t[i+k]; k++; }
      word[k] = 0;
      if (x + text_w(&F22, word) > 452 && text_w(&F22, word) <= 424) { x = 28; y += 34; }
    }
    int w = t[i] && t[i] != '\n' ? text_w(&F22, c) : 0;
    if (x + w > 452) { x = 28; y += 34; }
    if (draw && i == cursor) { if (fmod(now, 1.0) < .55) fill(s, x, y - 22, 2, 28, th.accent); animate(); }
    if (!draw) { float d = fabsf((float)(qy - (y - 8))) * 100 + fabsf((float)(qx - x)); if (d < bd) { bd = d; best = i; } }
    if (!t[i]) break;
    if (t[i] == '\n') { x = 28; y += 34; continue; }
    if (draw) text(s, &F22, x, y, c, th.text);
    x += w;
  }
  if (!draw) cursor = best;
}
static void notes_draw(Surf *s) {
  int idx[MAXNOTES], n = note_order(idx);
  approach(&note_slide, note_open >= 0, 14);
  if (note_slide < .999f) {
    header(s, "Notes", 0);
    char b[32]; snprintf(b, sizeof b, "%d note%s", n, n == 1 ? "" : "s"); text(s, &F14, 26, 124, b, th.sub);
    int max = n * 104 - 700; scroll_area(&notes_scroll, max > 0 ? max : 0);
    clip_set(s, 0, 140, SW, SH - 140);
    for (int i = 0; i < n; i++) {
      int y = 144 + i * 104 - (int)notes_scroll; char l1[96], l2[96]; const char *rest;
      int held = note_open < 0 && hit(s, 2000 + idx[i], 16, y, 448, 92);
      rrect(s, 16, y, 448, 92, ui_rad(22), held ? th.sep : th.card);
      first_line(st.notes[idx[i]].text, l1, sizeof l1, &F18, 400, &rest);
      first_line(rest, l2, sizeof l2, &F14, 400, NULL);
      text(s, &F18, 36, y + 38, l1[0] ? l1 : "New note", th.text);
      text(s, &F14, 36, y + 68, l2[0] ? l2 : "No additional text", th.sub);
    }
    if (!n) text_c(s, &F18, 240, 440, "No notes yet. Tap + to write one.", th.sub);
    clip_reset(s);
    if (n < MAXNOTES) {
      int held = note_open < 0 && hit(s, 910, 380, 826, 76, 76);
      shadow(s, 384, 830, 68, 68, 34, 12, 7);
      circle(s, 418, 864, held ? 32 : 35, th.accent);
      line(s, 405, 864, 431, 864, 3.6f, HEX(0xFFFFFF)); line(s, 418, 851, 418, 877, 3.6f, HEX(0xFFFFFF));
    }
  }
  if (note_slide > .001f) {
    int off = (int)((1 - note_slide) * SW);
    static Surf *ed; static char shown[NOTELEN];
    if (!ed) ed = surf_new(SW, SH);
    if (note_open >= 0) strcpy(shown, st.notes[note_open].text);
    fill(ed, 0, 0, SW, SH, th.bg);
    header(ed, "Edit", 1);
    button(ed, 911, 372, 50, 90, 44, "Delete", th.card, HEX(0xE5484D));
    clip_set(ed, 0, 106, SW, 540);
    note_layout(ed, shown, 1, 0, 0);
    clip_reset(ed);
    if (!shown[0]) text(ed, &F22, 34, 140, "Start typing…", th.sub);
    hit(ed, 912, 0, 106, SW, 540);
    soft_keyboard(ed, shift, symbols, 1000, 900, 901, 902, 903, "return");
    blit(s, ed, off, 0, 255);
  }
}
static void notes_tap(int id, int x, int y) {
  if (id >= 2000) { note_open = id - 2000; cursor = strlen(st.notes[note_open].text); shift = symbols = 0; return; }
  if (id == 910) {
    for (int i = 0; i < MAXNOTES; i++) if (!st.notes[i].used) {
      memset(&st.notes[i], 0, sizeof(Note)); st.notes[i].used = 1; st.notes[i].stamp = time(NULL);
      note_open = i; cursor = 0; shift = 1; symbols = 0; break;
    }
  } else if (id == BACK) note_close();
  else if (id == 911 && note_open >= 0) { st.notes[note_open].used = 0; note_open = -1; save_later(); toast("Note deleted"); }
  else if (id == 912 && note_open >= 0) note_layout(NULL, st.notes[note_open].text, 0, x, y);
  else if (id == 900) shift = !shift;
  else if (id == 901) note_edit(8);
  else if (id == 902) symbols = !symbols;
  else if (id == 903) note_edit('\n');
  else if (id >= 1000) { int c = id - 1000; if (shift && !symbols && c >= 'a' && c <= 'z') c -= 32; note_edit(c); shift = 0; }
}

/* ───────────── photos ───────────── */
static Surf *thumb[NPHOTO], *full[2];
static int full_id[2] = {-1, -1}, view = -1, last_view;
static float view_anim, view_x, photo_scroll;
int view_is_open(void) { return view >= 0; }
static Surf *get_full(int i) {
  int k = i % 2;
  if (!full[k]) full[k] = surf_new(SW, SH);
  if (full_id[k] != i) { art_scene(full[k], i); full_id[k] = i; }
  return full[k];
}
static void tile_xy(int i, int *x, int *y) { *x = 16 + (i % 3) * 152; *y = 144 + (i / 3) * 196 - (int)photo_scroll; }
static void photos_draw(Surf *s) {
  header(s, "Photos", 0);
  text(s, &F14, 26, 124, "12 scenes  ·  generated on this device", th.sub);
  scroll_area(&photo_scroll, view < 0 ? 144 : 0);
  clip_set(s, 0, 136, SW, SH - 136);
  for (int i = 0; i < NPHOTO; i++) {
    if (!thumb[i]) { thumb[i] = surf_new(144, 188); art_scene(thumb[i], i); }
    int x, y; tile_xy(i, &x, &y);
    int held = view < 0 && hit(s, 3000 + i, x, y, 144, 188);
    blit_scaled(s, thumb[i], x + (held ? 4 : 0), y + (held ? 4 : 0), held ? 136 : 144, held ? 180 : 188, ui_rad(16), 255);
  }
  clip_reset(s);
  approach(&view_anim, view >= 0, 13);
  if (view_anim > .002f) {
    float p = view_anim; int tx, ty; tile_xy(last_view, &tx, &ty);
    fill(s, 0, 0, SW, SH, alpha(HEX(0x000000), p));
    Surf *f = get_full(last_view);
    if (view >= 0) approach(&view_x, 0, 12);
    blit_scaled(s, f, lerpf(tx, 0, p) + view_x, lerpf(ty, 0, p), lerpf(144, SW, p), lerpf(188, SH, p), lerpf(16, 0, p), 255);
    if (p > .9f && view >= 0) {
      int held = hit(s, BACK, 12, 48, 60, 52);
      circle(s, 40, 74, 22, held ? 0xB0000000 : 0x70000000);
      line(s, 44, 65, 35, 74, 3, HEX(0xFFFFFF)); line(s, 35, 74, 44, 83, 3, HEX(0xFFFFFF));
      char b[48]; snprintf(b, sizeof b, "%s  ·  %d of %d", photo_name(view), view + 1, NPHOTO);
      rrect(s, 90, 810, 300, 38, 19, 0x66000000); text_c(s, &F14, 240, 835, b, HEX(0xFFFFFF));
      button(s, 920, 120, 862, 240, 52, "Set as wallpaper", 0xE6FFFFFF, HEX(0x14161C));
    }
  }
}

/* ───────────── settings ───────────── */
static float set_scroll, sw_anim[6];
static void settings_draw(Surf *s) {
  scroll_area(&set_scroll, 540);
  header(s, "Settings", 0);
  clip_set(s, 0, 112, SW, SH - 112);
  int y = 124 - (int)set_scroll;

  text(s, &F14, 28, y + 14, "APPEARANCE", th.sub); y += 26;
  int h_cust = hit(s, 4300, 16, y, 448, 72);
  rrect(s, 16, y, 448, 72, ui_rad(22), h_cust ? th.sep : th.card);
  circle(s, 52, y + 36, 16, th.accent);
  text(s, &F18, 82, y + 33, "Customize Studio", th.text);
  text(s, &F12, 82, y + 53, "Themes, accent colors, icons, lock screen & more", th.sub);
  text_r(s, &F22, 440, y + 43, "›", th.sub);
  y += 90;

  text(s, &F14, 28, y + 14, "DISPLAY & SYSTEM", th.sub); y += 26;
  static const char *T[5] = {"Dark mode", "Night light", "24-hour clock", "Reduce motion", "Do not disturb"};
  static const char *U[5] = {"Easier on the eyes at night", "Warmer screen colours", NULL, "Faster, simpler transitions", "Silence timer alerts"};
  int *V[5] = {&st.dark, &st.night, &st.h24, &st.reduce_motion, &st.dnd};
  rrect(s, 16, y, 448, 5 * 68, ui_rad(24), th.card);
  for (int i = 0; i < 5; i++) {
    app_row(s, y + i * 68, T[i], U[i]);
    toggle_widget(s, 4100 + i, 384, y + i * 68 + 18, *V[i], &sw_anim[i]);
    if (i) fill(s, 40, y + i * 68, 408, 1, th.sep);
  }
  y += 5 * 68 + 24;

  text(s, &F14, 28, y + 14, "SECURITY", th.sub); y += 26;
  rrect(s, 16, y, 448, st.pad[0] ? 136 : 68, ui_rad(24), th.card);
  hit(s, 4310, 16, y, 448, 68);
  app_row(s, y, st.pad[0] ? "Change Lock PIN" : "Set Lock PIN", st.pad[0] ? "4-digit passcode enabled" : "Protect your lock screen with a PIN");
  text_r(s, &F22, 440, y + 42, "›", th.sub);
  if (st.pad[0]) {
    fill(s, 40, y + 68, 408, 1, th.sep);
    hit(s, 4311, 16, y + 68, 448, 68);
    text(s, &F18, 40, y + 109, "Remove Lock PIN", HEX(0xE5484D));
    y += 160;
  } else {
    y += 92;
  }

  text(s, &F14, 28, y + 14, "SHORTCUTS", th.sub); y += 26;
  rrect(s, 16, y, 448, 136, ui_rad(24), th.card);
  hit(s, 4301, 16, y, 448, 68);
  app_row(s, y, "Network & Wi-Fi", "Open live network status in Browser");
  text_r(s, &F22, 440, y + 42, "›", th.sub);
  fill(s, 40, y + 68, 408, 1, th.sep);
  hit(s, 4302, 16, y + 68, 448, 68);
  app_row(s, y + 68, "System Monitor", "CPU, RAM, uptime & Pi temperature");
  text_r(s, &F22, 440, y + 110, "›", th.sub);
  y += 160;

  text(s, &F14, 28, y + 14, "ABOUT", th.sub); y += 26;
  char res_s[48], temp_s[32];
  snprintf(res_s, sizeof res_s, "%dx%d", disp_w, disp_h);
  float ct = read_cpu_temp();
  if (ct > 0) snprintf(temp_s, sizeof temp_s, "%.1f °C", ct); else strcpy(temp_s, "N/A");
  const char *A[5][2] = {
    {"System", "PebbleOS 2.0"},
    {"Backend", disp_backend},
    {"Resolution", res_s},
    {"CPU Temp", temp_s},
    {"Mode", is_pid1 ? "Standalone (PID 1)" : "Native Linux / Pi"}
  };
  rrect(s, 16, y, 448, 5 * 46 + 10, ui_rad(24), th.card);
  for (int i = 0; i < 5; i++) {
    text(s, &F16, 40, y + 34 + i * 46, A[i][0], th.text);
    text_r(s, &F16, 440, y + 34 + i * 46, A[i][1], th.sub);
    if (i) fill(s, 40, y + 8 + i * 46, 408, 1, th.sep);
  }
  y += 5 * 46 + 34;
  button(s, 4200, 16, y, 448, 58, is_pid1 ? "Shut down" : "Exit PebbleOS", th.card, HEX(0xE5484D));
  clip_reset(s);
}
static void settings_tap(int id) {
  if (id >= 4100 && id < 4105) {
    int *V[5] = {&st.dark, &st.night, &st.h24, &st.reduce_motion, &st.dnd};
    *V[id - 4100] ^= 1; save_later();
  } else if (id == 4200) shutdown_os();
  else if (id == 4300) open_app(APP_CUSTOMIZE);
  else if (id == 4301) open_browser_url("pebble://network");
  else if (id == 4302) open_app(APP_SYSMON);
  else if (id == 4310) pin_start_setup();
  else if (id == 4311) pin_disable();
}

/* ───────────── clock ───────────── */
static int tab, timer_set = 300, timer_running, sw_running, nlaps;
static double timer_end, timer_rest, sw_start, sw_acc, laps[50];
int timer_ringing;
static float tab_x, lap_scroll;
int timer_left(void) { return timer_running ? (int)ceil(timer_end - now) : -1; }
void timer_dismiss(void) { timer_ringing = 0; }
void apps_tick(void) {
  if (timer_running && now >= timer_end) {
    timer_running = 0; timer_rest = 0;
    if (st.dnd) toast("Timer finished"); else timer_ringing = 1;
    animate();
  }
  extra_tick();
}
static void clock_draw(Surf *s) {
  static const char *TN[3] = {"Clock", "Timer", "Stopwatch"};
  header(s, TN[tab], 0);
  approach(&tab_x, tab, 16);
  rrect(s, 16, 850, 448, 62, ui_rad(31), th.card);
  rrect(s, 22 + tab_x * 146, 856, 144, 50, ui_rad(25), th.accent);
  for (int i = 0; i < 3; i++) { hit(s, 5000 + i, 22 + i * 146, 856, 144, 50); text_c(s, &F16, 94 + i * 146, 887, TN[i], fabsf(tab_x - i) < .5f ? HEX(0xFFFFFF) : th.sub); }
  char b[64];
  if (tab == 0) {
    struct tm t = local_now(); struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
    float sec = t.tm_sec + ts.tv_nsec / 1e9f, min = t.tm_min + sec / 60, hr = t.tm_hour % 12 + min / 60;
    float cx = 240, cy = 370;
    shadow(s, 70, 200, 340, 340, 170, 18, 4);
    circle(s, cx, cy, 170, th.card);
    for (int i = 0; i < 60; i++) {
      float a = i * 6.2831853f / 60, r0 = i % 5 ? 150 : 142;
      line(s, cx + sinf(a) * r0, cy - cosf(a) * r0, cx + sinf(a) * 156, cy - cosf(a) * 156, i % 5 ? 1.5f : 3.5f, i % 5 ? th.sep : th.sub);
    }
    float ah = hr * .5235988f, am = min * .1047198f, as = sec * .1047198f;
    line(s, cx, cy, cx + sinf(ah) * 86, cy - cosf(ah) * 86, 9, th.text);
    line(s, cx, cy, cx + sinf(am) * 126, cy - cosf(am) * 126, 6, th.text);
    line(s, cx - sinf(as) * 24, cy + cosf(as) * 24, cx + sinf(as) * 138, cy - cosf(as) * 138, 2.4f, th.accent);
    circle(s, cx, cy, 8, th.accent); circle(s, cx, cy, 3, th.card);
    strftime(b, sizeof b, st.h24 ? "%H:%M" : "%I:%M %p", &t); text_c(s, &F56, 240, 650, b[0] == '0' && !st.h24 ? b + 1 : b, th.text);
    strftime(b, sizeof b, "%A, %e %B %Y", &t); text_c(s, &F18, 240, 695, b, th.sub);
    animate();
  } else if (tab == 1) {
    double left = timer_running ? timer_end - now : timer_rest > 0 ? timer_rest : timer_set;
    int l = (int)ceil(left - 1e-6); if (l < 0) l = 0;
    ring(s, 240, 360, 160, 12, 1, th.sep);
    ring(s, 240, 360, 160, 12, (float)(left / timer_set), th.accent);
    if (l >= 3600) snprintf(b, sizeof b, "%d:%02d:%02d", l / 3600, l / 60 % 60, l % 60); else snprintf(b, sizeof b, "%02d:%02d", l / 60, l % 60);
    text_c(s, &F56, 240, 382, b, th.text);
    if (!timer_running && timer_rest <= 0) {
      static const char *P[4] = {"-1 min", "-10 s", "+10 s", "+1 min"};
      for (int i = 0; i < 4; i++) button(s, 5100 + i, 22 + i * 110, 570, 104, 52, P[i], th.card, th.text);
      static const char *Q[4] = {"10 s", "1 min", "5 min", "10 min"};
      for (int i = 0; i < 4; i++) button(s, 5110 + i, 22 + i * 110, 634, 104, 52, Q[i], th.card, th.sub);
    }
    button(s, 5120, 40, 730, 190, 66, "Reset", th.card, th.text);
    button(s, 5121, 250, 730, 190, 66, timer_running ? "Pause" : timer_rest > 0 ? "Resume" : "Start", th.accent, HEX(0xFFFFFF));
    if (timer_running) animate();
  } else {
    double e = sw_acc + (sw_running ? now - sw_start : 0);
    snprintf(b, sizeof b, "%02d:%02d.%02d", (int)e / 60, (int)e % 60, (int)(e * 100) % 100);
    text(s, &F56, 240 - text_w(&F56, "00:00.00") / 2, 230, b, th.text);
    button(s, 5200, 40, 280, 190, 66, sw_running ? "Lap" : "Reset", th.card, th.text);
    button(s, 5201, 250, 280, 190, 66, sw_running ? "Stop" : "Start", sw_running ? HEX(0xE5484D) : th.accent, HEX(0xFFFFFF));
    int max = nlaps * 52 - 450; scroll_area(&lap_scroll, max > 0 ? max : 0);
    clip_set(s, 0, 370, SW, 466);
    for (int i = 0; i < nlaps; i++) {
      int y = 376 + i * 52 - (int)lap_scroll, k = nlaps - 1 - i;
      double d = laps[k] - (k ? laps[k - 1] : 0);
      snprintf(b, sizeof b, "Lap %d", k + 1); text(s, &F18, 48, y + 32, b, th.sub);
      snprintf(b, sizeof b, "%02d:%02d.%02d", (int)d / 60, (int)d % 60, (int)(d * 100) % 100); text_r(s, &F18, 432, y + 32, b, th.text);
      fill(s, 40, y + 50, 400, 1, th.sep);
    }
    clip_reset(s);
    if (sw_running) animate();
  }
}
static void clock_tap(int id) {
  if (id >= 5000 && id < 5003) tab = id - 5000;
  else if (id >= 5100 && id < 5104) { static const int d[4] = {-60, -10, 10, 60}; timer_set += d[id - 5100]; if (timer_set < 10) timer_set = 10; if (timer_set > 35999) timer_set = 35999; }
  else if (id >= 5110 && id < 5114) { static const int v[4] = {10, 60, 300, 600}; timer_set = v[id - 5110]; }
  else if (id == 5120) { timer_running = 0; timer_rest = 0; }
  else if (id == 5121) {
    if (timer_running) { timer_rest = timer_end - now; timer_running = 0; }
    else { timer_end = now + (timer_rest > 0 ? timer_rest : timer_set); timer_running = 1; timer_rest = 0; }
  } else if (id == 5200) {
    if (sw_running) { if (nlaps < 50) laps[nlaps++] = sw_acc + now - sw_start; } else { sw_acc = 0; nlaps = 0; }
  } else if (id == 5201) {
    if (sw_running) { sw_acc += now - sw_start; sw_running = 0; } else { sw_start = now; sw_running = 1; }
  }
}

/* ───────────── calendar ───────────── */
static int cal_off, cal_sel;
static void cal_draw(Surf *s) {
  struct tm t = local_now(), m = {0};
  m.tm_year = t.tm_year; m.tm_mon = t.tm_mon + cal_off; m.tm_mday = 1; m.tm_hour = 12;
  time_t tt = timegm(&m); gmtime_r(&tt, &m);
  struct tm n = m; n.tm_mon++; time_t tn = timegm(&n);
  int days = (int)((tn - tt) / 86400), first = (m.tm_wday + 6) % 7;
  char b[64];
  header(s, "Calendar", 0);
  rrect(s, 16, 130, 448, 520, ui_rad(28), th.card);
  strftime(b, sizeof b, "%B %Y", &m); text(s, &F28, 40, 186, b, th.text);
  for (int i = 0; i < 2; i++) {
    int x = 360 + i * 56, held = hit(s, 6000 + i, x, 152, 48, 48), d = i ? 1 : -1;
    circle(s, x + 24, 176, 22, held ? th.sep : th.bg);
    line(s, x + 24 - 4 * d, 167, x + 24 + 4 * d, 176, 3, th.accent); line(s, x + 24 + 4 * d, 176, x + 24 - 4 * d, 185, 3, th.accent);
  }
  static const char *W[7] = {"Mo","Tu","We","Th","Fr","Sa","Su"};
  for (int i = 0; i < 7; i++) text_c(s, &F12, 58 + i * 61, 236, W[i], th.sub);
  for (int d = 1; d <= days; d++) {
    int k = first + d - 1, cx = 58 + (k % 7) * 61, cy = 282 + (k / 7) * 62;
    int today = cal_off == 0 && d == t.tm_mday;
    hit(s, 6100 + d, cx - 28, cy - 28, 56, 56);
    if (today) circle(s, cx, cy, 25, th.accent); else if (d == cal_sel) circle(s, cx, cy, 25, th.sep);
    snprintf(b, sizeof b, "%d", d); text_c(s, &F18, cx, cy + 7, b, today ? HEX(0xFFFFFF) : k % 7 > 4 ? th.sub : th.text);
  }
  if (cal_sel > 0 && cal_sel <= days) {
    struct tm x = m; x.tm_mday = cal_sel; time_t ts = timegm(&x); gmtime_r(&ts, &x);
    strftime(b, sizeof b, "%A, %e %B", &x);
    rrect(s, 16, 670, 448, 96, ui_rad(24), th.card);
    rrect(s, 36, 692, 6, 52, 3, th.accent);
    text(s, &F18, 58, 712, b, th.text);
    long diff = (long)(ts / 86400 - time(NULL) / 86400);
    if (!diff) snprintf(b, sizeof b, "Today"); else snprintf(b, sizeof b, diff > 0 ? "In %ld days" : "%ld days ago", labs(diff));
    text(s, &F14, 58, 742, b, th.sub);
  }
}

/* ───────────── 2048 ───────────── */
static int board[16], score, started, over;
static struct { int from, to, val; } moves[16];
static int nmoves, spawned = -1, merged[16];
static float slide_t = 1;
static void spawn(void) {
  int e[16], n = 0; for (int i = 0; i < 16; i++) if (!board[i]) e[n++] = i;
  if (n) { spawned = e[rand() % n]; board[spawned] = rand() % 10 ? 1 : 2; }
}
static void game_new(void) { memset(board, 0, sizeof board); memset(merged, 0, sizeof merged); score = over = nmoves = 0; spawn(); spawn(); spawned = -1; started = 1; }
static void game_move(int dir) {
  if (over) return;
  int nb[16] = {0}, mg[16] = {0}, changed = 0, nm = 0, gained = 0;
  struct { int from, to, val; } mv[16];
  for (int l = 0; l < 4; l++) {
    int idx[4], out = 0, lastfree = 0;
    for (int k = 0; k < 4; k++) idx[k] = dir == 0 ? l*4+k : dir == 1 ? l*4+3-k : dir == 2 ? k*4+l : (3-k)*4+l;
    for (int k = 0; k < 4; k++) {
      int v = board[idx[k]]; if (!v) continue;
      int dst;
      if (lastfree && nb[idx[out-1]] == v && !mg[idx[out-1]]) { dst = idx[out-1]; nb[dst]++; mg[dst] = 1; gained += 1 << nb[dst]; lastfree = 0; }
      else { dst = idx[out++]; nb[dst] = v; lastfree = 1; }
      if (dst != idx[k]) changed = 1;
      mv[nm].from = idx[k]; mv[nm].to = dst; mv[nm].val = v; nm++;
    }
  }
  if (!changed) return;
  memcpy(board, nb, sizeof board); memcpy(merged, mg, sizeof merged); memcpy(moves, mv, sizeof mv); nmoves = nm; score += gained;
  spawn(); slide_t = 0;
  if (score > st.best) { st.best = score; save_later(); }
  over = 1;
  for (int i = 0; i < 16; i++) if (!board[i] || (i % 4 < 3 && board[i] == board[i+1]) || (i < 12 && board[i] == board[i+4])) over = 0;
}
static void tile(Surf *s, float x, float y, int v, float scale) {
  static const u32 col[] = {0, HEX(0xFFF1E0), HEX(0xFFE0BC), HEX(0xFFC089), HEX(0xFF9F68), HEX(0xFF7D5C), HEX(0xF25C54), HEX(0xF7C948), HEX(0xF0B429), HEX(0x5BC8AF), HEX(0x3AA7C9), HEX(0x6C7BEE), HEX(0x8B5CF6)};
  float sz = 96 * scale;
  rrect(s, x + 48 - sz / 2, y + 48 - sz / 2, sz, sz, ui_rad(14), col[v > 12 ? 12 : v]);
  char b[12]; snprintf(b, sizeof b, "%d", 1 << v);
  if (scale > .6f) text_c(s, v < 10 ? &F36 : &F28, (int)x + 48, (int)y + (v < 10 ? 62 : 59), b, v < 4 ? HEX(0x5A4636) : HEX(0xFFFFFF));
}
static void game_draw(Surf *s) {
  if (!started) game_new();
  header(s, "2048", 0);
  char b[32];
  for (int i = 0; i < 2; i++) {
    rrect(s, 24 + i * 138, 130, 126, 76, ui_rad(20), th.card);
    text_c(s, &F12, 87 + i * 138, 156, i ? "BEST" : "SCORE", th.sub);
    snprintf(b, sizeof b, "%d", i ? st.best : score); text_c(s, &F28, 87 + i * 138, 192, b, th.text);
  }
  button(s, 7000, 322, 140, 134, 56, "New game", th.accent, HEX(0xFFFFFF));
  rrect(s, 24, 236, 432, 432, ui_rad(26), th.dark_board);
  for (int i = 0; i < 16; i++) rrect(s, 36 + (i % 4) * 104, 248 + (i / 4) * 104, 96, 96, ui_rad(14), alpha(th.card, .55f));
  if (slide_t < 1) { slide_t += dt / (st.reduce_motion ? .04f : .11f); animate(); }
  static float pop = 1;
  if (slide_t < 1) {
    for (int i = 0; i < nmoves; i++) {
      float t = slide_t * (2 - slide_t), fx = moves[i].from % 4, fy = moves[i].from / 4, tx = moves[i].to % 4, ty = moves[i].to / 4;
      tile(s, 36 + lerpf(fx, tx, t) * 104, 248 + lerpf(fy, ty, t) * 104, moves[i].val, 1);
    }
    pop = 0;
  } else {
    if (pop < 1) { pop += dt / .16f; if (pop > 1) pop = 1; animate(); }
    for (int i = 0; i < 16; i++) if (board[i]) {
      float sc = i == spawned ? .3f + .7f * pop : merged[i] ? 1 + .14f * sinf(pop * 3.14159f) : 1;
      tile(s, 36 + (i % 4) * 104, 248 + (i / 4) * 104, board[i], sc);
    }
  }
  if (over) {
    rrect(s, 24, 236, 432, 432, ui_rad(26), alpha(th.bg, .82f));
    text_c(s, &F36, 240, 440, "Game over", th.text);
    button(s, 7000, 150, 480, 180, 58, "Try again", th.accent, HEX(0xFFFFFF));
  }
  text_c(s, &F14, 240, 712, "Drag across the board, or use the arrow keys", th.sub);
}

/* ───────────── dispatch ───────────── */
void app_opened(int app) {
  if (app == APP_SETTINGS) set_scroll = 0;
  else if (app == APP_CAL) { cal_off = 0; cal_sel = local_now().tm_mday; }
  else if (app == APP_NOTES) { note_close(); note_slide = 0; notes_scroll = 0; }
  else if (app == APP_PHOTOS) { view = -1; view_anim = 0; }
  else extra_opened(app);
}
void app_draw(int app, Surf *s) {
  clip_reset(s);
  fill(s, 0, 0, SW, SH, th.bg);
  switch (app) {
  case APP_CALC: calc_draw(s); break;
  case APP_NOTES: notes_draw(s); break;
  case APP_PHOTOS: photos_draw(s); break;
  case APP_SETTINGS: settings_draw(s); break;
  case APP_CLOCK: clock_draw(s); break;
  case APP_GAME: game_draw(s); break;
  case APP_CAL: cal_draw(s); break;
  default: extra_draw(app, s); break;
  }
}
void app_tap(int app, int id, int x, int y) {
  switch (app) {
  case APP_CALC: if (id >= 100 && id < 120) calc_input(CC[id - 100]); break;
  case APP_NOTES: notes_tap(id, x, y); break;
  case APP_PHOTOS:
    if (id >= 3000 && id < 3000 + NPHOTO) { view = last_view = id - 3000; view_x = 0; }
    else if (id == BACK) view = -1;
    else if (id == 920 && view >= 0) { set_wallpaper(view); toast("Wallpaper updated"); }
    break;
  case APP_SETTINGS: settings_tap(id); break;
  case APP_CLOCK: clock_tap(id); break;
  case APP_GAME: if (id == 7000) game_new(); break;
  case APP_CAL:
    if (id == 6000 || id == 6001) { cal_off += id == 6001 ? 1 : -1; cal_sel = 0; }
    else if (id > 6100) cal_sel = id - 6100;
    break;
  default: extra_tap(app, id, x, y); break;
  }
}
int app_swipe(int app, int dx, int dy) {
  if (app == APP_GAME && (abs(dx) > 30 || abs(dy) > 30)) { game_move(abs(dx) > abs(dy) ? (dx > 0) : 2 + (dy > 0)); return 1; }
  if (app == APP_PHOTOS && view >= 0 && abs(dx) > 60 && abs(dx) > abs(dy)) {
    view = last_view = (view + (dx < 0 ? 1 : NPHOTO - 1)) % NPHOTO;
    view_x = dx < 0 ? SW : -SW; return 1;
  }
  if (app == APP_CAL && abs(dx) > 70 && abs(dx) > abs(dy)) { cal_off += dx < 0 ? 1 : -1; cal_sel = 0; return 1; }
  return extra_swipe(app, dx, dy);
}
void app_key(int app, int code, int ch) {
  if (app == APP_NOTES && note_open >= 0) {
    shift = 0;
    if (code == KEY_BACKSPACE) note_edit(8);
    else if (code == KEY_ENTER) note_edit('\n');
    else if (code == KEY_LEFT) { if (cursor) cursor--; }
    else if (code == KEY_RIGHT) { if (st.notes[note_open].text[cursor]) cursor++; }
    else if (ch) note_edit(ch);
  } else if (app == APP_CALC) {
    if (ch && strchr("0123456789.+-*/%=", ch)) calc_input(ch);
    else if (code == KEY_ENTER) calc_input('=');
    else if (code == KEY_BACKSPACE) calc_input('<');
    else if (ch == 'c') calc_input('C');
  } else if (app == APP_GAME) {
    if (code == KEY_LEFT) game_move(0); else if (code == KEY_RIGHT) game_move(1);
    else if (code == KEY_UP) game_move(2); else if (code == KEY_DOWN) game_move(3);
  } else {
    extra_key(app, code, ch);
  }
}
