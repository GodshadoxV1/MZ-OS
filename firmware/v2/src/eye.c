/* MZ V2 — the eye: an eye drawn with console characters, orange (left) to violet
 * (right), that opens, looks left and right and blinks. Played when the MZ Tools app
 * starts, when the calculator is switched on (or wakes up) and, closing, when it is
 * switched off from MZ's home screen. It cannot be skipped; when switching on, it
 * then waits, looking around, until OK is pressed. */
#include <string.h>
#include "sti_v2_ui.h"
#if STI_USERLAND
#include "sti_userland.h"
#endif

#define EYE_CX 160
#define EYE_CY 104
#define CELL_W 6
#define CELL_H 9

typedef struct {
  int open;  /* 0..256: how open the lids are */
  int look;  /* -256..256: where the iris looks */
  int frame;
  int typed; /* characters of the line shown */
  int fade;  /* 0..32 */
  const char *line;
  bool prompt; /* "appuie sur OK", blinking */
  int fall;    /* Lycoris: 0..256, its petals falling */
  bool lycoris;
} eye_t;

static void lycoris_scene(void *ctx);

static uint32_t cell_hash(int a, int b, int f) {
  uint32_t h = (uint32_t)a * 73856093u ^ (uint32_t)b * 19349663u ^ (uint32_t)f * 83492791u;
  h ^= h >> 13;
  h *= 0x5bd1e995u;
  return h ^ (h >> 15);
}

/* orange (left) to violet (right), a32 = 0..32 of it */
static color_t eye_grad(int x, int a32) {
  int t = x * 32 / SCREEN_W;
  color_t c = gfx_mix(RGB(255, 122, 24), RGB(150, 50, 235), t < 0 ? 0 : t > 32 ? 32 : t);
  return gfx_mix(RGB(0, 0, 0), c, a32);
}

static void line_and_prompt(const eye_t *e);

static void eye_scene(void *ctx) {
  const eye_t *e = ctx;
  if (e->lycoris) {
    lycoris_scene(ctx);
    return;
  }
  gfx_fill(0, gfx_y0, SCREEN_W, gfx_y1 - gfx_y0, RGB(0, 0, 0));
  static const char ramp_iris[] = "@%#&$";
  static const char ramp_white[] = ".:-'";
  int rx = 132, ry = 62 * e->open / 256;
  int ix = EYE_CX + e->look * 52 / 256, iy = EYE_CY;
  for (int row = 0; row < SCREEN_H / CELL_H; row++) {
    int y = row * CELL_H + CELL_H;
    if (y - CELL_H >= gfx_y1 || y + 2 <= gfx_y0) continue;
    int cy = y - 4, dy = cy - EYE_CY;
    for (int col = 0; col < SCREEN_W / CELL_W; col++) {
      int cx = col * CELL_W + CELL_W / 2, dx = cx - EYE_CX;
      if (dx <= -rx || dx >= rx) continue;
      /* the lids: two arcs, h(u) = ry * (1 - u^2) */
      int lid = ry * (rx * rx - dx * dx) / (rx * rx);
      int ady = dy < 0 ? -dy : dy;
      char ch = 0;
      int a = 0;
      uint32_t h = cell_hash(col, row, e->frame / 4);
      if (ady <= lid + 3 && ady >= lid - 3) {
        ch = dy < 0 ? (dx < 0 ? '/' : '\\') : (dx < 0 ? '\\' : '/');
        if (lid < 8 || (dx > -20 && dx < 20)) ch = dy < 0 ? '_' : '-';
        if (ry < 4) ch = '=';
        a = 32;
      } else if (ady < lid - 3) {
        int ex = cx - ix, ey = cy - iy, r2 = ex * ex + ey * ey;
        if (r2 < 13 * 13) {
          if (ex > -9 && ex < -1 && ey > -10 && ey < -2) ch = '*', a = 40; /* a glint */
        } else if (r2 < 36 * 36) {
          ch = ramp_iris[(r2 / 220 + (h & 1)) % 5];
          a = 32 - r2 / 120;
          if (a < 18) a = 18;
        } else {
          ch = ramp_white[h % 4];
          a = 9;
        }
      } else if (dy < 0 && ady < lid + 18 && e->open > 200 && dx > -100 && dx < 100 && col % 3 == 0) {
        ch = dx < -30 ? '\\' : dx > 30 ? '/' : '|'; /* lashes */
        a = 18;
      }
      if (!ch) continue;
      a = a * e->fade / 32;
      color_t c = a > 32 ? gfx_mix(eye_grad(cx, 32), RGB(255, 255, 255), (a - 32) * 4) : eye_grad(cx, a);
      char str[2] = {ch, 0};
      gfx_text_center(&np_font_small, cx, y, str, c, 256);
    }
  }
  line_and_prompt(e);
}

