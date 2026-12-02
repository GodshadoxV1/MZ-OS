/* MZ V2 — the eye and the rose, played when the MZ Tools app starts, when the
 * calculator is switched on (or wakes up) and when it is switched off from MZ's home
 * screen (Control Center > Demarrage / arret: Oeil, Rose or nothing). They cannot be
 * skipped; when switching on, they then wait, alive, until OK is pressed.
 *
 *   the eye: drawn with console characters, orange (left) to violet (right); it opens,
 *     looks left and right, blinks, and closes when switching off.
 *   the rose: drawn in a grid of characters (on the stack): filled petals shaded from
 *     their middle to their edges (".:;=*%") and outlined along their direction
 *     (/ \ | -), the back petals, a cup of layered petals, a spiral at the heart, the
 *     front petals curling down, sepals, a stem with thorns and two veined leaves.
 *     It opens from a bud (its outer petals spreading, their tips rolling back);
 *     switching off, its petals fall. */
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
  int fall;    /* the rose: 0..256, its petals falling */
  bool lycoris; /* (the rose) */
  int t;        /* ms */
} eye_t;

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
/* ------------------------------------------------------------------ the rose, in 3D */
#define R_CELL_W 5
#define R_CELL_H 8
#define R_COLS (SCREEN_W / R_CELL_W) /* 64 */
#define R_ROWS (SCREEN_H / R_CELL_H) /* 30 */
#define R_TEXT_ROW 25
#define RO_CX 160
#define RO_CY 70

/* a frame of the rose: a character (bit 7: glow) and its colour */
typedef struct {
  char ch[R_ROWS][R_COLS];
  color_t col[R_ROWS][R_COLS];
} rgrid_t;
typedef struct {
  const eye_t *e;
  rgrid_t *g;
} rframe_t;

static color_t rdim(color_t c, int a32) { return gfx_mix(RGB(0, 0, 0), c, a32 < 0 ? 0 : a32 > 32 ? 32 : a32); }

/* ---- the rose, drawn in 2D: filled, shaded petals with their outlines */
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
static char dir_ch(float dx, float dy) {
  float a = ly_atan_deg(dy, dx);
  if (a < 0) a += 180;
  return a < 22.5f || a >= 157.5f ? '-' : a < 67.5f ? '\\' : a < 112.5f ? '|' : '/';
}
static void put2(rgrid_t *g, const eye_t *e, float x, float y, char ch, color_t c, bool glow) {
  int col = (int)(x / R_CELL_W), row = (int)(y / R_CELL_H);
  if (col < 0 || col >= R_COLS || row < 0 || row >= R_TEXT_ROW) return;
  if ((int)(cell_hash(col, row, 7) & 255) > e->open + 40 && !e->fall) return; /* (it appears as it opens) */
  g->ch[row][col] = (char)(ch | (glow ? 0x80 : 0));
  g->col[row][col] = rdim(c, e->fade);
}

static color_t rose_col(float k) { /* 0: deep in the flower .. 1: the light rim */
  return k < 0.5f ? gfx_mix(RGB(110, 0, 20), RGB(230, 20, 52), (int)(k * 64))
                  : gfx_mix(RGB(230, 20, 52), RGB(255, 110, 130), (int)((k - 0.5f) * 64));
}

/* a petal: from (x, y), towards `deg`, `len` long, `wid` wide at its widest (a rounded
 * shape), its tip rolled back by `roll` (0..1); filled with shading, outlined */
