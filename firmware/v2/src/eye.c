/* MZ V2 — the eye and the Lycoris: pictures of console characters, played when the
 * MZ Tools app starts, when the calculator is switched on (or wakes up) and when it
 * is switched off from MZ's home screen (Control Center > Demarrage / arret: Oeil,
 * Lycoris or nothing). They cannot be skipped; when switching on, they then wait,
 * alive, until OK is pressed.
 *
 * A frame is composed once in a grid of characters (on the stack: 53 x 26 cells, a
 * character, a colour and a glow each), then drawn strip by strip: the drawing is
 * the same whatever the height of the strips (16 rows in MZ, 4 from the host).
 *
 *   the eye: materialises cell by cell, an iris of radiating fibres (gold at the
 *     pupil to violet at its edge) whose pupil breathes, two glints, an upper lid
 *     with its crease and lashes, a halo and sparkles around; it looks left and
 *     right, blinks; switching off, it closes.
 *   the Lycoris (red spider lily): three florets of recurved petals with a hooked
 *     tip, long stamens arching out with a glowing anther, on a green stem, pollen
 *     rising; switching off, its petals fall. */
#include <string.h>
#include "sti_v2_ui.h"
#if STI_USERLAND
#include "sti_userland.h"
#endif

#define CELL_W 6
#define CELL_H 9
#define COLS (SCREEN_W / CELL_W) /* 53 */
#define ROWS (SCREEN_H / CELL_H) /* 26 */
#define TEXT_ROW 23              /* the rows from here down are kept for the text */

typedef struct {
  int open;    /* eye: how open the lids are; Lycoris: how far it has bloomed (0..256) */
  int look;    /* eye: where the iris looks; Lycoris: its sway (-256..256) */
  int pupil;   /* eye: the pupil's breathing (0..256) */
  int reveal;  /* 0..256: the cells already materialised */
  int fall;    /* Lycoris: its petals falling (0..256) */
  int frame;
  int typed;   /* characters of the line shown */
  int fade;    /* 0..32 */
  const char *line;
  bool prompt; /* "appuie sur OK", blinking */
  bool lycoris;
} eye_t;

/* the frame being composed: a character (bit 7: glow), and its colour */
typedef struct {
  char ch[ROWS][COLS];
  color_t col[ROWS][COLS];
} grid_t;

typedef struct {
  const eye_t *e;
  grid_t *g;
} frame_t;

static uint32_t cell_hash(int a, int b, int f) {
  uint32_t h = (uint32_t)a * 73856093u ^ (uint32_t)b * 19349663u ^ (uint32_t)f * 83492791u;
  h ^= h >> 13;
  h *= 0x5bd1e995u;
  return h ^ (h >> 15);
}

static int ease(int t, int span) { /* 0..256, smooth */
  if (t <= 0) return 0;
  if (t >= span) return 256;
  int u = t * 256 / span;
  return u * u * (768 - 2 * u) / 65536;
}

static color_t dim(color_t c, int a32) { return gfx_mix(RGB(0, 0, 0), c, a32 < 0 ? 0 : a32 > 32 ? 32 : a32); }

static float fatan_deg(float y, float x) { /* -180..180 */
  float ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
  if (ax < 1e-6f && ay < 1e-6f) return 0;
  float a = ax < ay ? ax / ay : ay / ax, s = a * a;
  float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
  if (ay > ax) r = 1.57079637f - r;
  if (x < 0) r = 3.14159274f - r;
  if (y < 0) r = -r;
  return r * 57.2957795f;
}

/* the character of a line going in the direction (dx, dy) */
static char dir_char(float dx, float dy) {
  float a = fatan_deg(dy, dx);
  if (a < 0) a += 180;
  return a < 22.5f || a >= 157.5f ? '-' : a < 67.5f ? '\\' : a < 112.5f ? '|' : '/';
}