/* the line, typed under the picture, and "appuie sur OK" */
static void line_and_prompt(const eye_t *e) {
  if (e->line && e->typed && gfx_y0 < 214 && gfx_y1 > 200) {
    int len = (int)strlen(e->line), n = e->typed < len ? e->typed : len;
    int x = SCREEN_W / 2 - gfx_text_width(&np_font_small, e->line) / 2;
    for (int i = 0; i <= n; i++) {
      char str[2] = {i < n ? e->line[i] : ((e->frame / 10) & 1 ? '_' : ' '), 0};
      gfx_text(&np_font_small, x, 210, str, eye_grad(x, e->fade), 256);
      x += gfx_text_width(&np_font_small, str);
    }
  }
  if (e->prompt && (e->frame / 18) % 3 != 2 && gfx_y0 < 234 && gfx_y1 > 220)
    gfx_text_center(&np_font_small, SCREEN_W / 2, 230, "[ appuie sur OK ]", gfx_mix(RGB(0, 0, 0), RGB(255, 255, 255), 26 * e->fade / 32), 256);
}

static int ease(int t, int span) { /* 0..256, smooth */
  if (t <= 0) return 0;
  if (t >= span) return 256;
  int u = t * 256 / span;
  return u * u * (768 - 2 * u) / 65536;
}

/* the eye at time t (ms) of `mode`; false once it is over */
static bool eye_at(int mode, int t, eye_t *e) {
  if (mode == MZ_EYE_OFF) {
    /* already open, it looks left then right, then closes slowly */
    e->line = "> shutdown -h now   [ A BIENTOT ]";
    e->fade = t < 400 ? t * 32 / 400 : 32;
    e->open = 256;
    if (t < 400) e->look = 0;
    else if (t < 1100) e->look = -ease(t - 400, 700);
    else if (t < 2000) e->look = -256 + 2 * ease(t - 1100, 900);
    else e->look = 256 - ease(t - 2000, 500);
    if (t >= 2500) e->open = 256 - ease(t - 2500, 1400);
    e->typed = t > 300 ? (t - 300) / 45 : 0;
    if (t > 3900) e->fade = 32 - (t - 3900) * 32 / 500;
    return t < 4400;
  }
  /* opening (MZ Tools app, switching on): open (0-1400), look left (1400-2400),
   * right (2400-3800), back to the centre (3800-4500), blink (4500-5000), the line
   * typed from 4200, fade out (6200-6800) */
  e->line = mode == MZ_EYE_APP ? "> mz_tools --boot   [ ACCES ACCORDE ]"
          : mode == MZ_EYE_WATCH ? "> mz_tools --watch   [ SURVEILLANCE ]" : "> mz_os --boot   [ SYSTEME PRET ]";
  e->open = ease(t, 1400);
  if (t < 1400) e->look = 0;
  else if (t < 2400) e->look = -ease(t - 1400, 1000);
  else if (t < 3800) e->look = -256 + 2 * ease(t - 2400, 1400);
  else if (t < 4500) e->look = 256 - ease(t - 3800, 700);
  else e->look = 0;
  if (t >= 4500 && t < 5000) {
    int b = t - 4500;
    e->open = b < 250 ? 256 - ease(b, 250) : ease(b - 250, 250);
  }
  e->typed = t > 4200 ? (t - 4200) / 40 : 0;
  if (mode == MZ_EYE_ON || mode == MZ_EYE_WATCH) {
    /* switching on: after the opening, it keeps looking around (and blinks now and
     * then) until OK is pressed (mz_eye_play) */
    e->fade = 32;
    if (t >= 5000) {
      int u = (t - 5000) % 6000;
      e->look = u < 1500 ? -ease(u, 1500) : u < 3000 ? -256 + ease(u - 1500, 1500)
              : u < 4500 ? ease(u - 3000, 1500) : 256 - ease(u - 4500, 1500);
      if (u >= 5600) {
        int b = u - 5600;
        e->open = b < 200 ? 256 - ease(b, 200) : ease(b - 200, 200);
      } else {
        e->open = 256;
      }
      e->prompt = mode == MZ_EYE_ON && t >= 6000;
    }
    return true;
  }
  e->fade = t > 6200 ? 32 - (t - 6200) * 32 / 600 : 32;
  return t < 6800;
}

