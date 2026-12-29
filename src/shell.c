/* PebbleOS 2.0 init + shell: display, input, storage, lock screen, home, system UI.
 * Runs both as PID 1 in QEMU (x86-64) and natively on Raspberry Pi 3 A+ (DRM or /dev/fb0). */
#include "os.h"
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <net/if.h>
#include <arpa/inet.h>
#include <linux/input.h>
#include <linux/fb.h>
#if __has_include(<drm/drm.h>) && __has_include(<drm/drm_mode.h>)
#include <drm/drm.h>
#include <drm/drm_mode.h>
#else
#include "drm_min.h"
#endif

State st;
Theme th;
double now;
float dt;
int is_pid1;
int disp_w = SW, disp_h = SH;
const char *disp_backend = "unknown";
const char *data_path_used = "memory";

const char *APP_NAME[NAPPS] = {
  "Calculator", "Notes", "Photos", "Settings", "Clock", "2048", "Calendar",
  "Browser", "Customize", "Files", "Terminal", "Tasks", "SysMon",
  "Sketch", "Snake", "Convert"
};

/* ───────────── kernel & display glue ───────────── */
static int drm_fd = -1, fb_fd = -1, fb_pitch, fb_bpp = 32;
static uint32_t fb_id;
static uint8_t *fb_mem;
static size_t fb_size;
static int using_fbdev, using_drm_native;
static int vp_x, vp_y, vp_w = SW, vp_h = SH; /* scaled viewport inside physical screen */
static int rel_mouse_seen;

static void die(const char *m) {
  printf("pebble: %s (%s)\n", m, strerror(errno));
  fflush(stdout);
  if (is_pid1) { sleep(30); reboot(RB_POWER_OFF); }
  exit(1);
}
static void load_module(const char *path) {
  int fd = open(path, O_RDONLY);
  if (fd < 0) return;
  if (syscall(SYS_finit_module, fd, "", 0) && errno != EEXIST) printf("pebble: cannot load %s\n", path);
  close(fd);
}

static void calc_viewport(void) {
  if (disp_w == SW && disp_h == SH) { vp_x = 0; vp_y = 0; vp_w = SW; vp_h = SH; return; }
  float sx = (float)disp_w / SW;
  float sy = (float)disp_h / SH;
  float sc = sx < sy ? sx : sy;
  if (disp_h > SW && disp_w > disp_h) sc *= 0.96f; /* slight breathing bezel on landscape HDMI */
  vp_w = (int)(SW * sc);
  vp_h = (int)(SH * sc);
  if (vp_w < 1) vp_w = 1;
  if (vp_h < 1) vp_h = 1;
  vp_x = (disp_w - vp_w) / 2;
  vp_y = (disp_h - vp_h) / 2;
}

static int try_drm_device(const char *path) {
  int fd = open(path, O_RDWR);
  if (fd < 0) return 0;
  struct drm_mode_card_res res = {0};
  uint32_t crtcs[16], conns[16], encs[16], fbs[16];
  if (ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res)) { close(fd); return 0; }
  if (res.count_connectors == 0 || res.count_crtcs == 0) { close(fd); return 0; }
  res.count_fbs = res.count_fbs > 16 ? 16 : res.count_fbs;
  res.count_crtcs = res.count_crtcs > 16 ? 16 : res.count_crtcs;
  res.count_connectors = res.count_connectors > 16 ? 16 : res.count_connectors;
  res.count_encoders = res.count_encoders > 16 ? 16 : res.count_encoders;
  res.crtc_id_ptr = (uintptr_t)crtcs; res.connector_id_ptr = (uintptr_t)conns;
  res.encoder_id_ptr = (uintptr_t)encs; res.fb_id_ptr = (uintptr_t)fbs;
  if (ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res)) { close(fd); return 0; }

  uint32_t chosen_conn = 0, chosen_crtc = crtcs[0];
  struct drm_mode_modeinfo chosen_mode = {0};
  int found_exact = 0, found_any = 0;

  for (unsigned ci = 0; ci < res.count_connectors; ci++) {
    struct drm_mode_modeinfo modes[64];
    struct drm_mode_get_connector c = {0};
    c.connector_id = conns[ci];
    if (ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &c)) continue;
    if (c.connection != 1 || c.count_modes == 0) continue;
    c.count_props = 0; c.count_encoders = 0;
    if (c.count_modes > 64) c.count_modes = 64;
    c.modes_ptr = (uintptr_t)modes;
    if (ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &c)) continue;
    chosen_conn = conns[ci];
    int found_pref = 0;
    for (unsigned i = 0; i < c.count_modes; i++) {
      if (modes[i].hdisplay == SW && modes[i].vdisplay == SH) {
        chosen_mode = modes[i]; found_exact = 1; break;
      }
      if ((modes[i].type & DRM_MODE_TYPE_PREFERRED) && !found_pref) {
        chosen_mode = modes[i]; found_pref = 1; found_any = 1;
      } else if (!found_any) {
        chosen_mode = modes[i]; found_any = 1;
      }
    }
    if (c.encoder_id) {
      struct drm_mode_get_encoder enc = {.encoder_id = c.encoder_id};
      if (!ioctl(fd, DRM_IOCTL_MODE_GETENCODER, &enc) && enc.crtc_id) chosen_crtc = enc.crtc_id;
    }
    if (found_exact || found_any) break;
  }

  if (!chosen_conn || (is_pid1 && !found_exact)) {
    /* QEMU virtual GPU always accepts exact 480x960 portrait timing — no sidebars, 1:1 sharp pixels, exact mouse! */
    if (!chosen_conn) chosen_conn = conns[0];
    memset(&chosen_mode, 0, sizeof chosen_mode);
    chosen_mode.hdisplay = SW; chosen_mode.hsync_start = SW + 8; chosen_mode.hsync_end = SW + 40; chosen_mode.htotal = SW + 80;
    chosen_mode.vdisplay = SH; chosen_mode.vsync_start = SH + 3; chosen_mode.vsync_end = SH + 9; chosen_mode.vtotal = SH + 30;
    chosen_mode.vrefresh = 60; chosen_mode.clock = chosen_mode.htotal * chosen_mode.vtotal * 60 / 1000;
    strcpy(chosen_mode.name, "phone");
    found_exact = 1;
  }

  int w = chosen_mode.hdisplay, h = chosen_mode.vdisplay;
  struct drm_mode_create_dumb d = {.width = w, .height = h, .bpp = 32};
  if (ioctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &d)) { close(fd); return 0; }
  struct drm_mode_fb_cmd f = {.width = w, .height = h, .pitch = d.pitch, .bpp = 32, .depth = 24, .handle = d.handle};
  if (ioctl(fd, DRM_IOCTL_MODE_ADDFB, &f)) { close(fd); return 0; }
  struct drm_mode_map_dumb m = {.handle = d.handle};
  if (ioctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &m)) { close(fd); return 0; }
  uint8_t *mem = mmap(0, d.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, m.offset);
  if (mem == MAP_FAILED) { close(fd); return 0; }
  struct drm_mode_crtc cr = {
    .crtc_id = chosen_crtc, .fb_id = f.fb_id,
    .set_connectors_ptr = (uintptr_t)&chosen_conn, .count_connectors = 1,
    .mode = chosen_mode, .mode_valid = 1
  };
  if (ioctl(fd, DRM_IOCTL_MODE_SETCRTC, &cr)) { munmap(mem, d.size); close(fd); return 0; }

  drm_fd = fd; fb_mem = mem; fb_size = d.size; fb_pitch = d.pitch; fb_bpp = 32; fb_id = f.fb_id;
  disp_w = w; disp_h = h; using_fbdev = 0; using_drm_native = 1;
  disp_backend = found_exact && w == SW && h == SH ? "DRM (480x960)" : "DRM (HDMI Scaled)";
  calc_viewport();
  /* fill HDMI backdrop once with subtle dark frame */
  if (disp_w != SW || disp_h != SH) memset(fb_mem, 0x0B, fb_size);
  return 1;
}