/* puts a character in the grid; `reveal` lets it appear cell by cell */
static void put(grid_t *g, const eye_t *e, int col, int row, char ch, color_t c, bool glow) {
  if (col < 0 || col >= COLS || row < 0 || row >= TEXT_ROW) return;
  if ((int)(cell_hash(col, row, 7) & 255) > e->reveal) return;
  g->ch[row][col] = (char)(ch | (glow ? 0x80 : 0));
  g->col[row][col] = c;
}
static void put_xy(grid_t *g, const eye_t *e, float x, float y, char ch, color_t c, bool glow) {
  put(g, e, (int)(x / CELL_W), (int)(y / CELL_H), ch, c, glow);
}

/* sparkles around the picture: fixed places, twinkling */
static void sparkles(grid_t *g, const eye_t *e, int n, color_t a, color_t b) {
  for (int i = 0; i < n; i++) {
    uint32_t h = cell_hash(i, 99, 3);
    int col = (int)(h % COLS), row = (int)((h >> 8) % TEXT_ROW);
    if (g->ch[row][col]) continue;
    int phase = (e->frame * (2 + (int)(h >> 20) % 3) + (int)(h >> 12)) % 64;
    int lum = phase < 32 ? phase : 63 - phase; /* 0..31 */
    if (lum < 10) continue;
    static const char tw[] = ".+*";
    color_t c = gfx_mix(a, b, (int)(h >> 16) % 33);
    put(g, e, col, row, tw[lum > 26 ? 2 : lum > 18 ? 1 : 0], dim(c, lum * e->fade / 40), lum > 26);
  }
}

/* ------------------------------------------------------------------ the eye */
#define EYE_CX 160
#define EYE_CY 100
#define EYE_RX 138
#define EYE_RY 64

static color_t iris_color(float q) { /* 0: at the pupil (gold) .. 1: at its edge (violet) */
  return q < 0.45f ? gfx_mix(RGB(255, 214, 90), RGB(255, 120, 40), (int)(q / 0.45f * 32))
                   : gfx_mix(RGB(255, 120, 40), RGB(176, 70, 255), (int)((q - 0.45f) / 0.55f * 32));
}
static color_t lid_color(int x) { /* orange (left) to violet (right) */
  int t = x * 32 / SCREEN_W;
  return gfx_mix(RGB(255, 122, 24), RGB(160, 60, 240), t < 0 ? 0 : t > 32 ? 32 : t);
}

