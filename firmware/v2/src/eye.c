/* MZ V2 — the eye and the Lycoris, played when the MZ Tools app starts, when the
 * calculator is switched on (or wakes up) and when it is switched off from MZ's home
 * screen (Control Center > Demarrage / arret: Oeil, Lycoris or nothing). They cannot
 * be skipped; when switching on, they then wait, alive, until OK is pressed.
 *
 * A frame is composed once in a grid of characters (on the stack: 64 x 30 cells, a
 * character, a colour, a depth), then drawn strip by strip, the same whatever the
 * strips' height (16 rows in MZ, 4 from the host).
 *
 *   the eye, drawn as console line art (/ \ _ - |), orange to violet: lids with a
 *     crease and curved lashes, the white in dots, an iris of fibres radiating from
 *     the pupil (gold, orange, magenta, violet) inside a glowing limbal ring, a
 *     breathing pupil with its glints, the tear duct, sparkles; it materialises,
 *     looks around, blinks, and closes when switching off.
 *   the Lycoris, in 3D: six petals (surfaces bending outwards, curling at the tip,
 *     ruffled) and six stamens with their anthers, lit and seen from slightly above
 *     while the flower turns; each cell shows the light of the nearest surface (a
 *     depth buffer) as a character from " .,-~:;=!*#$@". It opens from a bud;
 *     switching off, its petals fall. */
#include <string.h>
#include "sti_v2_ui.h"
#if STI_USERLAND
#include "sti_userland.h"
#endif

#define CELL_W 5
#define CELL_H 8
#define COLS (SCREEN_W / CELL_W) /* 64 */
#define ROWS (SCREEN_H / CELL_H) /* 30 */
#define TEXT_ROW 25              /* the rows from here down are kept for the text */

typedef struct {
  int open;    /* eye: how open the lids are; Lycoris: how far it has bloomed (0..256) */
  int look;    /* eye: where the iris looks (-256..256) */
  int pupil;   /* eye: the pupil's breathing (0..256) */
  int reveal;  /* 0..256: the cells already materialised */
  int fall;    /* Lycoris: its petals falling (0..256) */
  int t;       /* ms */
  int frame;
  int typed;   /* characters of the line shown */
  int fade;    /* 0..32 */
  const char *line;
  bool prompt; /* "appuie sur OK", blinking */
  bool lycoris;
} eye_t;

