/* Software renderer: every pixel on screen is produced here. */
#include "os.h"
#include "font_data.h"

static inline u32 blend(u32 d, u32 s, u32 a) { /* a: 0..255 */
  a += a >> 7;
  u32 rb = ((s & 0xFF00FF) * a + (d & 0xFF00FF) * (256 - a)) >> 8;
  u32 g = ((s & 0x00FF00) * a + (d & 0x00FF00) * (256 - a)) >> 8;
  return 0xFF000000u | (rb & 0xFF00FF) | (g & 0x00FF00);
}
u32 mix(u32 a, u32 b, float t) {
  t = clampf(t, 0, 1); u32 k = (u32)(t * 256), r = 0;
  for (int i = 0; i < 32; i += 8) r |= ((((a >> i) & 255) * (256 - k) + ((b >> i) & 255) * k) >> 8) << i;
  return r;
}
Surf *surf_new(int w, int h) {
  Surf *s = calloc(1, sizeof *s); s->w = w; s->h = h; s->px = calloc((size_t)w * h, 4); clip_reset(s); return s;
}
void clip_reset(Surf *s) { s->cx0 = s->cy0 = 0; s->cx1 = s->w; s->cy1 = s->h; }
void clip_set(Surf *s, int x, int y, int w, int h) {
  s->cx0 = x < 0 ? 0 : x; s->cy0 = y < 0 ? 0 : y;
  s->cx1 = x + w > s->w ? s->w : x + w; s->cy1 = y + h > s->h ? s->h : y + h;
}
static inline void px(Surf *s, int x, int y, u32 c, u32 a) {
  if (x < s->cx0 || y < s->cy0 || x >= s->cx1 || y >= s->cy1 || !a) return;
  u32 *p = &s->px[y * s->w + x];
  *p = a >= 255 ? (c | 0xFF000000u) : blend(*p, c, a);
}
static void span(Surf *s, int x0, int x1, int y, u32 c, u32 a) {
  if (y < s->cy0 || y >= s->cy1 || !a) return;
  if (x0 < s->cx0) x0 = s->cx0;
  if (x1 > s->cx1) x1 = s->cx1;
  u32 *p = s->px + y * s->w;
  if (a >= 255) for (int x = x0; x < x1; x++) p[x] = c | 0xFF000000u;
  else for (int x = x0; x < x1; x++) p[x] = blend(p[x], c, a);
}
void fill(Surf *s, int x, int y, int w, int h, u32 c) {
  for (int j = y; j < y + h; j++) span(s, x, x + w, j, c, c >> 24);
}
/* rounded rectangle with anti-aliased corners, optional vertical gradient */
static void rr(Surf *s, int x, int y, int w, int h, int r, u32 top, u32 bot) {
  if (w <= 0 || h <= 0) return;
  if (r > w / 2) r = w / 2;
  if (r > h / 2) r = h / 2;
  for (int j = 0; j < h; j++) {
    int yy = y + j;
    if (yy < s->cy0 || yy >= s->cy1) continue;
    u32 c = top == bot ? top : mix(top, bot, h > 1 ? (float)j / (h - 1) : 0), a = c >> 24;
    int cy = j < r ? r - j : j >= h - r ? j - (h - r) + 1 : 0;
    if (!cy) { span(s, x, x + w, yy, c, a); continue; }
    float dy = cy - 0.5f;
    for (int i = 0; i < r; i++) {
      float dx = r - i - 0.5f, cov = r + 0.5f - sqrtf(dx * dx + dy * dy);
      if (cov <= 0) continue;
      u32 aa = cov >= 1 ? a : (u32)(a * cov);
      px(s, x + i, yy, c, aa); px(s, x + w - 1 - i, yy, c, aa);
    }
    span(s, x + r, x + w - r, yy, c, a);
  }
}
void rrect(Surf *s, float x, float y, float w, float h, float r, u32 c) {
  rr(s, lroundf(x), lroundf(y), lroundf(w), lroundf(h), lroundf(r), c, c);
}
void rrect_grad(Surf *s, int x, int y, int w, int h, int r, u32 top, u32 bot) { rr(s, x, y, w, h, r, top, bot); }
void circle(Surf *s, float cx, float cy, float r, u32 c) {
  u32 a = c >> 24;
  for (int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++) {
    if (y < s->cy0 || y >= s->cy1) continue;
    float dy = y + .5f - cy;
    for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) {
      float dx = x + .5f - cx, cov = r + .5f - sqrtf(dx * dx + dy * dy);
      if (cov > 0) px(s, x, y, c, cov >= 1 ? a : (u32)(a * cov));
    }
  }
}
/* circular arc starting at 12 o'clock, clockwise, covering frac of a turn */
void ring(Surf *s, float cx, float cy, float r, float t, float frac, u32 c) {
  u32 a = c >> 24;
  if (frac <= 0) return;
  for (int y = (int)(cy - r - t); y <= (int)(cy + r + t); y++) {
    if (y < s->cy0 || y >= s->cy1) continue;
    float dy = y + .5f - cy;
    for (int x = (int)(cx - r - t); x <= (int)(cx + r + t); x++) {
      float dx = x + .5f - cx, d2 = dx * dx + dy * dy;
      float out = r + t / 2 + .5f, in = r - t / 2 - .5f;
      if (d2 > out * out || d2 < in * in) continue;
      if (frac < 1) { float ang = atan2f(dx, -dy) / 6.2831853f; if (ang < 0) ang += 1; if (ang > frac) continue; }
      float cov = t / 2 + .5f - fabsf(sqrtf(d2) - r);
      if (cov > 0) px(s, x, y, c, cov >= 1 ? a : (u32)(a * cov));
    }
  }
}
void line(Surf *s, float x0, float y0, float x1, float y1, float t, u32 c) {
  float vx = x1 - x0, vy = y1 - y0, l2 = vx * vx + vy * vy, h = t / 2;
  int bx0 = (int)(fminf(x0, x1) - h - 1), bx1 = (int)(fmaxf(x0, x1) + h + 2);
  int by0 = (int)(fminf(y0, y1) - h - 1), by1 = (int)(fmaxf(y0, y1) + h + 2);
  u32 a = c >> 24;
  for (int y = by0; y < by1; y++) for (int x = bx0; x < bx1; x++) {
    float qx = x + .5f - x0, qy = y + .5f - y0, u = l2 > 0 ? clampf((qx * vx + qy * vy) / l2, 0, 1) : 0;
    float dx = qx - vx * u, dy = qy - vy * u, cov = h + .5f - sqrtf(dx * dx + dy * dy);
    if (cov > 0) px(s, x, y, c, cov >= 1 ? a : (u32)(a * cov));
  }
}
/* even-odd polygon fill, 4x vertical supersampling with exact horizontal coverage */
void poly(Surf *s, const float *p, int n, u32 c) {
  float miny = 1e9f, maxy = -1e9f;
  for (int i = 0; i < n; i++) { miny = fminf(miny, p[i * 2 + 1]); maxy = fmaxf(maxy, p[i * 2 + 1]); }
  static float cov[2048];
  int W = s->w < 2048 ? s->w : 2048;
  for (int y = (int)floorf(miny); y <= (int)maxy; y++) {
    if (y < s->cy0 || y >= s->cy1) continue;
    int lo = W, hi = 0;
    memset(cov, 0, sizeof(float) * W);
    for (int k = 0; k < 4; k++) {
      float sy = y + (k + .5f) / 4, xs[64]; int m = 0;
      for (int i = 0; i < n && m < 64; i++) {
        float ax = p[i * 2], ay = p[i * 2 + 1], bx = p[(i + 1) % n * 2], by = p[(i + 1) % n * 2 + 1];
        if ((ay <= sy && by > sy) || (by <= sy && ay > sy)) xs[m++] = ax + (sy - ay) * (bx - ax) / (by - ay);
      }
      for (int i = 1; i < m; i++) { float v = xs[i]; int j = i; while (j && xs[j - 1] > v) { xs[j] = xs[j - 1]; j--; } xs[j] = v; }
      for (int i = 0; i + 1 < m; i += 2) {
        float a = clampf(xs[i], 0, W), b = clampf(xs[i + 1], 0, W);
        for (int x = (int)a; x < b && x < W; x++) {
          float v = fminf(b, x + 1) - fmaxf(a, x);
          if (v > 0) { cov[x] += v / 4; if (x < lo) lo = x; if (x > hi) hi = x; }
        }
      }
    }
    for (int x = lo; x <= hi; x++) px(s, x, y, c, (u32)((c >> 24) * fminf(cov[x], 1)));
  }
}
void shadow(Surf *s, int x, int y, int w, int h, int r, int spread, int strength) {
  for (int i = spread; i > 0; i -= 2)
    rr(s, x - i, y - i + spread / 3, w + 2 * i, h + 2 * i, r + i, (u32)strength << 24, (u32)strength << 24);
}