static void compose_eye(grid_t *g, const eye_t *e) {
  int ry = EYE_RY * e->open / 256;
  int ix = EYE_CX + e->look * 50 / 256, iy = EYE_CY;
  float rp = 11.f + 4.f * e->pupil / 256.f, ri = 39.f;
  int f = e->fade;
  for (int row = 0; row < TEXT_ROW; row++) {
    int cy = row * CELL_H + CELL_H / 2, dy = cy - EYE_CY, ady = dy < 0 ? -dy : dy;
    for (int col = 0; col < COLS; col++) {
      int cx = col * CELL_W + CELL_W / 2, dx = cx - EYE_CX;
      if (dx <= -EYE_RX || dx >= EYE_RX) continue;
      int lid = ry * (EYE_RX * EYE_RX - dx * dx) / (EYE_RX * EYE_RX);
      uint32_t h = cell_hash(col, row, e->frame / 4);
      color_t lc = lid_color(cx);
      if (ady <= lid + 3 && ady >= lid - 3) {
        /* the lids: drawn along their slope */
        float slope = (float)(-2 * ry * dx) / (EYE_RX * EYE_RX);
        char ch = ry < 4 ? '=' : dir_char(1, dy < 0 ? slope : -slope);
        if (ch == '-') ch = dy < 0 ? '_' : '-';
        put(g, e, col, row, ch, dim(lc, f), true);
      } else if (ady < lid - 3) {
        float ex = (float)(cx - ix), ey = (float)(cy - iy), r = __builtin_sqrtf(ex * ex + ey * ey);
        if (r < rp) {
          /* the pupil: black, two glints */
          if (ex > -8 && ex < -1 && ey > -9 && ey < -2) put(g, e, col, row, '*', dim(RGB(255, 255, 255), f), true);
          continue;
        }
        if (r < ri) {
          float q = (r - rp) / (ri - rp);
          char ch = (h % 5 == 0) ? "%&#@"[h % 4] : dir_char(ex, ey); /* fibres radiating from the pupil */
          int a = q < 0.12f ? 36 : q > 0.88f ? 30 : 22 + (int)((h >> 8) % 9);
          color_t c = iris_color(q);
          if (a > 32) c = gfx_mix(c, RGB(255, 255, 255), (a - 32) * 5), a = 32;
          put(g, e, col, row, ch, dim(c, a * f / 32), q < 0.12f || q > 0.88f);
          if (ex > 8 && ex < 15 && ey > 4 && ey < 11) put(g, e, col, row, '.', dim(RGB(255, 255, 255), f), true);
          continue;
        }
        /* the white: darker under the lids */
        int shade = 4 + 7 * (lid - ady) / (lid + 1);
        put(g, e, col, row, ".:'"[h % 3], dim(gfx_mix(lc, RGB(255, 255, 255), 10), shade * f / 32), false);
      } else if (dy < 0 && e->open > 150) {
        /* above the upper lid: its crease, then the lashes */
        int above = ady - lid;
        if (above > 7 && above < 12 && dx > -110 && dx < 110 && (col & 1))
          put(g, e, col, row, '~', dim(lc, 12 * f / 32), false);
        if (above >= 4 && above < 22 && dx > -112 && dx < 112 && col % 3 == 0) {
          float t = (float)dx / EYE_RX; /* the lashes lean outwards */
          char ch = t < -0.25f ? '\\' : t > 0.25f ? '/' : '|';
          if (above < 13 || (dx > -70 && dx < 70)) put(g, e, col, row, ch, dim(lc, (26 - above) * f / 32), false);
        }
      } else if (dy > 0 && ady - lid > 3 && ady - lid < 8 && dx > -100 && dx < 100 && (h & 3) == 0) {
        put(g, e, col, row, '.', dim(lc, 7 * f / 32), false); /* the lower lid's shadow */
      }
    }
  }
  sparkles(g, e, 46, RGB(255, 140, 40), RGB(170, 80, 255));
}

/* the eye at time t (ms) of `mode`; false once it is over */
static bool eye_at(int mode, int t, eye_t *e) {
  e->lycoris = false;
  e->pupil = 128 + (int)(120 * __builtin_sinf(t / 900.f));
  if (mode == MZ_EYE_OFF) {
    /* already open, it looks left then right, then closes slowly and fades */
    e->line = "> shutdown -h now   [ A BIENTOT ]";
    e->reveal = 256;
    e->fade = t < 400 ? t * 32 / 400 : 32;
    e->open = 256;
    if (t < 400) e->look = 0;
    else if (t < 1300) e->look = -ease(t - 400, 900);
    else if (t < 2400) e->look = -256 + 2 * ease(t - 1300, 1100);
    else e->look = 256 - ease(t - 2400, 700);
    e->pupil = t > 2400 ? 256 - ease(t - 2400, 800) : e->pupil; /* it narrows */
    if (t >= 3000) e->open = 256 - ease(t - 3000, 1800);
    e->typed = t > 300 ? (t - 300) / 45 : 0;
    if (t > 4900) e->fade = 32 - (t - 4900) * 32 / 600;
    return t < 5500;
  }
  /* materialising (0-1800) while opening (600-2200), a look left (2200-3300), right
   * (3300-4800), back (4800-5500), a blink (5500-6000); the line from 5000 */
  e->line = mode == MZ_EYE_APP ? "> mz_tools --boot   [ ACCES ACCORDE ]"
          : mode == MZ_EYE_WATCH ? "> mz_tools --watch   [ SURVEILLANCE ]" : "> mz_os --boot   [ SYSTEME PRET ]";
  e->reveal = ease(t, 1800);
  e->open = ease(t - 600, 1600);
  if (t < 2200) e->look = 0;
  else if (t < 3300) e->look = -ease(t - 2200, 1100);
  else if (t < 4800) e->look = -256 + 2 * ease(t - 3300, 1500);
  else if (t < 5500) e->look = 256 - ease(t - 4800, 700);
  else e->look = 0;
  if (t >= 5500 && t < 6000) {
    int b = t - 5500;
    e->open = b < 250 ? 256 - ease(b, 250) : ease(b - 250, 250);
  }
  e->typed = t > 5000 ? (t - 5000) / 40 : 0;
  e->fade = 32;
  if (mode == MZ_EYE_ON || mode == MZ_EYE_WATCH) {
    /* then it keeps looking around, blinking now and then, until OK (or Back) */
    if (t >= 6000) {
      int u = (t - 6000) % 7000;
      e->look = u < 1700 ? -ease(u, 1700) : u < 3400 ? -256 + ease(u - 1700, 1700)
              : u < 5100 ? ease(u - 3400, 1700) : 256 - ease(u - 5100, 1700);
      int b = u - 6500;
      e->open = b < 0 ? 256 : b < 250 ? 256 - ease(b, 250) : ease(b - 250, 250);
      e->prompt = mode == MZ_EYE_ON && t >= 7000;
    }
    return true;
  }
  e->fade = t > 7200 ? 32 - (t - 7200) * 32 / 600 : 32;
  return t < 7800;
}