/* ------------------------------------------------------------------ Lycoris
 * A red spider lily of console characters: six petals curling back, long stamens
 * with a dot at their tip, on a green stem. It blooms, sways, and when switching
 * off its petals fall. Red at the heart, to pink and violet at the tips. */
#define LY_CX 160
#define LY_CY 92

static float ly_atan_deg(float y, float x) { /* -180..180 */
  float ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
  if (ax < 1e-6f && ay < 1e-6f) return 0;
  float a = ax < ay ? ax / ay : ay / ax, s = a * a;
  float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
  if (ay > ax) r = 1.57079637f - r;
  if (x < 0) r = 3.14159274f - r;
  if (y < 0) r = -r;
  return r * 57.2957795f;
}
static color_t ly_color(float u, int a32) { /* u: 0 (heart) .. 1 (tips) */
  color_t c = u < 0.5f ? gfx_mix(RGB(255, 40, 60), RGB(255, 70, 150), (int)(u * 64))
                       : gfx_mix(RGB(255, 70, 150), RGB(170, 70, 240), (int)((u - 0.5f) * 64));
  return gfx_mix(RGB(0, 0, 0), c, a32 < 0 ? 0 : a32 > 32 ? 32 : a32);
}

/* one character of a curve, in the console's grid: the line drawn with / \ | - by
 * its direction (dx, dy), or `fill` */
static void ly_plot(float x, float y, float dx, float dy, char fill, color_t c, int *last) {
  int col = (int)(x / CELL_W), row = (int)((y + 4) / CELL_H);
  if (col < 0 || col >= SCREEN_W / CELL_W || row < 1 || row >= SCREEN_H / CELL_H) return;
  int id = row * 64 + col;
  if (id == *last) return;
  *last = id;
  int cy = row * CELL_H + CELL_H;
  if (cy - CELL_H >= gfx_y1 || cy + 2 <= gfx_y0) return;
  char ch = fill;
  if (!ch) {
    float a = ly_atan_deg(dy, dx);
    if (a < 0) a += 180;
    ch = a < 22.5f || a >= 157.5f ? '-' : a < 67.5f ? '\\' : a < 112.5f ? '|' : '/';
  }
  char str[2] = {ch, 0};
  gfx_text_center(&np_font_small, col * CELL_W + CELL_W / 2, cy, str, c, 256);
}

/* A curve from the flower's heart: direction `deg`, length `len`, bending by `bend`
 * (degrees over its length; it turns away from straight), a dot at the tip if `tip` */
static void ly_curve(float deg, float len, float bend, float width, char fill, float u0, float u1, int a32, bool tip,
                     float ox, float oy) {
  if (len < 2) return;
  float x = LY_CX + ox, y = LY_CY + oy;
  int last = -1;
  int n = (int)(len / 3) + 1;
  for (int i = 0; i <= n; i++) {
    float q = (float)i / n, d = (deg + bend * q * q) * 0.0174533f;
    /* cos and sin from the slope (small steps) */
    float c = __builtin_cosf(d), sn = __builtin_sinf(d);
    float step = len / n;
    for (float w = -width; w <= width + 0.01f; w += 3) {
      ly_plot(x - sn * w, y + c * w, c, sn, fill, ly_color(u0 + (u1 - u0) * q, a32 - (int)(q * 6)), &last);
    }
    if (i == n && tip) {
      last = -1;
      ly_plot(x + c * 3, y + sn * 3, 0, 0, 'o', gfx_mix(ly_color(u1, 32), RGB(255, 255, 255), 14 * a32 / 32), &last);
    }
    x += c * step;
    y += sn * step;
  }
}