static int utf8(const char **p) {
  const unsigned char *s = (const unsigned char *)*p; int c = *s++;
  if (c >= 0xE0) { c = ((c & 15) << 12) | ((s[0] & 63) << 6) | (s[1] & 63); s += 2; }
  else if (c >= 0xC0) { c = ((c & 31) << 6) | (s[0] & 63); s++; }
  *p = (const char *)s; return c;
}
static const Glyph *glyph(const Font *f, int cp) {
  if (cp >= 32 && cp < 127) return &f->g[cp - 32];
  for (int i = 95; i < f->n; i++) if (f->g[i].cp == cp) return &f->g[i];
  return &f->g['?' - 32];
}
int text_w(const Font *f, const char *t) { int w = 0; while (*t) w += glyph(f, utf8(&t))->adv; return (w + 32) >> 6; }
static unsigned char sharp_lut[256];
static int sharp_ready;
static void init_sharp_lut(void) {
  sharp_ready = 1;
  for (int i = 0; i < 256; i++) {
    /* gentle gamma + contrast boost for razor-sharp glyph edges */
    float v = i / 255.0f;
    v = powf(v, 0.72f) * 1.12f;
    if (v > 1.0f) v = 1.0f;
    sharp_lut[i] = (unsigned char)(v * 255.0f + 0.5f);
  }
}
int text(Surf *s, const Font *f, int x, int base, const char *t, u32 c) {
  if (!sharp_ready) init_sharp_lut();
  int pen = x << 6; u32 a = c >> 24;
  while (*t) {
    const Glyph *g = glyph(f, utf8(&t));
    int gx = ((pen + 32) >> 6) + g->x, gy = base + g->y;
    const unsigned char *d = f->data + g->off;
    if (gy + g->h > s->cy0 && gy < s->cy1 && gx + g->w > s->cx0 && gx < s->cx1)
      for (int j = 0; j < g->h; j++) for (int i = 0; i < g->w; i++) {
        u32 cov = sharp_lut[d[j * g->w + i]];
        if (cov) px(s, gx + i, gy + j, c, cov * a / 255);
      }
    pen += g->adv;
  }
  return pen >> 6;
}
void text_c(Surf *s, const Font *f, int cx, int base, const char *t, u32 c) { text(s, f, cx - text_w(f, t) / 2, base, t, c); }
void text_r(Surf *s, const Font *f, int rx, int base, const char *t, u32 c) { text(s, f, rx - text_w(f, t), base, t, c); }