/* the frame: a character (bit 7: glow), its colour, its depth (the Lycoris) */
typedef struct {
  char ch[ROWS][COLS];
  color_t col[ROWS][COLS];
  int16_t z[ROWS][COLS];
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
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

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

/* sparkles: fixed places, twinkling */
static void sparkles(grid_t *g, const eye_t *e, int n, color_t a, color_t b) {
  for (int i = 0; i < n; i++) {
    uint32_t h = cell_hash(i, 99, 3);
    int col = (int)(h % COLS), row = (int)((h >> 8) % TEXT_ROW);
    if (g->ch[row][col]) continue;
    int phase = (e->frame * (2 + (int)(h >> 20) % 3) + (int)(h >> 12)) % 64;
    int lum = phase < 32 ? phase : 63 - phase;
    if (lum < 10) continue;
    static const char tw[] = ".+*";
    put(g, e, col, row, tw[lum > 26 ? 2 : lum > 18 ? 1 : 0], dim(gfx_mix(a, b, (int)(h >> 16) % 33), lum * e->fade / 40), lum > 26);
  }
}

/* ------------------------------------------------------------------ the eye */
#define EYE_CX 160
#define EYE_CY 100
#define EYE_RX 140
#define EYE_RY 62

static color_t lid_color(int x) { /* orange (left) to violet (right) */
  int t = x * 32 / SCREEN_W;
  return gfx_mix(RGB(255, 122, 24), RGB(160, 60, 240), t < 0 ? 0 : t > 32 ? 32 : t);
}
static color_t iris_color(float q) { /* 0: at the pupil .. 1: at the limbal ring */
  return q < 0.3f ? gfx_mix(RGB(255, 210, 90), RGB(255, 120, 40), (int)(q / 0.3f * 32))
       : q < 0.65f ? gfx_mix(RGB(255, 120, 40), RGB(240, 60, 150), (int)((q - 0.3f) / 0.35f * 32))
                   : gfx_mix(RGB(240, 60, 150), RGB(150, 60, 245), (int)((q - 0.65f) / 0.35f * 32));
}

static void compose_eye(grid_t *g, const eye_t *e) {
  int ry = EYE_RY * e->open / 256;
  float ix = EYE_CX + e->look * 50.f / 256.f, iy = EYE_CY;
  float rp = 10.f + 5.f * e->pupil / 256.f, ri = 40.f;
  int f = e->fade;
  for (int row = 0; row < TEXT_ROW; row++) {
    int cy = row * CELL_H + CELL_H / 2, dy = cy - EYE_CY, ady = dy < 0 ? -dy : dy;
    for (int col = 0; col < COLS; col++) {
      int cx = col * CELL_W + CELL_W / 2, dx = cx - EYE_CX;
      if (dx <= -EYE_RX || dx >= EYE_RX) continue;
      /* the lids: two arcs, the upper one a little higher */
      int k = EYE_RX * EYE_RX - dx * dx;
      int lid = dy < 0 ? ry * k / (EYE_RX * EYE_RX) : ry * 82 / 100 * k / (EYE_RX * EYE_RX);
      uint32_t h = cell_hash(col, row, e->frame / 4);
      color_t lc = lid_color(cx);
      if (ady < lid - 3) {
        float ex = (float)(cx - ix), ey = (float)(cy - iy), r = __builtin_sqrtf(ex * ex + ey * ey);
        if (r < rp) {
          /* the pupil: black, two glints */
          if (ex > -9 && ex < -2 && ey > -9 && ey < -2) put(g, e, col, row, '*', dim(RGB(255, 255, 255), f), true);
          else if (ex > 3 && ex < 8 && ey > 2 && ey < 7) put(g, e, col, row, '.', dim(RGB(255, 255, 255), f * 3 / 4), true);
          continue;
        }
        if (r < ri + 2.5f) {
          float q = (r - rp) / (ri - rp);
          if (q > 0.93f) { /* the limbal ring */
            put(g, e, col, row, (h & 1) ? '@' : '%', dim(gfx_mix(iris_color(1), RGB(255, 255, 255), 6), f), true);
          } else if (q < 0.12f) { /* the pupil's rim */
            put(g, e, col, row, '@', dim(gfx_mix(iris_color(0), RGB(255, 255, 255), 10), f), true);
          } else if (q > 0.42f && q < 0.5f) { /* the collarette */
            put(g, e, col, row, "#&%"[h % 3], dim(iris_color(q), f), false);
          } else {
            /* fibres radiating from the pupil, with crypts */
            char ch = (h % 7 == 0) ? "$&%"[h % 3] : dir_char(ex, ey);
            int a = 20 + (int)((h >> 8) % 12);
            put(g, e, col, row, ch, dim(iris_color(q), a * f / 32), false);
          }
          continue;
        }
        /* the white: dots, denser and lighter towards the iris */
        int shade = 5 + 6 * (lid - ady) / (lid + 1) + (r < ri + 14 ? 3 : 0);
        put(g, e, col, row, ".:'`"[h % 4], dim(gfx_mix(lc, RGB(255, 255, 255), 12), shade * f / 32), false);
        if (dx < -EYE_RX + 26 && ady < 6 && e->open > 180) /* the tear duct */
          put(g, e, col, row, (h & 1) ? 'o' : '@', dim(RGB(255, 120, 150), f * 3 / 4), false);
        continue;
      }
      if (dy < 0 && e->open > 140) {
        /* above the upper lid: the crease, then the lashes, curved outwards */
        int above = ady - lid;
        if (above > 8 && above < 13 && dx > -118 && dx < 118 && (col % 2 == 0))
          put(g, e, col, row, '~', dim(lc, 14 * f / 32), false);
        float u = (float)dx / EYE_RX;
        int len = (int)(20 * (1 - u * u) + 6);
        if (above >= 3 && above < len && dx > -124 && dx < 124 && (col % 3 == (row & 1))) {
          float lean = u * (1 + (float)above / 14);
          char ch = lean < -0.55f ? '\\' : lean > 0.55f ? '/' : lean < -0.2f ? '\\' : lean > 0.2f ? '/' : '|';
          if (above > len - 4 && (lean < -0.3f || lean > 0.3f)) ch = '-'; /* their curled tips */
          put(g, e, col, row, ch, dim(lc, (30 - above) * f / 32), false);
        }
      } else if (dy > 0 && ady - lid > 2 && ady - lid < 7 && dx > -110 && dx < 110 && (h & 1)) {
        put(g, e, col, row, (h & 2) ? ',' : '.', dim(lc, 9 * f / 32), false); /* the lower lashes */
      }
    }
  }
  /* the lids, column by column (no gap where they are flat), along their slope */
  for (int side = 0; side < 2 && ry >= 0; side++) {
    int prev = -1;
    for (int col = 0; col < COLS; col++) {
      int cx = col * CELL_W + CELL_W / 2, dx = cx - EYE_CX;
      if (dx <= -EYE_RX || dx >= EYE_RX) {
        prev = -1;
        continue;
      }
      int k = EYE_RX * EYE_RX - dx * dx;
      int h = side == 0 ? -ry * k / (EYE_RX * EYE_RX) : ry * 82 / 100 * k / (EYE_RX * EYE_RX);
      int row = (EYE_CY + h) / CELL_H;
      float slope = (float)(-2 * (side == 0 ? -ry : ry * 82 / 100) * dx) / (float)(EYE_RX * EYE_RX);
      char ch = ry < 4 ? '=' : dir_char(1, slope);
      if (ch == '-') ch = side == 0 ? '_' : '-';
      color_t c = dim(lid_color(cx), e->fade);
      put(g, e, col, row, ch, c, true);
      if (prev >= 0) /* steep: fill the rows between */
        for (int r = prev < row ? prev + 1 : row + 1; r < (prev < row ? row : prev); r++) put(g, e, col, r, ch, c, true);
      prev = row;
    }
  }
  sparkles(g, e, 50, RGB(255, 140, 40), RGB(170, 80, 255));
}

/* ------------------------------------------------------------------ the Lycoris, in 3D */
#define LY_CX 160
#define LY_CY 104
#define LY_K 245.f  /* the projection's scale */
#define LY_D 150.f  /* the camera's distance */

typedef struct {
  float ca, sa, ct, st; /* the turn (around the vertical) and the view from above */
} view_t;

/* projects a point of the flower (x right, y up, z towards the viewer) and draws its
 * light as a character, if it is the nearest surface of its cell */
static void plot3(grid_t *g, const eye_t *e, const view_t *v, float x, float y, float z, float light, color_t base,
                  bool glow) {
  /* turn around the vertical axis, then tilt to look from above */
  float x1 = x * v->ca + z * v->sa, z1 = -x * v->sa + z * v->ca;
  float y2 = y * v->ct - z1 * v->st, z2 = y * v->st + z1 * v->ct;
  float w = LY_K / (LY_D - z2);
  int col = (int)((LY_CX + x1 * w) / CELL_W), row = (int)((LY_CY - y2 * w) / CELL_H);
  if (col < 0 || col >= COLS || row < 0 || row >= TEXT_ROW) return;
  int16_t depth = (int16_t)(z2 * 64);
  if (g->ch[row][col] && g->z[row][col] >= depth) return;
  if ((int)(cell_hash(col, row, 7) & 255) > e->reveal) return;
  static const char ramp[] = ".,-~:;=!*#$@";
  float l = clampf(light, 0, 1);
  int n = (int)(l * 11.99f);
  g->ch[row][col] = (char)(ramp[n] | (glow || l > 0.9f ? 0x80 : 0));
  g->col[row][col] = dim(gfx_mix(base, RGB(255, 255, 255), (int)(l * l * 10)), (int)((10 + 22 * l) * e->fade / 32));
  g->z[row][col] = depth;
}

static void compose_lycoris(grid_t *g, const eye_t *e) {
  float bloom = e->open / 256.f, spin = e->t * 0.018f * 0.0174533f;
  view_t v = {__builtin_cosf(spin), __builtin_sinf(spin), __builtin_cosf(0.75f), __builtin_sinf(0.75f)};
  const float lx = -0.45f, ly = 0.75f, lz = 0.5f; /* the light: above, in front, on the left */
  /* the stem */
  for (int i = 0; i < 40; i++) {
    float y = -4 - i * 1.6f;
    for (int a = 0; a < 6; a++) {
      float th = a * 1.047f, nx = __builtin_cosf(th), nz = __builtin_sinf(th);
      plot3(g, e, &v, nx * 2.2f, y, nz * 2.2f, 0.3f + 0.6f * clampf(nx * lx + nz * lz, 0, 1), RGB(50, 170, 80), false);
    }
  }
  /* the petals: six surfaces, (u along, s across) */
  for (int p = 0; p < 6; p++) {
    float fall = e->fall ? clampf((e->fall - (p * 37) % 120) / 136.f, 0, 1) : 0;
    if (fall >= 1) continue;
    float phi = p * 1.0472f + 0.26f, cph = __builtin_cosf(phi), sph = __builtin_sinf(phi);
    float len = 56 + (p * 7) % 9, wid = 8;
    for (int i = 0; i <= 40; i++) {
      float u = i / 40.f;
      /* closed (a bud, pointing up) to open: the petal leans out, its tip curls down */
      float tilt = (0.15f + 0.85f * bloom) + bloom * 2.3f * u * u * u + fall * 1.2f;
      float ct = __builtin_cosf(tilt), st = __builtin_sinf(tilt);
      float r = u * len * (0.55f + 0.45f * bloom), up = 2;
      /* the centre line of the petal at u (approximately integrated) */
      float cx0 = st * r, cy0 = up + ct * r * (1 - 0.4f * u);
      float w = wid * __builtin_sinf(3.1416f * (0.08f + 0.92f * u)) * (1 - 0.35f * u);
      for (int j = -9; j <= 9; j++) {
        float sacr = j / 9.f;
        float ruffle = 1.6f * __builtin_sinf(u * 18 + p * 2.f) * sacr * sacr * u;
        float ox = cx0 - sacr * sacr * 3 * bloom, oy = cy0 + ruffle - sacr * sacr * 2.5f;
        float side = sacr * w;
        /* in the flower's frame: the petal's radial direction is (cph, sph) */
        float x = ox * cph - side * sph, z = ox * sph + side * cph, y = oy - fall * 70;
        x += fall * cph * 30;
        z += fall * sph * 30;
        /* the normal: roughly up-and-out, bent by the tilt */
        float nx = -ct * cph, ny = st, nz = -ct * sph;
        float light = 0.3f + 0.7f * clampf(nx * lx + ny * ly + nz * lz, 0, 1);
        float a2 = sacr < 0 ? -sacr : sacr;
        light *= a2 > 0.78f ? 0.32f : 1.15f - 0.45f * a2; /* a light midrib, dark edges: each petal stands out */
        color_t base = u < 0.5f ? gfx_mix(RGB(150, 0, 30), RGB(235, 25, 50), (int)(u * 64))
                                : gfx_mix(RGB(235, 25, 50), RGB(255, 95, 110), (int)((u - 0.5f) * 64));
        plot3(g, e, &v, x, y, z, light, base, false);
      }
    }
  }
  /* the stamens: long, curving up and out, an anther at the tip */
  for (int s = 0; s < 6 && e->fall < 230; s++) {
    float phi = s * 1.0472f, cph = __builtin_cosf(phi), sph = __builtin_sinf(phi);
    float len = 84 * clampf((bloom - 0.25f) / 0.75f, 0, 1);
    for (int i = 0; i <= 40 && len > 1; i++) {
      float u = i / 40.f, r = u * len * 0.8f, y = 4 + u * len * 0.75f - u * u * len * 0.42f;
      float x = r * cph, z = r * sph;
      plot3(g, e, &v, x, y, z, 0.55f + 0.4f * u, gfx_mix(RGB(230, 40, 70), RGB(255, 140, 150), (int)(u * 32)), false);
      if (i == 40) plot3(g, e, &v, x * 1.04f, y + 1, z * 1.04f, 1, RGB(255, 210, 150), true);
    }
  }
  sparkles(g, e, 24, RGB(255, 60, 110), RGB(170, 80, 255));
}

/* the eye at time t (ms) of `mode`; false once it is over */
static bool eye_at(int mode, int t, eye_t *e) {
  e->t = t;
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

/* the Lycoris at time t (ms) of `mode`; false once it is over */
static bool lycoris_at(int mode, int t, eye_t *e) {
  e->lycoris = true;
  e->t = t;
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
    int y = row * CELL_H + CELL_H - 1;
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
      int t = (x - 40) * 32 / 240;
      color_t c = e->lycoris ? gfx_mix(RGB(255, 50, 70), RGB(255, 130, 160), t < 0 ? 0 : t > 32 ? 32 : t) : lid_color(x);
      gfx_text(&np_font_small, x, 214, str, dim(c, e->fade), 256);
      x += gfx_text_width(&np_font_small, str);
    }
  }
  if (e->prompt && (e->frame / 18) % 3 != 2 && gfx_y0 < 236 && gfx_y1 > 222)
    gfx_text_center(&np_font_small, SCREEN_W / 2, 233, "[ appuie sur OK ]", dim(RGB(255, 255, 255), 26 * e->fade / 32), 256);
}

static void draw(eye_t *e) {
  grid_t g; /* (on the stack: about 9.6 KB) */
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