static void lycoris_scene(void *ctx) {
  const eye_t *e = ctx;
  gfx_fill(0, gfx_y0, SCREEN_W, gfx_y1 - gfx_y0, RGB(0, 0, 0));
  float bloom = e->open / 256.f, sway = e->look / 256.f * 5.f;
  float pb = bloom < 0.6f ? bloom / 0.6f : 1, sb = bloom < 0.35f ? 0 : (bloom - 0.35f) / 0.65f;
  int fade = e->fade;
  /* the stem, slightly bent, and a leaf */
  {
    int last = -1;
    for (int i = 0; i < 46; i++) {
      float q = i / 45.f, x = LY_CX + sway * 0.4f * (1 - q), y = LY_CY + 10 + q * 88; /* (above the line of text) */
      ly_plot(x, y, 0.1f, 1, 0, gfx_mix(RGB(0, 0, 0), RGB(60, 190, 100), 24 * fade / 32), &last);
    }
  }
  /* the stamens: a fan rising from the heart, bending outwards, a dot at their tip */
  for (int k = 0; k < 11 && e->fall < 200; k++) {
    float deg = -168 + k * 15.6f + sway, side = deg < -90 ? -1 : 1;
    float len = (78 + (k * 37) % 26) * sb;
    ly_curve(deg, len, side * 52, 0, 0, 0.45f, 1.f, 30 * fade / 32, sb > 0.9f, 0, 0);
  }
  /* the petals: narrow ribbons going out then curling back (a crown, also below) */
  for (int k = 0; k < 8; k++) {
    if (e->fall && (k * 97) % 256 < e->fall) continue; /* fallen */
    float deg = -180 + k * 25.7f + sway, side = deg < -90 ? -1 : 1;
    if (k >= 7) deg = 90 + sway;
    float len = (34 + (k * 23) % 10) * pb;
    static const char fills[] = "%&#@";
    ly_curve(deg, len, side * 125, 1.5f, fills[k % 4], 0.f, 0.55f, 32 * fade / 32, false, 0, 0);
  }
  /* the heart */
  {
    int last = -1;
    if (bloom > 0.05f) ly_plot(LY_CX, LY_CY, 0, 0, '*', gfx_mix(ly_color(0, 32), RGB(255, 255, 255), 16), &last);
  }
  /* the falling petals: pieces drifting down and fading */
  if (e->fall) {
    for (int i = 0; i < 28; i++) {
      int sx = LY_CX + (int)((i * 73) % 120) - 60, sy = LY_CY + (int)((i * 41) % 50) - 25;
      int t = e->fall * (1 + i % 3) / 2;
      int x = sx + (int)(((i & 1) ? 1 : -1) * (t / 12)), y2 = sy + t * 140 / 256;
      if (y2 < gfx_y0 - 8 || y2 > gfx_y1 + 8 || y2 > 228) continue;
      gfx_text_center(&np_font_small, x, y2, (i % 3) ? "*" : ",", ly_color((float)(i % 5) / 5.f, (32 - t / 12) * fade / 32), 256);
    }
  }
  line_and_prompt(e);
}