/* copy a surface (using its per-pixel alpha) with global alpha 0..255 */
void blit(Surf *d, const Surf *s, int x, int y, int a) {
  int x0 = x < d->cx0 ? d->cx0 - x : 0, y0 = y < d->cy0 ? d->cy0 - y : 0;
  int x1 = x + s->w > d->cx1 ? d->cx1 - x : s->w, y1 = y + s->h > d->cy1 ? d->cy1 - y : s->h;
  if (a <= 0 || x1 <= x0) return;
  for (int j = y0; j < y1; j++) {
    const u32 *sp = s->px + j * s->w; u32 *dp = d->px + (j + y) * d->w + x;
    for (int i = x0; i < x1; i++) {
      u32 c = sp[i], ca = (c >> 24) * a / 255;
      if (ca >= 255) dp[i] = c; else if (ca) dp[i] = blend(dp[i], c, ca);
    }
  }
}
static inline u32 lerp8(u32 a, u32 b, u32 t) {
  u32 rb = (((a & 0xFF00FF) * (256 - t) + (b & 0xFF00FF) * t) >> 8) & 0xFF00FF;
  u32 ag = ((((a >> 8) & 0xFF00FF) * (256 - t) + ((b >> 8) & 0xFF00FF) * t)) & 0xFF00FF00;
  return rb | ag;
}
/* bilinear scale into a rounded destination rectangle (fixed point) */
void blit_scaled(Surf *d, const Surf *s, float fx, float fy, float fw, float fh, float fr, int a) {
  int x = lroundf(fx), y = lroundf(fy), w = lroundf(fw), h = lroundf(fh), r = lroundf(fr);
  if (w < 1 || h < 1 || a <= 0) return;
  if (r > w / 2) r = w / 2;
  if (r > h / 2) r = h / 2;
  int sx = ((s->w - 1) << 16) / (w > 1 ? w - 1 : 1), sy = ((s->h - 1) << 16) / (h > 1 ? h - 1 : 1);
  for (int j = 0; j < h; j++) {
    int yy = y + j;
    if (yy < d->cy0 || yy >= d->cy1) continue;
    int v = j * sy, iy = v >> 16, ty = (v >> 8) & 255, iy1 = iy + 1 < s->h ? iy + 1 : iy;
    const u32 *r0 = s->px + iy * s->w, *r1 = s->px + iy1 * s->w;
    int cy = j < r ? r - j : j >= h - r ? j - (h - r) + 1 : 0;
    int i0 = x < d->cx0 ? d->cx0 - x : 0, i1 = x + w > d->cx1 ? d->cx1 - x : w;
    u32 *dp = d->px + yy * d->w + x;
    for (int i = i0; i < i1; i++) {
      int u = i * sx, ix = u >> 16, tx = (u >> 8) & 255, ix1 = ix + 1 < s->w ? ix + 1 : ix;
      u32 c = lerp8(lerp8(r0[ix], r0[ix1], tx), lerp8(r1[ix], r1[ix1], tx), ty);
      u32 ca = (c >> 24) * a / 255;
      if (cy && (i < r || i >= w - r)) {
        float dx = (i < r ? r - i : i - (w - r) + 1) - .5f, dy = cy - .5f;
        float cov = r + .5f - sqrtf(dx * dx + dy * dy);
        if (cov <= 0) continue;
        if (cov < 1) ca = (u32)(ca * cov);
      }
      if (ca >= 255) dp[i] = c; else if (ca) dp[i] = blend(dp[i], c, ca);
    }
  }
}
static void box(u32 *src, u32 *dst, int n, int stride, int r) {
  int sr = 0, sg = 0, sb = 0, d = 2 * r + 1;
  for (int i = -r; i <= r; i++) { u32 c = src[(i < 0 ? 0 : i >= n ? n - 1 : i) * stride]; sr += (c >> 16) & 255; sg += (c >> 8) & 255; sb += c & 255; }
  for (int i = 0; i < n; i++) {
    dst[i * stride] = RGB(sr / d, sg / d, sb / d);
    int a = i + r + 1, b = i - r;
    u32 c = src[(a >= n ? n - 1 : a) * stride], e = src[(b < 0 ? 0 : b) * stride];
    sr += (int)((c >> 16) & 255) - (int)((e >> 16) & 255);
    sg += (int)((c >> 8) & 255) - (int)((e >> 8) & 255);
    sb += (int)(c & 255) - (int)(e & 255);
  }
}
/* frosted glass: downsample 4x, three box passes, upsample */
void blur(Surf *s, int radius) {
  int w = s->w / 4, h = s->h / 4, r = radius / 4 + 1;
  Surf *a = surf_new(w, h); u32 *t = malloc((size_t)w * h * 4);
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) a->px[y * w + x] = s->px[(y * 4 + 2) * s->w + x * 4 + 2] | 0xFF000000u;
  for (int k = 0; k < 3; k++) {
    for (int y = 0; y < h; y++) box(a->px + y * w, t + y * w, w, 1, r);
    for (int x = 0; x < w; x++) box(t + x, a->px + x, h, w, r);
  }
  clip_reset(s); blit_scaled(s, a, 0, 0, s->w, s->h, 0, 255);
  free(t); free(a->px); free(a);
}