#define RS 1.45f /* the flower's scale */
static void petal2(rgrid_t *g, const eye_t *e, float x, float y, float deg, float len, float wid, float roll, float light,
                   bool outline_only) {
  len *= RS, wid *= RS;
  if (len < 2) return;
  float a = deg * 0.0174533f, c = __builtin_cosf(a), s = __builtin_sinf(a);
  int n = (int)(len / 3) + 2;
  float pxl = 0, pyl = 0, pxr = 0, pyr = 0;
  for (int i = 0; i <= n; i++) {
    float u = (float)i / n;
    float w = wid * __builtin_sqrtf(__builtin_sinf(3.1416f * (0.04f + 0.92f * u)));
    float cx = x + c * u * len, cy = y + s * u * len;
    /* the fill, darker towards the edges and the base */
    if (!outline_only)
      for (float o = -w + 2.5f; o < w - 2.4f; o += 2.5f) {
        float k = 1 - (o < 0 ? -o : o) / (w + 0.01f);
        static const char fill[] = ".:;=*%";
        int lvl = (int)((0.25f + 0.75f * k) * (0.4f + 0.6f * u) * light * 5.99f);
        put2(g, e, cx - s * o, cy + c * o, fill[lvl < 0 ? 0 : lvl > 5 ? 5 : lvl], rose_col(0.15f + 0.6f * k * light * (0.5f + 0.5f * u)), false);
      }
    /* the outline, both sides */
    float lx = cx - s * w, ly = cy + c * w, rx = cx + s * w, ry = cy - c * w;
    if (i) {
      color_t oc = rose_col(0.55f + 0.4f * u * light);
      put2(g, e, lx, ly, dir_ch(lx - pxl, ly - pyl), oc, u > 0.7f);
      put2(g, e, rx, ry, dir_ch(rx - pxr, ry - pyr), oc, u > 0.7f);
    }
    pxl = lx, pyl = ly, pxr = rx, pyr = ry;
  }
  /* the rolled tip: an arc across, lighter */
  if (roll > 0.05f) {
    float tx = x + c * len, ty = y + s * len;
    for (int k = -4; k <= 4; k++) {
      float o = k / 4.f * wid * 0.55f;
      put2(g, e, tx - s * o + c * 2 * roll, ty + c * o + s * 2 * roll, (k == -4 || k == 4) ? (k < 0 ? '(' : ')') : '~',
           rose_col(0.85f + 0.15f * roll), true);
    }
  }
}