/* the Lycoris at time t (ms) of `mode`; false once it is over */
static bool lycoris_at(int mode, int t, eye_t *e) {
  e->lycoris = true;
  int u = t % 5200; /* the sway */
  e->look = u < 2600 ? -256 + 2 * ease(u, 2600) : 256 - 2 * ease(u - 2600, 2600);
  if (mode == MZ_EYE_OFF) {
    e->line = "> shutdown -h now   [ A BIENTOT ]";
    e->open = 256;
    e->fade = t < 400 ? t * 32 / 400 : 32;
    e->fall = t < 700 ? 0 : ease(t - 700, 2600);
    if (t > 2400) e->open = 256 - ease(t - 2400, 1400) / 2;
    e->typed = t > 300 ? (t - 300) / 45 : 0;
    if (t > 3900) e->fade = 32 - (t - 3900) * 32 / 500;
    return t < 4400;
  }
  e->line = mode == MZ_LYCORIS_WATCH ? "> lycoris --watch   [ FLORAISON ]" : "> lycoris --bloom   [ SYSTEME PRET ]";
  e->open = ease(t, 2600);
  e->fall = 0;
  e->fade = 32;
  e->typed = t > 2800 ? (t - 2800) / 40 : 0;
  e->prompt = mode == MZ_EYE_ON && t >= 4400;
  if (mode == MZ_EYE_ON || mode == MZ_LYCORIS_WATCH) return true; /* until OK / Back */
  e->fade = t > 6000 ? 32 - (t - 6000) * 32 / 600 : 32;
  return t < 6600;
}

const char *mz_boot_name(int b) {
  return b == MZ_BOOT_EYE ? "Oeil" : b == MZ_BOOT_LYCORIS ? "Lycoris" : "Desactive";
}

void mz_eye_play(int mode) {
  v2_keys_t k;
  v2_keys_init(&k);
  uint32_t start = np_millis();
  eye_t e;
  memset(&e, 0, sizeof e);
  /* switching on and off: the screen chosen in the Control Center (or none) */
  int style = mode == MZ_EYE_ON || mode == MZ_EYE_OFF ? sti_v2_cfg()->boot : MZ_BOOT_EYE;
  if (style == MZ_BOOT_NONE) return;
  uint32_t leaving = 0; /* switching on: when OK was pressed */
  for (;;) {
    int t = (int)(np_millis() - start);
    uint64_t p = v2_poll(&k);
    if (!(style == MZ_BOOT_LYCORIS ? lycoris_at(mode, t, &e) : eye_at(mode, t, &e))) break;
    if (mode == MZ_EYE_ON) {
      /* OK counts once the opening is over (the prompt is shown); then a short fade */
      if (!leaving && e.prompt && v2_is_ok(p)) leaving = np_millis();
      if (leaving) {
        int f = (int)(np_millis() - leaving);
        if (f >= 500) break;
        e.fade = 32 - f * 32 / 500;
      }
    }
    if (e.fade < 0) e.fade = 0;
    e.frame++;
    ui_frame(eye_scene, &e);
  }
}

/* MZ Tools > Animations > Oeil MZ: the eye, looking around, until Back (or Home:
 * STI_V2_QUIT) */
int mz_eye_watch(bool lycoris) {
  v2_keys_t k;
  v2_keys_init(&k);
  uint32_t start = np_millis();
  eye_t e;
  memset(&e, 0, sizeof e);
  for (;;) {
    uint64_t p = v2_poll(&k);
    if (v2_is_home(p)) return STI_V2_QUIT;
    if (v2_is_back(p)) return STI_V2_BACK;
    int t = (int)(np_millis() - start);
    if (lycoris) lycoris_at(MZ_LYCORIS_WATCH, t, &e);
    else eye_at(MZ_EYE_WATCH, t, &e);
    e.frame++;
    ui_frame(eye_scene, &e);
  }
}

#if STI_USERLAND
/* From the host, outside the shell (switching on and off): the shell's strip buffer
 * is in the external apps RAM, which an Epsilon app may be using, and the userland
 * has no static RAM to spare, so the eye is drawn in strips of 4 rows through a
 * buffer on the stack (2.5 KB). */
#define EYE_STRIP_H 4
void sti_ul_eye(int mode) {
  sti_v2_load(); /* (the choice of the Control Center) */
  color_t strip[SCREEN_W * EYE_STRIP_H];
  color_t *saved = gfx_buf;
  gfx_buf = strip;
  gfx_strip_h = EYE_STRIP_H;
  mz_eye_play(mode);
  gfx_strip_h = STRIP_H;
  gfx_buf = saved;
}
#endif