/* ------------------------------------------------------------------ the Lycoris */
#define LY_CX 160
#define LY_CY 96

static color_t petal_color(float q) { /* 0: the heart (crimson) .. 1: the tip (pink) */
  return q < 0.5f ? gfx_mix(RGB(190, 0, 40), RGB(255, 40, 80), (int)(q * 64))
                  : gfx_mix(RGB(255, 40, 80), RGB(255, 120, 175), (int)((q - 0.5f) * 64));
}

/* a curve from (x, y): direction `deg`, length `len`, turning by `bend` degrees over its
 * length, `width` pixels thick at its base (tapering), in `fill` or along its
 * direction; colour from petal_color or the stamens' pink; a glowing dot at the tip */
static void curve(grid_t *g, const eye_t *e, float x, float y, float deg, float len, float bend, float width, char fill,
                  bool stamen, bool tip) {
  if (len < 3) return;
  int n = (int)(len / 3) + 1;
  float step = len / n;
  int f = e->fade;
  for (int i = 0; i <= n; i++) {
    float q = (float)i / n, d = (deg + bend * q * q) * 0.0174533f;
    float c = __builtin_cosf(d), s = __builtin_sinf(d);
    float w = width * (1 - 0.75f * q);
    color_t col = stamen ? gfx_mix(RGB(255, 70, 130), RGB(255, 150, 200), (int)(q * 32)) : petal_color(q);
    for (float o = -w; o <= w + 0.01f; o += 3) {
      char ch = fill && o > -w + 0.5f && o < w - 0.5f ? fill : dir_char(c, s);
      if (!stamen && i == n && o > -1.6f && o < 1.6f) ch = bend > 0 ? ')' : '('; /* the petal's hooked tip */
      put_xy(g, e, x - s * o, y + c * o, ch, dim(col, (stamen ? 26 : 32 - (int)(q * 6)) * f / 32), stamen ? false : q > 0.8f);
    }
    if (i == n && tip) {
      int glow = 26 + (int)(6 * __builtin_sinf(e->frame / 6.f + deg));
      put_xy(g, e, x + c * 3, y + s * 3, 'o', dim(gfx_mix(RGB(255, 150, 200), RGB(255, 255, 255), 14), glow * f / 32), true);
    }
    x += c * step;
    y += s * step;
  }
}