static int try_fbdev(void) {
  int fd = open("/dev/fb0", O_RDWR);
  if (fd < 0) return 0;
  struct fb_var_screeninfo vinfo;
  struct fb_fix_screeninfo finfo;
  if (ioctl(fd, FBIOGET_VSCREENINFO, &vinfo) || ioctl(fd, FBIOGET_FSCREENINFO, &finfo)) {
    close(fd); return 0;
  }
  if (vinfo.bits_per_pixel != 32 && vinfo.bits_per_pixel != 16) {
    close(fd); return 0;
  }
  size_t sz = (size_t)finfo.line_length * vinfo.yres_virtual;
  if (sz < (size_t)finfo.line_length * vinfo.yres) sz = (size_t)finfo.line_length * vinfo.yres;
  uint8_t *mem = mmap(0, sz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  if (mem == MAP_FAILED) { close(fd); return 0; }
  fb_fd = fd; fb_mem = mem; fb_size = sz; fb_pitch = finfo.line_length; fb_bpp = vinfo.bits_per_pixel;
  disp_w = vinfo.xres; disp_h = vinfo.yres; using_fbdev = 1; using_drm_native = 0;
  disp_backend = "Linux fbdev";
  calc_viewport();
  memset(fb_mem, 0x0B, fb_size);
  return 1;
}

static void display_init(void) {
  for (int i = 0; i < 60; i++) {
    if (try_drm_device("/dev/dri/card0")) return;
    if (try_drm_device("/dev/dri/card1")) return;
    if (try_fbdev()) return;
    usleep(50000);
  }
  die("no display device (/dev/dri/card0, card1, or /dev/fb0)");
}

/* copy only rows that changed, applying brightness / night light, scaling if HDMI != 480x960 */
static void present(Surf *s) {
  static u32 prev[SW * SH], out[SW];
  static unsigned char lr[256], lg[256], lb[256];
  static int lb_key = -1;
  int key = st.brightness * 2 + st.night;
  int force = 0;
  if (key != lb_key) {
    lb_key = key; force = 1;
    for (int i = 0; i < 256; i++) {
      int v = i * st.brightness / 100;
      lr[i] = v; lg[i] = st.night ? v * 88 / 100 : v; lb[i] = st.night ? v * 68 / 100 : v;
    }
  }
  int plain = st.brightness == 100 && !st.night;

  /* Fast 1:1 path (QEMU 480x960 32-bit) */
  if (disp_w == SW && disp_h == SH && fb_bpp == 32) {
    int y0 = -1, y1 = 0;
    for (int y = 0; y < SH; y++) {
      u32 *row = s->px + y * SW;
      if (!force && !memcmp(row, prev + y * SW, SW * 4)) continue;
      memcpy(prev + y * SW, row, SW * 4);
      if (plain) memcpy(fb_mem + y * fb_pitch, row, SW * 4);
      else {
        for (int x = 0; x < SW; x++) out[x] = (lr[(row[x] >> 16) & 255] << 16) | (lg[(row[x] >> 8) & 255] << 8) | lb[row[x] & 255];
        memcpy(fb_mem + y * fb_pitch, out, SW * 4);
      }
      if (y0 < 0) y0 = y;
      y1 = y + 1;
    }
    if (y0 >= 0 && using_drm_native) {
      struct drm_clip_rect r = {0, y0, SW, y1};
      struct drm_mode_fb_dirty_cmd dc = {.fb_id = fb_id, .num_clips = 1, .clips_ptr = (uintptr_t)&r};
      ioctl(drm_fd, DRM_IOCTL_MODE_DIRTYFB, &dc);
    }
    return;
  }

  /* Scaled HDMI / fbdev path for native Raspberry Pi 3 A+ */
  static int first_scaled = 1;
  static int sy_lut[2048], sx_lut[2048];
  if (first_scaled) {
    first_scaled = 0;
    for (int x = 0; x < vp_w && x < 2048; x++) sx_lut[x] = x * SW / vp_w;
    for (int y = 0; y < vp_h && y < 2048; y++) sy_lut[y] = y * SH / vp_h;
  }
  int dirty = 0;
  for (int y = 0; y < vp_h && y < 2048; y++) {
    int sy = sy_lut[y];
    u32 *row = s->px + sy * SW;
    if (!force && !memcmp(row, prev + sy * SW, SW * 4)) continue;
    dirty = 1;
    if (fb_bpp == 32) {
      u32 *dst = (u32 *)(fb_mem + (vp_y + y) * fb_pitch) + vp_x;
      if (plain) {
        for (int x = 0; x < vp_w && x < 2048; x++) dst[x] = row[sx_lut[x]];
      } else {
        for (int x = 0; x < vp_w && x < 2048; x++) {
          u32 c = row[sx_lut[x]];
          dst[x] = (lr[(c >> 16) & 255] << 16) | (lg[(c >> 8) & 255] << 8) | lb[c & 255];
        }
      }
    } else if (fb_bpp == 16) {
      uint16_t *dst = (uint16_t *)(fb_mem + (vp_y + y) * fb_pitch) + vp_x;
      for (int x = 0; x < vp_w && x < 2048; x++) {
        u32 c = row[sx_lut[x]];
        int r = lr[(c >> 16) & 255], g = lg[(c >> 8) & 255], b = lb[c & 255];
        dst[x] = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
      }
    }
  }
  if (dirty) {
    memcpy(prev, s->px, SW * SH * 4);
    if (using_drm_native) {
      struct drm_clip_rect r = {vp_x, vp_y, vp_x + vp_w, vp_y + vp_h};
      struct drm_mode_fb_dirty_cmd dc = {.fb_id = fb_id, .num_clips = 1, .clips_ptr = (uintptr_t)&r};
      ioctl(drm_fd, DRM_IOCTL_MODE_DIRTYFB, &dc);
    }
  }
}

/* ───────────── persistence (with v1 -> v2 auto-migration) ───────────── */
static const char *pick_data_path(int for_write) {
  static char env_buf[256];
  const char *env = getenv("PEBBLE_DATA");
  if (env && env[0]) { snprintf(env_buf, sizeof env_buf, "%s", env); return env_buf; }
  if (access("/dev/vda", for_write ? W_OK : R_OK) == 0) return "/dev/vda";
  const char *cands[] = {
    "/var/lib/pebbleos/data.img",
    "/boot/firmware/pebble_data.img",
    "/boot/pebble_data.img",
    "data.img",
    NULL
  };
  for (int i = 0; cands[i]; i++) {
    if (!for_write && access(cands[i], R_OK) == 0) return cands[i];
    if (for_write && access(cands[i], W_OK) == 0) return cands[i];
  }
  if (for_write) {
    mkdir("/var/lib/pebbleos", 0755);
    return "/var/lib/pebbleos/data.img";
  }
  return NULL;
}

static void init_default_bookmarks(void) {
  static const char *BT[5] = {"Pebble Home", "OS Manual", "Network Info", "About v2.0", "Example.com"};
  static const char *BU[5] = {"pebble://home", "pebble://docs", "pebble://network", "pebble://about", "http://example.com"};
  memset(st.bookmarks, 0, sizeof st.bookmarks);
  for (int i = 0; i < 5; i++) {
    snprintf(st.bookmarks[i].title, sizeof st.bookmarks[i].title, "%s", BT[i]);
    snprintf(st.bookmarks[i].url, sizeof st.bookmarks[i].url, "%s", BU[i]);
    st.bookmarks[i].used = 1;
  }
}

static void init_default_tasks(void) {
  static const char *TT[4] = {
    "Try the Customize menu",
    "Open the Web Browser",
    "Explore the Terminal app",
    "Set up Wi-Fi on Raspberry Pi 3 A+"
  };
  memset(st.tasks, 0, sizeof st.tasks);
  for (int i = 0; i < 4; i++) {
    snprintf(st.tasks[i].text, sizeof st.tasks[i].text, "%s", TT[i]);
    st.tasks[i].done = 0;
    st.tasks[i].used = 1;
  }
}

static void apply_custom_defaults(void) {
  st.accent = 0;
  st.icon_shape = 0;
  st.corner_mode = 0;
  st.glass_blur = 1;
  st.lock_style = 0;
  st.home_greeting = 1;
  st.show_seconds = 0;
  st.show_battery_pct = 1;
  st.show_date_bar = 0;
  st.cursor_style = 2;
  st.wall_dim = 1;
}

static double save_at;
void save_later(void) { save_at = now + .4; }
static void save_now(void) {
  save_at = 0;
  const char *p = pick_data_path(1);
  if (!p) return;
  int fd = open(p, O_WRONLY | O_CREAT, 0644);
  if (fd < 0) fd = open("data.img", O_WRONLY | O_CREAT, 0644);
  if (fd < 0) return;
  data_path_used = p;
  if (write(fd, &st, sizeof st) != (ssize_t)sizeof st) printf("pebble: save failed\n");
  fsync(fd); close(fd);
}

static void load_state(void) {
  const char *p = pick_data_path(0);
  int ok = 0, migrated = 0;
  if (p) {
    int fd = open(p, O_RDONLY);
    if (fd >= 0) {
      data_path_used = p;
      u32 magic = 0;
      if (read(fd, &magic, sizeof magic) == (ssize_t)sizeof magic) {
        lseek(fd, 0, SEEK_SET);
        if (magic == STATE_MAGIC) {
          if (read(fd, &st, sizeof st) == (ssize_t)sizeof st) ok = 1;
        } else if (magic == 0x50424C31u) {
          StateV1 v1;
          if (read(fd, &v1, sizeof v1) == (ssize_t)sizeof v1) {
            memset(&st, 0, sizeof st);
            st.magic = STATE_MAGIC;
            st.dark = v1.dark; st.wallpaper = v1.wallpaper; st.h24 = v1.h24;
            st.reduce_motion = v1.reduce_motion; st.night = v1.night;
            st.dnd = v1.dnd; st.brightness = v1.brightness; st.best = v1.best;
            memcpy(st.notes, v1.notes, sizeof v1.notes);
            apply_custom_defaults();
            init_default_bookmarks();
            init_default_tasks();
            ok = 1; migrated = 1;
          }
        }
      }
      close(fd);
    }
  }
  if (!ok) {
    memset(&st, 0, sizeof st);
    st.magic = STATE_MAGIC; st.brightness = 100;
    apply_custom_defaults();
    static const char *n[2] = {
      "Welcome to PebbleOS 2.0!\nNow with a Customization Studio, Web Browser, File Manager, Terminal, Tasks, System Monitor, Sketch, Snake, Unit Converter, and native Raspberry Pi 3 A+ support.\n\nSwipe down from the top for quick settings. Swipe up from the bottom to go home.",
      "Groceries\nOat milk\nLemons\nSourdough\nCoffee beans"
    };
    for (int i = 0; i < 2; i++) { strcpy(st.notes[i].text, n[i]); st.notes[i].used = 1; st.notes[i].stamp = time(NULL) - i * 60; }
    init_default_bookmarks();
    init_default_tasks();
  }
  if (st.brightness < 20 || st.brightness > 100) st.brightness = 100;
  if (st.wallpaper < 0 || st.wallpaper >= NPHOTO) st.wallpaper = 0;
  if (st.accent < 0 || st.accent >= NACCENT) st.accent = 0;
  if (st.icon_shape < 0 || st.icon_shape > 3) st.icon_shape = 0;
  if (st.corner_mode < 0 || st.corner_mode > 2) st.corner_mode = 0;
  if (st.lock_style < 0 || st.lock_style > 2) st.lock_style = 0;
  if (st.wall_dim < 0 || st.wall_dim > 2) st.wall_dim = 1;
  if (st.cursor_style < 0 || st.cursor_style > 2) st.cursor_style = 0;
  for (int i = 0; i < MAXNOTES; i++) st.notes[i].text[NOTELEN - 1] = 0;
  for (int i = 0; i < MAXTASKS; i++) st.tasks[i].text[TASKLEN - 1] = 0;
  for (int i = 0; i < MAXBM; i++) { st.bookmarks[i].title[31] = 0; st.bookmarks[i].url[URLLEN - 1] = 0; }
  if (migrated) save_now();
}

void reset_defaults(void) {
  st.dark = 0; st.wallpaper = 0; st.h24 = 0; st.reduce_motion = 0;
  st.night = 0; st.dnd = 0; st.brightness = 100;
  apply_custom_defaults();
  set_wallpaper(0);
  rebuild_icons();
  save_later();
  toast("Defaults restored");
}

struct tm local_now(void) {
  time_t t = time(NULL);
  struct tm r;
  if (is_pid1) gmtime_r(&t, &r); /* QEMU RTC is set to local time */
  else localtime_r(&t, &r);
  return r;
}
static double mono(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
void shutdown_os(void) {
  save_now(); sync();
  if (is_pid1) reboot(RB_POWER_OFF);
  else { printf("pebble: exiting cleanly\n"); exit(0); }
}

/* ───────────── hardware / network helpers ───────────── */
int net_is_online(char *iface_out, int iface_len, char *ip_out, int ip_len) {
  if (iface_out && iface_len > 0) iface_out[0] = 0;
  if (ip_out && ip_len > 0) ip_out[0] = 0;
  DIR *d = opendir("/sys/class/net");
  if (!d) return 0;
  struct dirent *de;
  int sock = socket(AF_INET, SOCK_DGRAM, 0);
  int online = 0;
  while ((de = readdir(d)) != NULL) {
    if (de->d_name[0] == '.' || !strcmp(de->d_name, "lo")) continue;
    char op_path[128], st_buf[32] = {0};
    snprintf(op_path, sizeof op_path, "/sys/class/net/%s/operstate", de->d_name);
    FILE *f = fopen(op_path, "r");
    if (f) { if (!fgets(st_buf, sizeof st_buf, f)) st_buf[0] = 0; fclose(f); }
    int is_up = strncmp(st_buf, "up", 2) == 0;
    if (sock >= 0 && is_up) {
      struct ifreq ifr;
      memset(&ifr, 0, sizeof ifr);
      snprintf(ifr.ifr_name, sizeof ifr.ifr_name, "%s", de->d_name);
      if (ioctl(sock, SIOCGIFADDR, &ifr) == 0) {
        struct sockaddr_in *sin = (struct sockaddr_in *)&ifr.ifr_addr;
        const char *ip = inet_ntoa(sin->sin_addr);
        if (ip && ip[0]) {
          if (iface_out && iface_len > 0) snprintf(iface_out, iface_len, "%s", de->d_name);
          if (ip_out && ip_len > 0) snprintf(ip_out, ip_len, "%s", ip);
          online = 1;
          break;
        }
      }
    }
  }
  if (sock >= 0) close(sock);
  closedir(d);
  return online;
}

float read_cpu_temp(void) {
  FILE *f = fopen("/sys/class/thermal/thermal_zone0/temp", "r");
  if (!f) return -1.0f;
  long milli = 0;
  int ok = fscanf(f, "%ld", &milli) == 1;
  fclose(f);
  if (!ok || milli <= 0) return -1.0f;
  return milli / 1000.0f;
}

int ui_rad(int base) {
  if (st.corner_mode == 1) return base + 8;
  if (st.corner_mode == 2) return base > 12 ? 8 : base / 2;
  return base;
}

/* ───────────── UI layer ───────────── */
typedef struct { int id, x, y, w, h; } Hit;
#define MAXHIT 256
static Hit hits[MAXHIT];
static int nhits, again;
static int down, mx = 240, my = 480, px0, py0, moved;
static float *scroll_pos, scroll_vel;
static int scroll_max;
static int interactive;
int get_pointer(int *x, int *y, int *is_down) {
  if (x) *x = mx;
  if (y) *y = my;
  if (is_down) *is_down = down;
  return 1;
}
void animate(void) { again = 1; }
int hit(Surf *s, int id, int x, int y, int w, int h) {
  (void)s;
  if (!interactive) return 0;
  int y1 = y + h;
  if (y < s->cy0) y = s->cy0;
  if (y1 > s->cy1) y1 = s->cy1;
  if (y1 <= y) return 0;
  if (nhits < MAXHIT) hits[nhits++] = (Hit){id, x, y, w, y1 - y};
  return down && !moved && inside(px0, py0, x, y, w, y1 - y) && inside(mx, my, x, y, w, y1 - y);
}
static int hit_at(int x, int y) {
  for (int i = nhits - 1; i >= 0; i--) if (inside(x, y, hits[i].x, hits[i].y, hits[i].w, hits[i].h)) return hits[i].id;
  return 0;
}
void scroll_area(float *pos, int max) { if (interactive) { scroll_pos = pos; scroll_max = max; } }
float approach(float *v, float target, float speed) {
  if (st.reduce_motion) speed *= 3;
  *v += (target - *v) * (1 - expf(-speed * dt));
  if (fabsf(*v - target) < .002f) *v = target; else again = 1;
  return *v;
}
void toggle_widget(Surf *s, int id, int x, int y, int on, float *a) {
  hit(s, id, x - 8, y - 8, 76, 48);
  approach(a, on, 18);
  rrect(s, x, y, 58, 32, st.corner_mode == 2 ? 6 : 16, mix(th.sep, th.accent, *a));
  circle(s, x + 16 + 26 * *a, y + 16, 13, HEX(0xFFFFFF));
}

/* ───────────── system state ───────────── */
static Surf *screen, *wall, *wall_old, *wall_blur, *home_s, *app_s, *lock_s, *cc_blur, *icons[NAPPS];
static float wall_fade = 1, theme_t;
static int locked = 1, cur_app = -1, app_target, gesture, torch;
static int pin_mode; /* 0=off, 1=unlock prompt, 2=set new PIN */
static char pin_buf[6];
static float pin_shake, pin_wrong_t;
static float app_p, lock_y, lock_target, cc_p, cc_target, toast_t, ig_x, ig_y;
static float open_x, open_y, open_w = 72, open_h = 72;
static char toast_msg[64];
static double toast_until, boot_start;
static int booting = 1, cc_fresh;
static float cc_drag0, vy, last_y;
static double last_move;
enum { G_NONE, G_CONTENT, G_LOCK, G_CC_OPEN, G_CC, G_HOMEBAR, G_BRIGHT };

static void rebuild_wall(void) {
  art_scene(wall, st.wallpaper);
  memcpy(wall_blur->px, wall->px, SW * SH * 4);
  blur(wall_blur, 28);
}
void rebuild_icons(void) {
  for (int i = 0; i < NAPPS; i++) if (icons[i]) icon_draw(icons[i], i);
  again = 1;
}
void set_wallpaper(int i) {
  if (i < 0 || i >= NPHOTO || i == st.wallpaper) return;
  memcpy(wall_old->px, wall->px, SW * SH * 4);
  st.wallpaper = i; rebuild_wall(); wall_fade = 0; save_later(); again = 1;
}
void toast(const char *m) { snprintf(toast_msg, sizeof toast_msg, "%s", m); toast_until = now + 2.2; again = 1; }
void lock_now(void) { locked = 1; lock_target = 0; lock_y = -SH; cc_target = 0; torch = 0; pin_mode = 0; pin_buf[0] = 0; again = 1; }
void pin_start_setup(void) { pin_mode = 2; pin_buf[0] = 0; pin_wrong_t = 0; again = 1; }
void pin_disable(void) { st.pad[0] = 0; st.pad[1] = 0; pin_mode = 0; pin_buf[0] = 0; save_later(); toast("PIN removed"); again = 1; }

static void update_theme(void) {
  approach(&theme_t, st.dark, 10);
  float t = theme_t;
  th.bg = mix(HEX(0xF2F3F8), HEX(0x101218), t);
  th.card = mix(HEX(0xFFFFFF), HEX(0x1C1F28), t);
  th.text = mix(HEX(0x14161D), HEX(0xF3F4F8), t);
  th.sub = mix(HEX(0x6E7385), HEX(0x969BAD), t);
  th.sep = mix(HEX(0xE1E3EC), HEX(0x2E3240), t);
  th.key = mix(HEX(0xFFFFFF), HEX(0x272B36), t);
  th.accent = mix(accent_hex(st.accent, 0), accent_hex(st.accent, 1), t);
  th.dark_board = mix(HEX(0xD9DCE8), HEX(0x252936), t);
}

/* icon layout: 4-icon Dock + 4x3 Home Grid = 16 apps */
static const int DOCK[4] = {APP_BROWSER, APP_NOTES, APP_CUSTOMIZE, APP_SETTINGS};
static const int GRID[12] = {
  APP_CALC, APP_CLOCK, APP_CAL, APP_PHOTOS,
  APP_FILES, APP_TERM, APP_TASKS, APP_SYSMON,
  APP_GAME, APP_SNAKE, APP_SKETCH, APP_CONVERT
};
static void icon_pos(int app, int *x, int *y) {
  for (int i = 0; i < 4; i++) if (DOCK[i] == app) { *x = 42 + i * 108; *y = 818; return; }
  for (int i = 0; i < 12; i++) if (GRID[i] == app) {
    *x = 34 + (i % 4) * 114;
    *y = 326 + (i / 4) * 144;
    return;
  }
  *x = 204; *y = 440;
}
static void icon_item(Surf *s, int app, int label) {
  int x, y; icon_pos(app, &x, &y);
  int held = hit(s, 100 + app, x - 10, y - 6, 92, 106);
  if (cur_app == app && app_p > .02f) return;
  int r = st.icon_shape == 1 ? 12 : st.icon_shape == 2 ? 36 : st.icon_shape == 3 ? 5 : 19;
  shadow(s, x + 2, y + 3, 68, 68, r, 8, 7);
  if (held) blit_scaled(s, icons[app], x + 4, y + 4, 64, 64, 0, 255);
  else blit(s, icons[app], x, y, 255);
  if (label) {
    text_c(s, &F14, x + 37, y + 94, APP_NAME[app], 0xB0000000);
    text_c(s, &F14, x + 36, y + 94, APP_NAME[app], 0x80000000);
    text_c(s, &F14, x + 36, y + 93, APP_NAME[app], HEX(0xFFFFFF));
  }
}
static void glass(Surf *s, int x, int y, int w, int h, int r, u32 tint) {
  if (st.glass_blur) {
    for (int j = 0; j < h; j++) {
      float cy = j < r ? r - j - .5f : j >= h - r ? j - (h - r) + .5f : 0;
      int inset = cy > 0 ? r - (int)(sqrtf((float)r * r - cy * cy) + .5f) : 0;
      if (y + j >= 0 && y + j < SH)
        memcpy(s->px + (y + j) * SW + x + inset, wall_blur->px + (y + j) * SW + x + inset, (w - 2 * inset) * 4);
    }
    rrect(s, x, y, w, h, r, tint);
  } else {
    rrect(s, x, y, w, h, r, alpha(th.card, 0.72f));
  }
}
static void draw_wall(Surf *s) {
  memcpy(s->px, wall->px, SW * SH * 4);
  if (wall_fade < 1) {
    approach(&wall_fade, 1, 6);
    blit(s, wall_old, 0, 0, (int)((1 - wall_fade) * 255));
  }
  u32 dim = st.wall_dim == 0 ? 0x0A000000 : st.wall_dim == 2 ? 0x42000000 : 0x1E000000;
  fill(s, 0, 0, SW, SH, dim);
}
static void draw_home(Surf *s) {
  clip_reset(s);
  draw_wall(s);
  struct tm t = local_now(); char b[64];
  glass(s, 22, 66, 436, 214, ui_rad(32), 0x36FFFFFF);
  if (st.show_seconds) strftime(b, sizeof b, st.h24 ? "%H:%M:%S" : "%I:%M:%S", &t);
  else strftime(b, sizeof b, st.h24 ? "%H:%M" : "%I:%M", &t);
  text(s, st.show_seconds ? &F36 : &F56, 48, st.show_seconds ? 142 : 154, b[0] == '0' && !st.h24 ? b + 1 : b, HEX(0xFFFFFF));
  strftime(b, sizeof b, "%A", &t); text(s, &F28, 48, 214, b, HEX(0xFFFFFF));
  strftime(b, sizeof b, "%e %B", &t); text(s, &F22, 48, 250, b[0] == ' ' ? b + 1 : b, 0xD8FFFFFF);
  if (st.home_greeting) {
    int hr = t.tm_hour;
    text_r(s, &F16, 432, 250, hr < 5 ? "Good night" : hr < 12 ? "Good morning" : hr < 18 ? "Good afternoon" : "Good evening", 0xE6FFFFFF);
  }
  float ctemp = read_cpu_temp();
  if (ctemp > 0) {
    snprintf(b, sizeof b, "Pi CPU %.0f°C", ctemp);
    rrect(s, 326, 92, 108, 30, 15, 0x44000000);
    text_c(s, &F14, 380, 112, b, HEX(0xFFFFFF));
  }
  if (st.show_seconds) animate();
  for (int i = 0; i < 12; i++) icon_item(s, GRID[i], 1);
  glass(s, 18, 796, 444, 116, ui_rad(36), 0x40FFFFFF);
  for (int i = 0; i < 4; i++) icon_item(s, DOCK[i], 0);
}
static void draw_lock(Surf *s) {
  clip_reset(s);
  draw_wall(s);
  fill(s, 0, 0, SW, SH, 0x1E000000);
  struct tm t = local_now(); char b[64], tb[16];
  int x = 240;
  ring(s, x, 92, 8, 3, 1, HEX(0xFFFFFF)); rrect(s, x - 13, 94, 26, 20, 5, HEX(0xFFFFFF));
  strftime(tb, sizeof tb, st.h24 ? "%H:%M" : "%I:%M", &t);
  const char *timestr = tb[0] == '0' && !st.h24 ? tb + 1 : tb;

  if (st.lock_style == 1) {
    /* Minimal */
    text_c(s, &F56, x, 240, timestr, HEX(0xFFFFFF));
    strftime(b, sizeof b, "%a, %e %b", &t);
    text_c(s, &F18, x, 282, b, 0xCCFFFFFF);
  } else if (st.lock_style == 2) {
    /* Bold Left */
    strftime(b, sizeof b, "%A", &t); text(s, &F28, 36, 178, b, 0xE6FFFFFF);
    strftime(b, sizeof b, "%e %B %Y", &t); text(s, &F18, 36, 212, b[0] == ' ' ? b + 1 : b, 0xBBFFFFFF);
    text(s, &F128, 28, 336, timestr, HEX(0xFFFFFF));
  } else {
    /* Classic */
    strftime(b, sizeof b, "%A, %e %B", &t); text_c(s, &F22, x, 176, b, 0xEEFFFFFF);
    text_c(s, &F128, x, 302, timestr, HEX(0xFFFFFF));
  }

  int left = timer_left(), yy = 370;
  if (left >= 0) {
    glass(s, 40, yy, 400, 72, ui_rad(26), 0x40FFFFFF);
    snprintf(b, sizeof b, "Timer  ·  %02d:%02d", left / 60, left % 60);
    text_c(s, &F18, x, yy + 43, b, HEX(0xFFFFFF));
  }
  float bob = (float)sin(now * 2.6) * 5;
  line(s, x - 14, 876 + bob, x, 866 + bob, 3.5f, 0xD0FFFFFF); line(s, x, 866 + bob, x + 14, 876 + bob, 3.5f, 0xD0FFFFFF);
  text_c(s, &F16, x, 908, "Swipe up to unlock", 0xD8FFFFFF);
  again = 1;
}
static void status_bar(Surf *s, u32 c) {
  struct tm t = local_now(); char b[32];
  strftime(b, sizeof b, st.h24 ? "%H:%M" : "%I:%M", &t);
  int tx = text(s, &F16, 24, 27, b[0] == '0' && !st.h24 ? b + 1 : b, c);
  if (st.show_date_bar) {
    strftime(b, sizeof b, "%a %e", &t);
    text(s, &F14, tx + 10, 26, b, alpha(c, 0.85f));
  }
  int sig_x = st.show_battery_pct ? 336 : 384;
  if (st.dnd) { circle(s, sig_x - 18, 21, 7, c); fill(s, sig_x - 22, 20, 8, 2, alpha(c ^ 0xFFFFFF, 1)); }
  /* signal / network bars */
  int online = net_is_online(NULL, 0, NULL, 0);
  for (int i = 0; i < 4; i++)
    rrect(s, sig_x + i * 6, 26 - 3 * i, 4, 4 + 3 * i, 1, online ? c : alpha(c, .45f));
  if (st.show_battery_pct) text_r(s, &F14, 413, 26, "84%", alpha(c, 0.92f));
  rrect(s, 419, 14, 30, 15, 5, alpha(c, .4f)); rrect(s, 421, 16, 22, 11, 3, c); rrect(s, 450, 18, 3, 7, 1, alpha(c, .4f));
  int left = timer_left();
  if (left >= 0) {
    snprintf(b, sizeof b, "%d:%02d", left / 60, left % 60);
    rrect(s, 202, 9, 76, 25, 12, HEX(0xFF9F2E));
    text_c(s, &F12, 240, 26, b, HEX(0xFFFFFF));
    again = 1;
  }
}

/* ───────────── control center ───────────── */
#define CC_H 660
static void cc_tile(Surf *s, int id, int x, int y, const char *label, const char *sub, int on) {
  int held = hit(s, id, x, y, 208, 80);
  rrect(s, x, y, 208, 80, ui_rad(28), on ? HEX(0xFFFFFF) : held ? 0x55FFFFFF : 0x30FFFFFF);
  circle(s, x + 40, y + 40, 22, on ? th.accent : 0x38FFFFFF);
  u32 w = HEX(0xFFFFFF); int cx = x + 40, cy = y + 40;
  switch (id) {
  case 1: circle(s, cx, cy, 11, w); circle(s, cx + 6, cy - 5, 9, on ? th.accent : HEX(0x555A70)); break;
  case 2: circle(s, cx, cy, 6, w); for (int i = 0; i < 8; i++) line(s, cx + cosf(i * .785f) * 10, cy + sinf(i * .785f) * 10, cx + cosf(i * .785f) * 13, cy + sinf(i * .785f) * 13, 2.5f, w); break;
  case 3: circle(s, cx, cy, 10, w); circle(s, cx - 4, cy - 3, 3, th.accent); circle(s, cx + 4, cy - 2, 3, HEX(0xF43F5E)); break;
  case 4: { float p[] = {cx-9,cy-13, cx+9,cy-13, cx+5,cy-4, cx+5,cy+13, cx-5,cy+13, cx-5,cy-4}; poly(s, p, 6, w); } break;
  case 5: rrect(s, cx - 9, cy - 3, 18, 14, 4, w); ring(s, cx, cy - 4, 6, 3, 1, w); break;
  case 6: line(s, cx - 9, cy - 6, cx - 1, cy, 3, w); line(s, cx - 1, cy, cx - 9, cy + 6, 3, w); line(s, cx + 2, cy + 6, cx + 10, cy + 6, 3, w); break;
  }
  text(s, &F16, x + 72, y + 38, label, on ? HEX(0x14161D) : w);
  text(s, &F14, x + 72, y + 58, sub, on ? HEX(0x6E7385) : 0xC0FFFFFF);
}
static void draw_cc(Surf *s) {
  float p = cc_p;
  blit(s, cc_blur, 0, 0, (int)(clampf(p * 1.6f, 0, 1) * 255));
  fill(s, 0, 0, SW, SH, alpha(HEX(0x10131F), .48f * p));
  int o = (int)((p - 1) * CC_H); struct tm t = local_now(); char b[64];
  u32 w = HEX(0xFFFFFF);
  status_bar(s, w);
  strftime(b, sizeof b, st.h24 ? "%H:%M" : "%I:%M", &t); text(s, &F56, 24, o + 124, b[0] == '0' && !st.h24 ? b + 1 : b, w);
  strftime(b, sizeof b, "%a, %e %b", &t); text_r(s, &F18, 456, o + 122, b, 0xD0FFFFFF);
  cc_tile(s, 1, 24, o + 156, "Dark mode", st.dark ? "On" : "Off", st.dark);
  cc_tile(s, 2, 248, o + 156, "Night light", st.night ? "On" : "Off", st.night);
  cc_tile(s, 3, 24, o + 252, "Customize", accent_name(st.accent), 0);
  cc_tile(s, 4, 248, o + 252, "Torch", torch ? "On" : "Off", torch);
  cc_tile(s, 5, 24, o + 348, "Lock", "Tap", 0);
  cc_tile(s, 6, 248, o + 348, "Terminal", "Shell", 0);
  hit(s, 7, 24, o + 448, 432, 72);
  rrect(s, 24, o + 448, 432, 72, ui_rad(28), 0x30FFFFFF);
  int fw = 72 + (st.brightness - 20) * 360 / 80;
  rrect(s, 24, o + 448, fw, 72, ui_rad(28), w);
  circle(s, 60, o + 484, 7, HEX(0x555A70));
  for (int i = 0; i < 8; i++) line(s, 60 + cosf(i * .785f) * 11, o + 484 + sinf(i * .785f) * 11, 60 + cosf(i * .785f) * 14, o + 484 + sinf(i * .785f) * 14, 2.5f, HEX(0x555A70));
  int left = timer_left();
  char iface[32], ip[32];
  int online = net_is_online(iface, sizeof iface, ip, sizeof ip);
  rrect(s, 24, o + 544, 432, 76, ui_rad(28), 0x30FFFFFF);
  if (left >= 0) { snprintf(b, sizeof b, "Timer running  ·  %02d:%02d left", left / 60, left % 60); text_c(s, &F16, 240, o + 588, b, w); }
  else if (online) { snprintf(b, sizeof b, "Online (%s)  ·  %s", iface, ip); text_c(s, &F14, 240, o + 588, b, w); }
  else text_c(s, &F14, 240, o + 588, "Offline  ·  PebbleOS 2.0 Ready", 0xB8FFFFFF);
  rrect(s, 210, o + 640, 60, 5, 2, 0xA0FFFFFF);
}
static void set_brightness(int x) {
  int v = 20 + (x - 96) * 80 / 360;
  st.brightness = v < 20 ? 20 : v > 100 ? 100 : v; save_later(); again = 1;
}
static void cc_action(int id) {
  if (id == 1) st.dark ^= 1;
  else if (id == 2) st.night ^= 1;
  else if (id == 3) { cc_target = 0; if (locked) toast("Unlock first"); else open_app(APP_CUSTOMIZE); }
  else if (id == 4) { torch ^= 1; if (torch) cc_target = 0; }
  else if (id == 5) { lock_now(); cc_p = 0; }
  else if (id == 6) { cc_target = 0; if (locked) toast("Unlock first"); else open_app(APP_TERM); }
  if (id == 1 || id == 2) save_later();
}

/* ───────────── app switching ───────────── */
void open_app(int app) {
  if (app < 0 || app >= NAPPS) return;
  int x, y; icon_pos(app, &x, &y);
  open_x = x; open_y = y; open_w = open_h = 72;
  if (cur_app != app) { app_p = 0; app_opened(app); }
  cur_app = app; app_target = 1; ig_x = ig_y = 0; scroll_vel = 0; again = 1;
}
void open_browser_url(const char *url) {
  open_app(APP_BROWSER);
  browser_navigate(url);
}
static void go_home(void) { app_target = 0; torch = 0; again = 1; }
static float ease(float t) { return t * t * (3 - 2 * t); }

static void pin_digit(int d) {
  int l = strlen(pin_buf);
  if (d == -1) { if (l > 0) pin_buf[l - 1] = 0; again = 1; return; }
  if (d == -2) { pin_mode = 0; pin_buf[0] = 0; lock_target = 0; again = 1; return; }
  if (l >= 4) return;
  pin_buf[l] = (char)('0' + d);
  pin_buf[l + 1] = 0;
  again = 1;
  if (l + 1 == 4) {
    int code = atoi(pin_buf);
    if (pin_mode == 2) {
      st.pad[0] = 1;
      st.pad[1] = code;
      pin_mode = 0;
      pin_buf[0] = 0;
      save_later();
      toast("Lock PIN saved");
    } else if (pin_mode == 1) {
      if (code == st.pad[1]) {
        pin_mode = 0;
        pin_buf[0] = 0;
        lock_target = -SH;
      } else {
        pin_buf[0] = 0;
        pin_shake = 1.0f;
        pin_wrong_t = 1.2f;
      }
    }
  }
}

static void draw_pin_overlay(Surf *s) {
  blit(s, wall_blur, 0, 0, 235);
  fill(s, 0, 0, SW, SH, 0x70000000);
  int ox = 0;
  if (pin_shake > 0.01f) {
    ox = (int)(sinf(pin_shake * 28.0f) * 14.0f * pin_shake);
    pin_shake -= dt * 3.0f;
    if (pin_shake < 0) pin_shake = 0;
    animate();
  }
  if (pin_wrong_t > 0) {
    pin_wrong_t -= dt;
    animate();
  }
  const char *ttl = pin_mode == 2 ? "Choose 4-Digit PIN" : (pin_wrong_t > 0 ? "Wrong PIN — Try Again" : "Enter Passcode");
  text_c(s, &F22, 240 + ox, 180, ttl, pin_wrong_t > 0 ? HEX(0xFF7B72) : HEX(0xFFFFFF));

  /* 4 dot indicators */
  int len = strlen(pin_buf);
  for (int i = 0; i < 4; i++) {
    int cx = 186 + i * 36 + ox, cy = 236;
    if (i < len) circle(s, cx, cy, 9, HEX(0xFFFFFF));
    else ring(s, cx, cy, 9, 2.2f, 1, 0xAAFFFFFF);
  }

  /* Keypad 1..9, Cancel, 0, Backspace */
  static const char *KL[12] = {"1","2","3","4","5","6","7","8","9","✕","0","⌫"};
  static const int KV[12]   = { 1,  2,  3,  4,  5,  6,  7,  8,  9,  -2,  0,  -1};
  for (int i = 0; i < 12; i++) {
    int cx = 114 + (i % 3) * 126, cy = 360 + (i / 3) * 114;
    int held = hit(s, 750 + i, cx - 44, cy - 44, 88, 88);
    if (KV[i] >= 0) circle(s, cx, cy, 42, held ? 0x88FFFFFF : 0x36FFFFFF);
    else circle(s, cx, cy, 42, held ? 0x55FFFFFF : 0x18FFFFFF);
    text_c(s, KV[i] >= 0 ? &F36 : &F22, cx, cy + (KV[i] >= 0 ? 12 : 8), KL[i], HEX(0xFFFFFF));
  }
  text_c(s, &F14, 240, 820, pin_mode == 2 ? "Saved automatically to storage" : "Type digits or tap keypad", 0xB8FFFFFF);
}

static void draw_cursor(Surf *s) {
  /* Never draw a fake cursor over QEMU's real host mouse cursor;
   * only draw when a bare-metal USB relative mouse (e.g. Raspberry Pi) is used. */
  if (!rel_mouse_seen || is_pid1 || torch) return;
  int x = mx, y = my;
  if (st.cursor_style == 1) {
    ring(s, x, y, 10, 2.4f, 1, HEX(0x000000));
    ring(s, x, y, 9, 1.8f, 1, HEX(0xFFFFFF));
  } else if (st.cursor_style == 2) {
    float p[] = {x, y, x, y + 19, x + 5, y + 14, x + 13, y + 14};
    poly(s, p, 4, HEX(0x111318));
    float p2[] = {x + 1, y + 2, x + 1, y + 16, x + 5, y + 12, x + 11, y + 12};
    poly(s, p2, 4, HEX(0xFFFFFF));
  } else {
    circle(s, x, y, 7, 0x70000000);
    circle(s, x, y, 5.5f, alpha(HEX(0xFFFFFF), 0.92f));
    circle(s, x, y, 2.5f, th.accent);
  }
}

static void render(void) {
  Surf *s = screen;
  clip_reset(s);
  update_theme();
  nhits = 0; scroll_pos = NULL; interactive = 0;

  if (booting) {
    float t = (float)(now - boot_start), dur = 2.8f;
    fill(s, 0, 0, SW, SH, HEX(0xF7F8FC));
    float in = ease(clampf(t / .8f, 0, 1));
    static const u32 pc[3] = {0xFF4C6FFF, 0xFF8B6CFF, 0xFFFF8A65};
    for (int i = 0; i < 3; i++) {
      float a = i * 2.0944f + (1 - ease(clampf(t / 1.9f, 0, 1))) * 7, d = lerpf(110, 28, ease(clampf(t / 1.8f, 0, 1)));
      circle(s, 240 + cosf(a) * d, 400 + sinf(a) * d, (28 + 3 * sinf(t * 4 + i)) * in, alpha(pc[i], .9f));
    }
    float a2 = ease(clampf((t - 1.0f) / .8f, 0, 1));
    text_c(s, &F36, 240, 540 + (int)((1 - a2) * 16), "PebbleOS", alpha(HEX(0x1A1D29), a2));
    text_c(s, &F14, 240, 568, "Version 2.0", alpha(HEX(0x6E7385), a2));
    rrect(s, 170, 820, 140, 5, 2.5f, HEX(0xE1E4F0));
    rrect(s, 170, 820, 140 * ease(clampf(t / (dur - .35f), 0, 1)) + 5, 5, 2.5f, th.accent);
    if (t > dur - .35f) {
      draw_lock(lock_s);
      blit(s, lock_s, 0, 0, (int)(clampf((t - (dur - .35f)) / .35f, 0, 1) * 255));
    }
    if (t >= dur) booting = 0;
    again = 1;
    return;
  }

  if (gesture != G_LOCK) approach(&lock_y, lock_target, 13);
  if (locked && lock_target <= -SH && lock_y < -SH + 4) locked = 0;
  if (gesture != G_CC && gesture != G_CC_OPEN) approach(&cc_p, cc_target, 15);
  if (gesture != G_HOMEBAR) { approach(&app_p, app_target, 13); approach(&ig_x, 0, 14); approach(&ig_y, 0, 14); }
  if (!app_target && app_p == 0) cur_app = -1;
  int lock_visible = lock_y > -SH + 1 && (locked || lock_target == 0);
  u32 status_col = HEX(0xFFFFFF);

  if (!lock_visible || lock_y < -1) {
    float p = cur_app >= 0 ? app_p : 0;
    if (p < 1 || ig_y != 0) {
      interactive = !locked && cur_app < 0 && cc_p == 0;
      draw_home(home_s);
      interactive = 0;
      if (p > 0) {
        float z = 1 - .08f * p;
        fill(s, 0, 0, SW, SH, HEX(0x0B0D14));
        blit_scaled(s, home_s, SW * (1 - z) / 2, SH * (1 - z) / 2, SW * z, SH * z, 40 * p, 255 - (int)(70 * p));
      } else memcpy(s->px, home_s->px, SW * SH * 4);
    }
    if (cur_app >= 0 && p > 0) {
      interactive = !locked && app_target && p > .9f && cc_p == 0 && gesture != G_HOMEBAR;
      if (p >= 1 && ig_y == 0) { app_draw(cur_app, s); }
      else {
        app_draw(cur_app, app_s);
        float e = p, w = lerpf(open_w, SW, e), h = lerpf(open_h, SH, e);
        float x = lerpf(open_x, 0, e), y = lerpf(open_y, 0, e);
        float k = clampf(ig_y / 500, 0, 1), z = 1 - .45f * k;
        x += w * (1 - z) / 2 + ig_x * .6f * k; y += h * (1 - z) / 2 - ig_y * .25f; w *= z; h *= z;
        float r = lerpf(22, 44, clampf(k * 4, 0, 1)); if (p < 1) r = lerpf(20, 40, p);
        blit_scaled(s, app_s, x, y, w, h, r, (int)(clampf(p * 2.2f, 0, 1) * 255));
        if (p < .5f) blit_scaled(s, icons[cur_app], x, y, w, h, w * .26f, (int)((1 - p * 2) * 255));
      }
      interactive = 0;
      if (p > .6f && ig_y < 20) status_col = (cur_app == APP_PHOTOS && view_is_open()) || cur_app == APP_TERM ? HEX(0xFFFFFF) : th.text;
    }
  }
  if (lock_visible) {
    interactive = 0;
    if (lock_y >= -1) draw_lock(s);
    else {
      draw_lock(lock_s);
      int off = (int)lock_y;
      for (int y = 0; y < SH + off; y++) memcpy(s->px + y * SW, lock_s->px + (y - off) * SW, SW * 4);
      if (SH + off > 0 && SH + off < SH) for (int i = 0; i < 12; i++) fill(s, 0, SH + off + i, SW, 1, (u32)(48 - i * 4) << 24);
    }
    if (lock_y > -200) status_col = HEX(0xFFFFFF);
  }
  if (cc_p < 1) status_bar(s, alpha(status_col, 1 - cc_p));
  if (cc_p > 0) {
    if (cc_fresh) { memcpy(cc_blur->px, s->px, SW * SH * 4); blur(cc_blur, 32); cc_fresh = 0; }
    interactive = cc_target == 1;
    draw_cc(s);
    interactive = 0;
  }
  if (torch) {
    fill(s, 0, 0, SW, SH, HEX(0xFFFFFF));
    text_c(s, &F18, 240, 880, "Click anywhere to turn off the torch", HEX(0x8A8F9F));
  }
  if (!torch) {
    u32 c = lock_visible || cur_app < 0 || cc_p > .5f || cur_app == APP_TERM ? 0xD0FFFFFF : alpha(th.text, .55f);
    rrect(s, 170, SH - 14, 140, 6, 3, c);
  }
  if (toast_until > now || toast_t > 0) {
    approach(&toast_t, toast_until > now, 14);
    int w = text_w(&F16, toast_msg) + 48, y = 40 + (int)(toast_t * 22);
    rrect(s, 240 - w / 2, y, w, 46, 23, alpha(HEX(0x20232E), .94f * toast_t));
    text_c(s, &F16, 240, y + 29, toast_msg, alpha(HEX(0xFFFFFF), toast_t));
    again = 1;
  }
  if (timer_ringing) {
    float pulse = (float)fabs(sin(now * 4));
    fill(s, 0, 0, SW, SH, 0x80000000);
    rrect(s, 40, 320, 400, 300, ui_rad(36), th.card);
    ring(s, 240, 402, 34 + pulse * 6, 6, 1, HEX(0xFF9F2E));
    line(s, 240, 402, 240, 383, 5, th.text); line(s, 240, 402, 254, 410, 5, th.text);
    text_c(s, &F28, 240, 496, "Time's up", th.text);
    rrect(s, 90, 532, 300, 60, ui_rad(30), th.accent); text_c(s, &F18, 240, 569, "Dismiss", HEX(0xFFFFFF));
    again = 1;
  }
  if (pin_mode) {
    interactive = 1;
    draw_pin_overlay(s);
    interactive = 0;
  }
  draw_cursor(s);
}

/* ───────────── input ───────────── */
static void cc_begin(int g) { if (cc_p == 0) cc_fresh = 1; gesture = g; cc_drag0 = cc_p; }
static void press(void) {
  down = 1; moved = 0; px0 = mx; py0 = my; vy = 0; last_y = my; last_move = now; again = 1;
  gesture = G_NONE;
  if (booting) return;
  if (timer_ringing || torch || pin_mode) return;
  if (cc_target == 1 || cc_p > .5f) {
    if (hit_at(mx, my) == 7) { gesture = G_BRIGHT; set_brightness(mx); }
    else cc_begin(G_CC);
  } else if (my < STATUS_H + 6) cc_begin(G_CC_OPEN);
  else if (locked) gesture = G_LOCK;
  else if (my >= SH - NAV_H && cur_app >= 0) gesture = G_HOMEBAR;
  else { gesture = G_CONTENT; scroll_vel = 0; }
}
static void motion(void) {
  if (!down) return;
  int dx = mx - px0, dy = my - py0;
  if (!moved && (abs(dx) > 9 || abs(dy) > 9)) moved = 1;
  double t = mono();
  if (t - last_move > .004) { vy = (float)((my - last_y) / (t - last_move)); last_y = my; last_move = t; }
  switch (gesture) {
  case G_LOCK: lock_y = dy < 0 ? dy : 0; break;
  case G_CC_OPEN: cc_p = clampf(dy / 420.f, 0, 1); break;
  case G_CC: if (moved) cc_p = clampf(cc_drag0 + dy / (float)CC_H, 0, 1); break;
  case G_HOMEBAR: ig_x = dx; ig_y = dy < 0 ? -dy : 0; break;
  case G_BRIGHT: set_brightness(mx); break;
  case G_CONTENT:
    if (moved && scroll_pos && scroll_max > 0 && cur_app >= 0 && cur_app != APP_SKETCH) {
      static float start; static float *sp;
      if (sp != scroll_pos || moved == 1) { sp = scroll_pos; start = *sp + dy; moved = 2; }
      *scroll_pos = clampf(start - dy, 0, scroll_max);
    }
    break;
  }
  again = 1;
}
static void release(void) {
  if (!down) return;
  down = 0; again = 1;
  int g = gesture, dx = mx - px0, dy = my - py0;
  gesture = G_NONE;
  if (mono() - last_move > .12) vy = 0;
  if (booting) return;
  if (timer_ringing) { if (inside(mx, my, 90, 532, 300, 60)) timer_dismiss(); return; }
  if (pin_mode) {
    int id = hit_at(mx, my);
    if (id >= 750 && id < 762) {
      static const int KV[12] = {1,2,3,4,5,6,7,8,9,-2,0,-1};
      pin_digit(KV[id - 750]);
    }
    return;
  }
  if (torch) { torch = 0; return; }
  switch (g) {
  case G_LOCK:
    if (dy < -220 || (vy < -700 && dy < -50)) {
      if (st.pad[0]) { pin_mode = 1; pin_buf[0] = 0; lock_target = 0; }
      else lock_target = -SH;
    } else lock_target = 0;
    break;
  case G_CC_OPEN:
    cc_target = (cc_p > .3f || (vy > 600 && dy > 30)) ? 1 : 0;
    break;
  case G_CC:
    if (moved) cc_target = (dy < -90 || vy < -600) ? 0 : 1;
    else { int id = hit_at(mx, my); if (id) cc_action(id); else if (my > CC_H) cc_target = 0; }
    break;
  case G_BRIGHT: break;
  case G_HOMEBAR:
    if (-dy > 70 || (vy < -500 && dy < -20) || !moved) go_home();
    break;
  case G_CONTENT: {
    if (!moved) {
      int id = hit_at(px0, py0);
      if (id && id == hit_at(mx, my)) {
        if (cur_app < 0) { if (id >= 100 && id < 100 + NAPPS) open_app(id - 100); }
        else app_tap(cur_app, id, mx, my);
      }
    } else if (cur_app >= 0) {
      if (!app_swipe(cur_app, dx, dy) && scroll_pos) scroll_vel = -vy;
    }
  } break;
  }
}
static void wheel(int d) {
  if (cc_target == 1) { if (d > 0) cc_target = 0; return; }
  if (scroll_pos && cur_app >= 0 && !locked) { *scroll_pos = clampf(*scroll_pos - d * 70, 0, scroll_max); again = 1; }
}
static int shift_down;
static void key(int code, int value) {
  if (code == KEY_LEFTSHIFT || code == KEY_RIGHTSHIFT) { shift_down = value != 0; return; }
  if (!value || booting) return;
  again = 1;
  static const char lo[] = "\0\0" "1234567890-=\0\0qwertyuiop[]\0\0asdfghjkl;'`\0\\zxcvbnm,./";
  static const char up[] = "\0\0" "!@#$%^&*()_+\0\0QWERTYUIOP{}\0\0ASDFGHJKL:\"~\0|ZXCVBNM<>?";
  int ch = 0;
  if (code < (int)sizeof lo - 1) ch = shift_down ? up[code] : lo[code];
  if (code == KEY_SPACE) ch = ' ';
  static const int kp[] = {KEY_KP0, KEY_KP1, KEY_KP2, KEY_KP3, KEY_KP4, KEY_KP5, KEY_KP6, KEY_KP7, KEY_KP8, KEY_KP9};
  for (int i = 0; i < 10; i++) if (code == kp[i]) ch = '0' + i;
  if (code == KEY_KPPLUS) ch = '+';
  if (code == KEY_KPMINUS) ch = '-';
  if (code == KEY_KPASTERISK) ch = '*';
  if (code == KEY_KPSLASH) ch = '/';
  if (code == KEY_KPDOT) ch = '.';
  if (code == KEY_KPENTER) code = KEY_ENTER;
  if (pin_mode) {
    if (code == KEY_ESC) pin_digit(-2);
    else if (code == KEY_BACKSPACE) pin_digit(-1);
    else if (ch >= '0' && ch <= '9') pin_digit(ch - '0');
    return;
  }
  if (code == KEY_ESC) { if (cc_target) cc_target = 0; else if (cur_app >= 0) go_home(); return; }
  if (locked) {
    if (code == KEY_ENTER || code == KEY_UP) {
      if (st.pad[0]) { pin_mode = 1; pin_buf[0] = 0; lock_target = 0; }
      else lock_target = -SH;
    }
    return;
  }
  if (cur_app >= 0 && app_target) app_key(cur_app, code, ch);
}

/* input devices: tablet, multi-touch touchscreen, USB relative mouse, keyboard */
#define MAXDEV 16
static struct pollfd fds[MAXDEV];
static struct { int xmin, xmax, ymin, ymax, is_mt; } dev[MAXDEV];
static int ndev;
static void scan_inputs(void) {
  for (int i = 0; i < 32 && ndev < MAXDEV; i++) {
    static int opened[32];
    char p[32]; snprintf(p, sizeof p, "/dev/input/event%d", i);
    if (opened[i]) continue;
    int fd = open(p, O_RDONLY | O_NONBLOCK);
    if (fd < 0) continue;
    opened[i] = 1;
    struct input_absinfo a = {0}, b = {0};
    dev[ndev].xmax = dev[ndev].ymax = 32767;
    if (!ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &a) && a.maximum > a.minimum &&
        !ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &b) && b.maximum > b.minimum) {
      dev[ndev].xmin = a.minimum; dev[ndev].xmax = a.maximum;
      dev[ndev].ymin = b.minimum; dev[ndev].ymax = b.maximum;
      dev[ndev].is_mt = 1;
    } else {
      if (!ioctl(fd, EVIOCGABS(ABS_X), &a) && a.maximum > a.minimum) { dev[ndev].xmin = a.minimum; dev[ndev].xmax = a.maximum; }
      if (!ioctl(fd, EVIOCGABS(ABS_Y), &b) && b.maximum > b.minimum) { dev[ndev].ymin = b.minimum; dev[ndev].ymax = b.maximum; }
    }
    fds[ndev].fd = fd; fds[ndev].events = POLLIN; ndev++;
  }
}
static int map_coord_vp(int val, int mn, int mx_v, int phys_max, int vp_off, int vp_len, int out_max) {
  if (mx_v <= mn || vp_len <= 0) return 0;
  int phys = (int)((long long)(val - mn) * (phys_max - 1) / (mx_v - mn));
  int rel = phys - vp_off;
  if (rel < 0) rel = 0;
  if (rel >= vp_len) rel = vp_len - 1;
  return (int)((long long)rel * (out_max - 1) / (vp_len > 1 ? vp_len - 1 : 1));
}
static void read_input(int d) {
  struct input_event e[64]; int n;
  static int pend_down = -1, pend_move, rx, ry;
  while ((n = read(fds[d].fd, e, sizeof e)) > 0) for (int i = 0; i < n / (int)sizeof *e; i++) {
    if (e[i].type == EV_ABS && (e[i].code == ABS_X || e[i].code == ABS_MT_POSITION_X)) {
      rx = map_coord_vp(e[i].value, dev[d].xmin, dev[d].xmax, disp_w, vp_x, vp_w, SW);
      pend_move = 1;
    } else if (e[i].type == EV_ABS && (e[i].code == ABS_Y || e[i].code == ABS_MT_POSITION_Y)) {
      ry = map_coord_vp(e[i].value, dev[d].ymin, dev[d].ymax, disp_h, vp_y, vp_h, SH);
      pend_move = 1;
    } else if (e[i].type == EV_REL && e[i].code == REL_X) {
      rel_mouse_seen = 1;
      rx = mx + e[i].value;
      if (rx < 0) rx = 0;
      if (rx >= SW) rx = SW - 1;
      pend_move = 1;
      again = 1;
    } else if (e[i].type == EV_REL && e[i].code == REL_Y) {
      rel_mouse_seen = 1;
      ry = my + e[i].value;
      if (ry < 0) ry = 0;
      if (ry >= SH) ry = SH - 1;
      pend_move = 1;
      again = 1;
    } else if (e[i].type == EV_REL && e[i].code == REL_WHEEL) {
      wheel(e[i].value);
    } else if (e[i].type == EV_KEY && (e[i].code == BTN_LEFT || e[i].code == BTN_TOUCH)) {
      pend_down = e[i].value;
    } else if (e[i].type == EV_KEY && e[i].code < BTN_MISC) {
      key(e[i].code, e[i].value);
    } else if (e[i].type == EV_SYN) {
      if (pend_move) { mx = rx; my = ry; if (rel_mouse_seen && !is_pid1) again = 1; }
      if (pend_down == 1) { press(); render(); again = 1; }
      else if (pend_move) motion();
      if (pend_down == 0) release();
      pend_down = -1; pend_move = 0;
    }
  }
}