static void compose_rose(rgrid_t *g, const eye_t *e) {
  float b = e->open / 256.f, sway = 2.5f * __builtin_sinf(e->t / 1300.f);
  float cx = RO_CX + sway, cy = RO_CY;
  /* the stem, its thorns and two leaves */
  {
    float px = cx, py = cy + 34;
    for (int i = 1; i <= 30; i++) {
      float q = i / 30.f, x = cx + 10 * q * q - sway * q, y = cy + 34 + q * 92;
      put2(g, e, x, y, dir_ch(x - px, y - py), gfx_mix(RGB(40, 150, 60), RGB(90, 200, 110), (int)(q * 32)), false);
      if (i == 9 || i == 20) put2(g, e, x + 5, y - 2, '>', RGB(120, 190, 90), false);
      if (i == 14 || i == 26) put2(g, e, x - 5, y - 2, '<', RGB(120, 190, 90), false);
      px = x, py = y;
    }
    for (int l = 0; l < 2; l++) {
      float lx = cx + (l ? 9 : 3), ly = cy + (l ? 92 : 64), dir = l ? -25.f : -155.f, a = dir * 0.0174533f;
      float c = __builtin_cosf(a), s = __builtin_sinf(a);
      for (int i = 0; i <= 12; i++) {
        float u = i / 12.f, w = 11 * __builtin_sinf(3.1416f * u), x0 = lx + c * u * 46, y0 = ly + s * u * 46 + 6 * u * u;
        for (float o = -w; o <= w; o += 2.5f) {
          bool edge = o < -w + 2.5f || o > w - 2.5f;
          char ch = edge ? ((i & 1) ? '^' : '`') : (o > -1.3f && o < 1.3f ? '-' : (o < 0 ? ':' : '.'));
          put2(g, e, x0 - s * o, y0 + c * o, ch, gfx_mix(RGB(30, 120, 50), RGB(110, 210, 120), edge ? 26 : 14), false);
        }
      }
    }
    /* the sepals under the flower */
    for (int k = -2; k <= 2; k++)
      petal2(g, e, cx + k * 4 * RS, cy + 24 * RS, 90 + k * 28, 12 + 4 * b, 3, 0, 0.6f, true);
  }
  /* the petals: the back ones, then the cup, the heart, and the front ones */
  float open = b;
  float out = 0.35f + 0.65f * open;
  static const float back[4] = {-165, -125, -55, -15};
  for (int k = 0; k < 4; k++) {
    if (e->fall && (k * 61) % 256 < e->fall) continue;
    float deg = -90 + (back[k] + 90) * out;
    petal2(g, e, cx + (k < 2 ? -6 : 6) * out * RS, cy + 6 * RS, deg, (30 + 12 * open) * (k == 0 || k == 3 ? 0.95f : 1), 15 + 5 * open, open,
           0.75f, false);
  }
  /* the cup: layered petals around the heart */
  for (int k = 3; k >= 0; k--) {
    float spread = (0.3f + 0.7f * open) * (1 + k * 0.25f);
    for (int side = -1; side <= 1; side += 2) {
      if (e->fall && (k * 37 + side * 11 + 128) % 256 < e->fall) continue;
      petal2(g, e, cx + side * (2 + k * 3) * RS, cy + (10 + k * 2) * RS, -90 + side * (25 + 22 * spread), 22 + k * 5, 9 + k * 2,
             0.4f * open, 0.85f + 0.05f * k, false);
    }
  }
  /* the heart: a spiral of tight petals */
  {
    float px = cx, py = cy - 2;
    for (int i = 1; i <= 60; i++) {
      float th = i * 0.21f, r = (1.5f + th * (1.6f + 0.5f * open)) * RS;
      float x = cx + r * __builtin_cosf(th), y = cy - 2 + r * __builtin_sinf(th) * 0.6f;
      put2(g, e, x, y, dir_ch(x - px, y - py), rose_col(0.2f + 0.6f * (float)i / 60), i > 50);
      px = x, py = y;
    }
  }
  /* the front petals, wide, curling down */
  for (int k = 0; k < 3; k++) {
    if (e->fall && (k * 97 + 50) % 256 < e->fall) continue;
    float deg = 90 + (k - 1) * 38 * out;
    petal2(g, e, cx + (k - 1) * 8 * RS, cy + 4 * RS, deg, (16 + 8 * open) * (k == 1 ? 1.1f : 1), 14 + 4 * open, open, 1, false);
  }
  /* the falling petals */
  for (int i = 0; e->fall && i < 14; i++) {
    uint32_t h = cell_hash(i, 4, 4);
    float t = e->fall * (0.6f + (float)(h % 5) / 8.f);
    float x = cx + (float)((int)(h >> 4) % 110 - 55) + 7 * __builtin_sinf(t / 16.f + i), y = cy - 10 + (float)((int)(h >> 9) % 30) + t * 0.55f;
    if (y > 196) continue;
    petal2(g, e, x, y, (float)(t * 3 + i * 40), 8, 4, 0, 0.9f, false);
  }
  /* sparkles */
  for (int i = 0; i < 20; i++) {
    uint32_t h = cell_hash(i, 99, 3);
    int col = (int)(h % R_COLS), row = (int)((h >> 8) % R_TEXT_ROW);
    if (g->ch[row][col]) continue;
    int phase = (e->frame * (2 + (int)(h >> 20) % 3) + (int)(h >> 12)) % 64, lum = phase < 32 ? phase : 63 - phase;
    if (lum < 12) continue;
    g->ch[row][col] = (char)((lum > 26 ? '*' : lum > 18 ? '+' : '.') | 0x80);
    g->col[row][col] = rdim(gfx_mix(RGB(255, 60, 100), RGB(255, 170, 190), (int)(h >> 16) % 33), lum * e->fade / 40);
  }
}