static void compose_lycoris(grid_t *g, const eye_t *e) {
  float bloom = e->open / 256.f, sway = e->look / 256.f * 4.f;
  float pb = bloom < 0.55f ? bloom / 0.55f : 1, sb = bloom < 0.3f ? 0 : (bloom - 0.3f) / 0.7f;
  int f = e->fade;
  /* the stem, gently bent */
  for (int i = 0; i < 40; i++) {
    float q = i / 39.f;
    put_xy(g, e, LY_CX + sway * 0.5f * (1 - q), LY_CY + 10 + q * 96, (i % 7 == 3) ? '!' : '|',
           dim(gfx_mix(RGB(40, 150, 70), RGB(90, 210, 120), (int)(q * 32)), 26 * f / 32), false);
  }
  /* three florets: first their stamens (behind), then their petals */
  static const float fx[3] = {-9, 9, 0}, fy[3] = {3, 3, 0}, fa[3] = {-14, 14, 0};
  for (int k = 0; k < 3; k++) {
    float x = LY_CX + fx[k] + sway, y = LY_CY + fy[k];
    for (int s = 0; s < 6 && e->fall < 220; s++) {
      float deg = fa[k] - 160 + s * 28 + sway * 2, side = deg < -90 ? -1 : 1;
      float len = (82 + (int)((k * 7 + s * 13) % 24)) * sb;
      curve(g, e, x, y, deg, len, side * 58, 0, 0, true, sb > 0.85f);
    }
  }
  for (int k = 0; k < 3; k++) {
    float x = LY_CX + fx[k] + sway, y = LY_CY + fy[k];
    for (int p = 0; p < 6; p++) {
      if (e->fall && (int)((k * 6 + p) * 53 % 256) < e->fall) continue; /* fallen */
      float deg = fa[k] - 175 + p * 34 + sway * 2, side = deg < -90 ? -1 : 1;
      static const char fills[] = "%&#@%&";
      curve(g, e, x, y, deg, (38 + (int)((k * 5 + p * 7) % 12)) * pb, side * 105, 5.f, fills[p], false, false);
    }
  }
  if (bloom > 0.05f) put_xy(g, e, LY_CX + sway, LY_CY, '*', dim(RGB(255, 230, 240), f), true); /* the heart */
  /* pollen rising, swaying, twinkling */
  for (int i = 0; i < 26 && bloom > 0.6f; i++) {
    uint32_t h = cell_hash(i, 5, 1);
    int life = (e->frame * (2 + (int)(h % 3)) + (int)(h >> 8)) % 180;
    float x = LY_CX + (float)((int)(h >> 4) % 200 - 100) + 8 * __builtin_sinf((life + (int)h) / 14.f);
    float y = LY_CY + 40 - life * 0.75f;
    int a = (life < 30 ? life : life > 150 ? 180 - life : 30) * f / 32;
    put_xy(g, e, x, y, (h & 1) ? '.' : '+', dim(RGB(255, 160, 210), a), true);
  }
  /* the falling petals: pieces drifting down, turning, fading */
  for (int i = 0; e->fall && i < 30; i++) {
    uint32_t h = cell_hash(i, 11, 2);
    float t = e->fall * (0.6f + (float)(h % 5) / 8.f);
    float x = LY_CX + (float)((int)(h >> 4) % 130 - 65) + (float)((h & 1) ? 1 : -1) * t / 9 + 6 * __builtin_sinf(t / 18.f + (float)i);
    float y = LY_CY + (float)((int)(h >> 9) % 50 - 30) + t * 0.5f;
    static const char turn[] = "(-)|";
    put_xy(g, e, x, y, turn[(int)(t / 20 + i) % 4], dim(petal_color(0.3f + (float)(h % 7) / 10.f), (32 - (int)t / 10) * f / 32), false);
  }
  sparkles(g, e, 22, RGB(255, 60, 120), RGB(170, 80, 255));
}