static void on_sig(int sig) { (void)sig; save_now(); exit(0); }

int main(void) {
  is_pid1 = (getpid() == 1);
  if (is_pid1) {
    mkdir("/dev", 0755); mkdir("/proc", 0555); mkdir("/sys", 0555);
    mount("devtmpfs", "/dev", "devtmpfs", 0, 0);
    mount("proc", "/proc", "proc", 0, 0);
    mount("sysfs", "/sys", "sysfs", 0, 0);
    load_module("/lib/virtio_dma_buf.ko");
    load_module("/lib/virtio-gpu.ko");
    load_module("/lib/virtio_input.ko");
  } else {
    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);
  }
  setvbuf(stdout, NULL, _IONBF, 0);
  now = mono(); srand(time(NULL));
  load_state();
  display_init();
  screen = surf_new(SW, SH); wall = surf_new(SW, SH); wall_old = surf_new(SW, SH); wall_blur = surf_new(SW, SH);
  home_s = surf_new(SW, SH); app_s = surf_new(SW, SH); lock_s = surf_new(SW, SH); cc_blur = surf_new(SW, SH);
  theme_t = st.dark; update_theme();
  rebuild_wall();
  for (int i = 0; i < NAPPS; i++) { icons[i] = surf_new(72, 72); icon_draw(icons[i], i); }
  printf("pebble: shell ready (%s, %dx%d, pid1=%d, data=%s)\n", disp_backend, disp_w, disp_h, is_pid1, data_path_used);
  now = boot_start = mono();
  double last = now, last_scan = 0;
  int last_min = -1, last_day = local_now().tm_mday;
  again = 1;
  for (;;) {
    now = mono();
    if (now - last_scan > 1) { scan_inputs(); last_scan = now; }
    double wait = again ? last + 1.0 / 60 - now : .2;
    int ms = wait > 0 ? (int)(wait * 1000) : 0;
    if (poll(fds, ndev, ms) > 0) { now = mono(); for (int i = 0; i < ndev; i++) if (fds[i].revents & POLLIN) read_input(i); }
    now = mono();
    if (again && now - last < 1.0 / 60) continue;
    apps_tick();
    struct tm t = local_now();
    if (t.tm_min != last_min) { last_min = t.tm_min; again = 1; }
    if (t.tm_mday != last_day) { last_day = t.tm_mday; icon_draw(icons[APP_CAL], APP_CAL); }
    if (save_at && now > save_at) save_now();
    if (fabsf(scroll_vel) > 20 && scroll_pos && !down) again = 1;
    if (!again) continue;
    dt = (float)(now - last); if (dt > .05f) dt = .05f;
    last = now;
    again = 0;
    if (!down && fabsf(scroll_vel) > 20 && scroll_pos) {
      *scroll_pos = clampf(*scroll_pos + scroll_vel * dt, 0, scroll_max);
      scroll_vel *= expf(-4 * dt); again = 1;
    }
    render();
    present(screen);
  }
}