static void rose_scene(void *ctx) {
  const rframe_t *fr = ctx;
  const eye_t *e = fr->e;
  const rgrid_t *g = fr->g;
  gfx_fill(0, gfx_y0, SCREEN_W, gfx_y1 - gfx_y0, RGB(0, 0, 0));
  for (int row = 0; row < R_TEXT_ROW; row++) {
    int y = row * R_CELL_H + R_CELL_H - 1;
    if (y - R_CELL_H - 1 >= gfx_y1 || y + 3 <= gfx_y0) continue;
    for (int col = 0; col < R_COLS; col++) {
      char ch = g->ch[row][col];
      if (!ch) continue;
      int x = col * R_CELL_W + R_CELL_W / 2;
      char str[2] = {(char)(ch & 0x7F), 0};
      color_t c = g->col[row][col];
      if (ch & 0x80) {
        gfx_text_center(&np_font_small, x - 1, y, str, c, 70);
        gfx_text_center(&np_font_small, x + 1, y, str, c, 70);
      }
      gfx_text_center(&np_font_small, x, y, str, c, 256);
    }
  }
  line_and_prompt(e);
}

/* draws a frame: the eye directly, the rose through its grid (on the stack, 5.8 KB) */
static void draw(eye_t *e) {
  if (!e->lycoris) {
    ui_frame(eye_scene, e);
    return;
  }
  rgrid_t g;
  memset(&g, 0, sizeof g);
  compose_rose(&g, e);
  rframe_t fr = {e, &g};
  ui_frame(rose_scene, &fr);
}

/* the rose at time t (ms) of `mode`; false once it is over */
static bool lycoris_at(int mode, int t, eye_t *e) {
  e->lycoris = true;
  e->t = t;
  if (mode == MZ_EYE_OFF) {
    e->line = "> shutdown -h now   [ A BIENTOT ]";
    e->open = 256;
    e->fade = t < 400 ? t * 32 / 400 : 32;
    e->fall = t < 700 ? 0 : ease(t - 700, 3400);
    e->typed = t > 300 ? (t - 300) / 45 : 0;
    if (t > 4400) e->fade = 32 - (t - 4400) * 32 / 600;
    return t < 5000;
  }
  e->line = mode == MZ_LYCORIS_WATCH ? "> rose --watch   [ FLORAISON ]" : "> rose --bloom   [ SYSTEME PRET ]";
  e->open = ease(t, 3600);
  e->fall = 0;
  e->fade = t < 500 ? t * 32 / 500 : 32;
  e->typed = t > 3400 ? (t - 3400) / 40 : 0;
  e->prompt = mode == MZ_EYE_ON && t >= 5200;
  if (mode == MZ_EYE_ON || mode == MZ_LYCORIS_WATCH) return true; /* until OK / Back */
  e->fade = t > 6400 ? 32 - (t - 6400) * 32 / 600 : 32;
  return t < 7000;
}

const char *mz_boot_name(int b) {
  return b == MZ_BOOT_EYE ? "Oeil" : b == MZ_BOOT_LYCORIS ? "Rose" : "Desactive";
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
    draw(&e);
  }
}

/* MZ Tools > Animations > Oeil MZ / Rose: until Back (or Home: STI_V2_QUIT) */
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
    draw(&e);
  }
}

#if STI_USERLAND
/* From the host, outside the shell (switching on and off): the shell's strip buffer
 * is in the external apps RAM, which an Epsilon app may be using, and the userland
 * has no static RAM to spare, so the eye is drawn in strips of 4 rows through a
 * buffer on the stack (2.5 KB). */
#define EYE_STRIP_H 4
void sti_ul_eye(int mode) {
  /* the settings MZ has in memory (the file system cannot be read outside the
   * shell); read from the file only once, when the calculator starts */
  if (!sti_v2_loaded()) sti_v2_load();
  color_t strip[SCREEN_W * EYE_STRIP_H];
  color_t *saved = gfx_buf;
  gfx_buf = strip;
  gfx_strip_h = EYE_STRIP_H;
  mz_eye_play(mode);
  gfx_strip_h = STRIP_H;
  gfx_buf = saved;
}
#endif