/* the Lycoris at time t (ms) of `mode`; false once it is over */
static bool lycoris_at(int mode, int t, eye_t *e) {
  e->lycoris = true;
  int u = t % 6000; /* the sway */
  e->look = u < 3000 ? -256 + 2 * ease(u, 3000) : 256 - 2 * ease(u - 3000, 3000);
  if (mode == MZ_EYE_OFF) {
    e->line = "> shutdown -h now   [ A BIENTOT ]";
    e->reveal = 256;
    e->open = 256;
    e->fade = t < 400 ? t * 32 / 400 : 32;
    e->fall = t < 900 ? 0 : ease(t - 900, 3200);
    if (t > 2800) e->open = 256 - ease(t - 2800, 1800) * 2 / 3;
    e->typed = t > 300 ? (t - 300) / 45 : 0;
    if (t > 4800) e->fade = 32 - (t - 4800) * 32 / 600;
    return t < 5400;
  }
  e->line = mode == MZ_LYCORIS_WATCH ? "> lycoris --watch   [ FLORAISON ]" : "> lycoris --bloom   [ SYSTEME PRET ]";
  e->reveal = ease(t, 1400);
  e->open = ease(t - 300, 3200);
  e->fall = 0;
  e->fade = 32;
  e->typed = t > 3400 ? (t - 3400) / 40 : 0;
  e->prompt = mode == MZ_EYE_ON && t >= 5200;
  if (mode == MZ_EYE_ON || mode == MZ_LYCORIS_WATCH) return true; /* until OK / Back */
  e->fade = t > 6400 ? 32 - (t - 6400) * 32 / 600 : 32;
  return t < 7000;
}

/* ------------------------------------------------------------------ drawing */
static void frame_scene(void *ctx) {
  const frame_t *fr = ctx;
  const eye_t *e = fr->e;
  const grid_t *g = fr->g;
  gfx_fill(0, gfx_y0, SCREEN_W, gfx_y1 - gfx_y0, RGB(0, 0, 0));
  for (int row = 0; row < TEXT_ROW; row++) {
    int y = row * CELL_H + CELL_H;
    if (y - CELL_H - 1 >= gfx_y1 || y + 3 <= gfx_y0) continue;
    for (int col = 0; col < COLS; col++) {
      char ch = g->ch[row][col];
      if (!ch) continue;
      int x = col * CELL_W + CELL_W / 2;
      char str[2] = {(char)(ch & 0x7F), 0};
      color_t c = g->col[row][col];
      if (ch & 0x80) { /* a soft glow around it */
        gfx_text_center(&np_font_small, x - 1, y, str, c, 70);
        gfx_text_center(&np_font_small, x + 1, y, str, c, 70);
        gfx_text_center(&np_font_small, x, y - 1, str, c, 60);
      }
      gfx_text_center(&np_font_small, x, y, str, c, 256);
    }
  }
  /* the line, typed under the picture, and "appuie sur OK" */
  if (e->line && e->typed && gfx_y0 < 216 && gfx_y1 > 200) {
    int len = (int)strlen(e->line), n = e->typed < len ? e->typed : len;
    int x = SCREEN_W / 2 - gfx_text_width(&np_font_small, e->line) / 2;
    for (int i = 0; i <= n; i++) {
      char str[2] = {i < n ? e->line[i] : ((e->frame / 10) & 1 ? '_' : ' '), 0};
      color_t c = e->lycoris ? petal_color((float)(x - 40) / 240.f) : lid_color(x);
      gfx_text(&np_font_small, x, 212, str, dim(c, e->fade), 256);
      x += gfx_text_width(&np_font_small, str);
    }
  }
  if (e->prompt && (e->frame / 18) % 3 != 2 && gfx_y0 < 236 && gfx_y1 > 222)
    gfx_text_center(&np_font_small, SCREEN_W / 2, 232, "[ appuie sur OK ]", dim(RGB(255, 255, 255), 26 * e->fade / 32), 256);
}

static void draw(eye_t *e) {
  grid_t g; /* (on the stack: about 4 KB) */
  memset(&g, 0, sizeof g);
  if (e->lycoris) compose_lycoris(&g, e);
  else compose_eye(&g, e);
  frame_t fr = {e, &g};
  ui_frame(frame_scene, &fr);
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
    draw(&e);
  }
}

/* MZ Tools > Animations > Oeil MZ / Lycoris: until Back (or Home: STI_V2_QUIT) */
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
 * has no static RAM to spare, so the picture is drawn in strips of 4 rows through a
 * buffer on the stack (2.5 KB). The settings are the ones MZ has in memory (the file
 * system cannot be read outside the shell); they are read from the file only once,
 * when the calculator starts. */
#define EYE_STRIP_H 4
void sti_ul_eye(int mode) {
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
