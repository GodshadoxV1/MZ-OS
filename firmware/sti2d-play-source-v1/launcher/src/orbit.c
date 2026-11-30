/* MZ Play in orbit: the games are planets around a sun.
 *
 * The idea comes from ORBITE by derim00 (github.com/derim00/orbite-os, CC BY-NC-SA 4.0), where
 * the calculator's apps orbit a sun; this is MZ's own drawing of it, for the games only.
 * The games installed (on their own, then those of the MZ Play pack app) go on three tilted
 * orbits: 3 on the inner one (the fastest), 4 in the middle, 5 outside, 12 per page. The
 * planets behind the sun are smaller and hidden by it. The chosen planet has a golden ring,
 * its name, and the panel below; OK takes off: the planet grows to fill the screen, a white
 * flash, and the game starts.
 *
 * Keys: < > planet, ^ v orbit (and page), OK/EXE take off, Shift favourite, 2 speed (pause,
 * x1, x4), 4 a comet, 5 the angle of view, Back the first planet, Toolbox the cards of
 * MZ Play (Calculatrice, Parametres...), pi pi MZ.
 *
 * Two builds: in MZ (STI_USERLAND, pi pi from MZ's home) the games installed and those of the
 * MZ Play pack app, a pack game starting the pack on it; in the pack app itself (STI_PACK,
 * opened from the apps) its own games, started at once; there Back on the first planet and
 * Home leave the app. */
#include <string.h>
#include "ui.h"
#include "sti2d.h"
#include "sti2d_v2.h"
#include "sti_v2_ui.h"

#if STI_USERLAND || STI_PACK
#define MAX_GAMES (STI_MAX_APPS + 40)
#define PER_PAGE 12
#define SUN_X 160
#define SUN_Y 100
#define TWO_PI 6.2831853f

static const int orbit_size[3] = {3, 4, 5};
static const int orbit_rx[3] = {56, 96, 138};
static const float orbit_speed[3] = {0.42f, 0.27f, 0.18f}; /* radians per second at x1 */
static const float tilts[3] = {0.34f, 0.55f, 0.18f};
static const int speeds[3] = {0, 1, 4};

typedef struct {
  const char *name[MAX_GAMES];
  bool fav[MAX_GAMES];
  int n, sel;
  float t;         /* the system's time, in seconds, at the chosen speed */
  int speed, tilt; /* indexes in speeds[] and tilts[] */
  uint32_t comet;  /* when the comet started (0: none) */
  float launch;    /* 0..1 during the take-off, else -1 */
  bool flash;
} orbit_t;

/* ------------------------------------------------------------------ maths */
static float fsin(float x) {
  x -= TWO_PI * (float)(int)(x / TWO_PI);
  if (x < 0) x += TWO_PI;
  float s = 1;
  if (x > 3.1415927f) x -= 3.1415927f, s = -1;
  /* Bhaskara I, error under 0.002 */
  float y = 16 * x * (3.1415927f - x) / (49.348022f - 4 * x * (3.1415927f - x));
  return s * y;
}
static float fcos(float x) { return fsin(x + 1.5707964f); }

static uint32_t hash(const char *s) {
  uint32_t h = 2166136261u;
  while (*s) h = (h ^ (uint8_t)*s++) * 16777619u;
  return h;
}

/* a lively colour for each game, from its name */
static color_t planet_color(const char *name) {
  static const uint32_t hues[] = {0xE8503F, 0xF28A2E, 0xF2C14E, 0x5BC85B, 0x2FBFAE, 0x3A9BE8,
                                  0x5468E8, 0x9B5BE8, 0xE85BB1, 0xC8734A, 0x7FD14A, 0x48C9E0};
  return gfx_rgb(hues[hash(name) % (sizeof hues / sizeof hues[0])]);
}

/* ------------------------------------------------------------------ layout */
typedef struct {
  int x, y, r;
  bool behind;
} spot_t;

static int page_of(int k) { return k / PER_PAGE; }
static int pages(const orbit_t *o) { return o->n ? (o->n + PER_PAGE - 1) / PER_PAGE : 1; }

/* orbit (0..2) and place on it of game k */
static void slot(int k, int *orb, int *j) {
  int i = k % PER_PAGE;
  *orb = i < 3 ? 0 : i < 7 ? 1 : 2;
  *j = i < 3 ? i : i < 7 ? i - 3 : i - 7;
}

static spot_t spot(const orbit_t *o, int k) {
  int orb, j;
  slot(k, &orb, &j);
  int count = orbit_size[orb];
  /* the last page may hold fewer games: they share the orbit evenly */
  int first = page_of(k) * PER_PAGE, on_page = NP_MIN(o->n - first, PER_PAGE);
  int before = orb == 0 ? 0 : orb == 1 ? 3 : 7;
  if (on_page < before + count) count = NP_MAX(on_page - before, 1);
  float a = TWO_PI * (float)j / (float)count + 0.6f * (float)orb + o->t * orbit_speed[orb];
  float c = fcos(a), s = fsin(a);
  spot_t p;
  p.x = SUN_X + (int)((float)orbit_rx[orb] * c);
  p.y = SUN_Y + (int)((float)orbit_rx[orb] * tilts[o->tilt] * s);
  p.behind = s < 0;
  /* nearer (lower on the screen) = bigger */
  float depth = 0.72f + 0.28f * (s + 1) * 0.5f;
  p.r = (int)((float)(11 + 2 * orb) * depth + 0.5f);
  return p;
}

/* ------------------------------------------------------------------ drawing */
static void stars(uint32_t now) {
  uint32_t h = 12345;
  for (int i = 0; i < 70; i++) {
    h = h * 1103515245u + 12345u;
    int x = (int)((h >> 8) % SCREEN_W), y = 18 + (int)((h >> 20) % 176);
    if (y < gfx_y0 || y >= gfx_y1) continue;
    int tw = (int)((now / 7 + (h & 1023)) % 1024);
    int a = 70 + (tw < 512 ? tw : 1023 - tw) / 3;
    gfx_fill_alpha(x, y, (h & 0x40000) ? 2 : 1, 1, 0xFFFF, a);
  }
}

static void orbit_ring(const orbit_t *o, int orb) {
  int rx = orbit_rx[orb];
  float ry = (float)rx * tilts[o->tilt];
  for (int i = 0; i < 96; i++) {
    float a = TWO_PI * (float)i / 96.f;
    int x = SUN_X + (int)((float)rx * fcos(a)), y = SUN_Y + (int)(ry * fsin(a));
    if (y >= gfx_y0 && y < gfx_y1) gfx_fill_alpha(x, y, 1, 1, gfx_rgb(0x9AA8D8), 120);
  }
}

static void sun(uint32_t now) {
  int pulse = (int)((now / 40) % 40);
  pulse = pulse < 20 ? pulse : 40 - pulse;
  for (int r = 44; r > 22; r -= 4) gfx_circle(SUN_X, SUN_Y, r, gfx_rgb(0xFFB020), 10 + (44 - r) + pulse / 4);
  gfx_circle(SUN_X, SUN_Y, 21, gfx_rgb(0xFF9A1A), 256);
  gfx_circle(SUN_X, SUN_Y, 18, gfx_rgb(0xFFC23A), 256);
  gfx_circle(SUN_X - 5, SUN_Y - 6, 7, gfx_rgb(0xFFE58A), 160);
}

static void planet(const orbit_t *o, int k, spot_t p, bool chosen) {
  color_t c = planet_color(o->name[k]);
  if (chosen) {
    gfx_circle(p.x, p.y, p.r + 5, gfx_rgb(0xF5C542), 256);
    gfx_circle(p.x, p.y, p.r + 3, gfx_rgb(0x05070F), 256);
  }
  gfx_circle(p.x, p.y, p.r, gfx_mix(c, 0, 10), 256);
  gfx_circle(p.x - p.r / 5, p.y - p.r / 5, p.r - p.r / 5, c, 256);
  gfx_circle(p.x - p.r / 3, p.y - p.r / 3, p.r / 3, 0xFFFF, 70);
  /* the game's initial */
  char ini[2] = {o->name[k][0], 0};
  if (ini[0] >= 'a' && ini[0] <= 'z') ini[0] = (char)(ini[0] - 32);
  if (p.r >= 9) gfx_text_center(&np_font_body, p.x, p.y + 5, ini, 0xFFFF, 235);
  if (o->fav[k]) gfx_icon(&np_icon_heart, p.x + p.r - 4, p.y - p.r - 2, gfx_rgb(0xFF5C93), 256);
}

static void comet(uint32_t now, uint32_t start) {
  if (!start) return;
  float t = (float)(now - start) / 1800.f;
  if (t >= 1) return;
  int x = -30 + (int)(380 * t), y = 30 + (int)(90 * t);
  for (int i = 0; i < 14; i++) gfx_circle(x - i * 4, y - i, 3 - i / 5, 0xFFFF, 200 - i * 13);
}

static void panel(const orbit_t *o) {
  const int y = 196, h = 38;
  if (gfx_y1 <= y || gfx_y0 >= y + h) return;
  gfx_rrect(6, y, SCREEN_W - 12, h, 8, gfx_rgb(0x111735), 235);
  gfx_rrect_outline(6, y, SCREEN_W - 12, h, 8, 1, gfx_rgb(0x4A5694), 256);
  if (!o->n) {
    gfx_text(&np_font_body, 16, y + 16, "Aucun jeu installe", gfx_rgb(0xF5C542), 256);
    gfx_text(&np_font_small, 16, y + 31, "Installe des jeux avec l'installateur MZ", gfx_rgb(0xC8CEE8), 220);
    gfx_text_right(&np_font_small, SCREEN_W - 16, y + 16, "Boite a outils : menu", gfx_rgb(0x8A93C0), 220);
    return;
  }
  int k = o->sel, orb, j;
  slot(k, &orb, &j);
  gfx_text(&np_font_body, 16, y + 16, o->name[k], gfx_rgb(0xF5C542), 256);
  const char *sub = sti_orbit_sub(k);
  if (!sub) sub = sti_orbit_in_pack(k) ? (o->fav[k] ? "Dans le pack MZ Play - favori" : "Dans le pack MZ Play")
                                       : (o->fav[k] ? "Jeu installe - favori" : "Jeu installe");
  gfx_text(&np_font_small, 16, y + 31, sub, gfx_rgb(0xC8CEE8), 220);
  char line[16];
  strcpy(line, "orbite ");
  line[7] = (char)('1' + orb), line[8] = 0;
  gfx_text_right(&np_font_small, SCREEN_W - 16, y + 16, line, gfx_rgb(0xC8CEE8), 220);
  gfx_text_right(&np_font_small, SCREEN_W - 16, y + 31, "OK : decoller", gfx_rgb(0x8A93C0), 220);
}

static void top_bar(const orbit_t *o) {
  if (gfx_y0 >= 18) return;
  gfx_text(&np_font_body, 6, 14, "MZ PLAY", gfx_rgb(0xF5C542), 256);
  static const char *const sp[3] = {"pause", "vitesse x1", "vitesse x4"};
  char pg[12], *q = pg;
  int pnum = page_of(o->sel) + 1, pt = pages(o);
  if (pnum >= 10) *q++ = (char)('0' + pnum / 10);
  *q++ = (char)('0' + pnum % 10), *q++ = '/';
  if (pt >= 10) *q++ = (char)('0' + pt / 10);
  *q++ = (char)('0' + pt % 10), *q = 0;
  gfx_text_right(&np_font_small, SCREEN_W - 8, 13, pg, 0xFFFF, 230);
  gfx_text_right(&np_font_small, SCREEN_W - 44, 13, sp[o->speed], 0xFFFF, 200);
}

static void orbit_scene(void *ctx) {
  orbit_t *o = ctx;
  uint32_t now = np_millis();
  gfx_fill(0, gfx_y0, SCREEN_W, gfx_y1 - gfx_y0, gfx_rgb(0x05070F));
  if (o->flash) {
    gfx_fill(0, gfx_y0, SCREEN_W, gfx_y1 - gfx_y0, 0xFFFF);
    return;
  }
  stars(now);
  comet(now, o->comet);
  for (int orb = 0; orb < 3; orb++) orbit_ring(o, orb);
  int first = page_of(o->sel) * PER_PAGE, last = NP_MIN(first + PER_PAGE, o->n);
  /* behind the sun, then the sun, then in front: each group far to near */
  for (int pass = 0; pass < 2; pass++) {
    if (pass == 1) sun(now);
    spot_t sp[PER_PAGE];
    int order[PER_PAGE], m = 0;
    for (int k = first; k < last; k++) {
      spot_t p = spot(o, k);
      if (p.behind != (pass == 0)) continue;
      sp[m] = p, order[m] = k;
      for (int i = m; i > 0 && sp[i].y < sp[i - 1].y; i--) {
        spot_t ts = sp[i];
        sp[i] = sp[i - 1], sp[i - 1] = ts;
        int to = order[i];
        order[i] = order[i - 1], order[i - 1] = to;
      }
      m++;
    }
    for (int i = 0; i < m; i++) planet(o, order[i], sp[i], order[i] == o->sel && o->launch < 0);
  }
  /* the chosen planet's name, over every planet */
  if (o->n && o->launch < 0 && o->sel >= first && o->sel < last) {
    spot_t p = spot(o, o->sel);
    int w = gfx_text_width(&np_font_body, o->name[o->sel]);
    gfx_rrect(p.x - w / 2 - 5, p.y + p.r + 5, w + 10, 17, 6, gfx_rgb(0x05070F), 190);
    gfx_text_center(&np_font_body, p.x, p.y + p.r + 18, o->name[o->sel], gfx_rgb(0xF5C542), 256);
  }
  if (o->launch >= 0 && o->n) {
    /* take-off: the planet comes to the middle and fills the screen */
    spot_t p = spot(o, o->sel);
    float t = o->launch * o->launch;
    int x = p.x + (int)((float)(SUN_X - p.x) * t), y = p.y + (int)((float)(120 - p.y) * t);
    int r = p.r + (int)(230.f * t);
    color_t c = planet_color(o->name[o->sel]);
    gfx_circle(x, y, r, gfx_mix(c, 0, 10), 256);
    gfx_circle(x - r / 5, y - r / 5, r - r / 5, c, 256);
  }
  top_bar(o);
  if (o->launch < 0) panel(o);
}

/* ------------------------------------------------------------------ keys */
static int move_orbit(const orbit_t *o, int k, int d) {
  int orb, j;
  slot(k, &orb, &j);
  int page = page_of(k), base = page * PER_PAGE;
  int norb = orb + d;
  if (norb < 0 || norb > 2) {
    int np = page + d;
    if (np < 0 || np >= pages(o)) return k;
    base = np * PER_PAGE, norb = d > 0 ? 0 : 2;
  }
  int start = norb == 0 ? 0 : norb == 1 ? 3 : 7;
  int nk = base + start + NP_MIN(j, orbit_size[norb] - 1);
  if (nk >= o->n) nk = o->n - 1;
  return nk < base ? k : nk;
}

int sti_orbit(bool returning) {
  static orbit_t o;
  int keep_sel = returning ? o.sel : 0, keep_speed = returning ? o.speed : 1, keep_tilt = returning ? o.tilt : 0;
  memset(&o, 0, sizeof o);
  o.n = sti_orbit_items(o.name, o.fav, MAX_GAMES);
  o.sel = keep_sel < o.n ? keep_sel : 0;
  o.speed = sti_v2_cfg()->animations ? keep_speed : 0;
  o.tilt = keep_tilt;
  o.launch = -1;
  ui_init();
  v2_keys_t k;
  v2_keys_init(&k);
  uint32_t last = np_millis();
  for (;;) {
    uint32_t now = np_millis();
    o.t += (float)(now - last) / 1000.f * (float)speeds[o.speed];
    last = now;
    uint64_t p = v2_poll(&k);
#if STI_PACK
    if (v2_is_home(p) || (v2_is_back(p) && o.sel == 0)) return STI_QUIT;
#else
    if (sti_v2_pi_feed((p & V2_KB(eadk_key_pi)) != 0, now)) {
      sti_v2_set_env(STI_ENV_OS);
      return STI_V2_SWITCH_ENV;
    }
#endif
    if (p & V2_KB(eadk_key_toolbox)) return STI_ORBIT_CARDS;
    if (o.n) {
      int page = page_of(o.sel);
      if (p & V2_KB(eadk_key_left)) o.sel = (o.sel + o.n - 1) % o.n;
      if (p & V2_KB(eadk_key_right)) o.sel = (o.sel + 1) % o.n;
      if (p & V2_KB(eadk_key_up)) o.sel = move_orbit(&o, o.sel, -1);
      if (p & V2_KB(eadk_key_down)) o.sel = move_orbit(&o, o.sel, 1);
      if (v2_is_back(p) || v2_is_home(p)) o.sel = 0;
      if (page_of(o.sel) != page) o.t = 0; /* a new page: the planets start in place */
      if (p & V2_KB(eadk_key_shift)) {
        sti_orbit_fav(o.sel);
        o.n = sti_orbit_items(o.name, o.fav, MAX_GAMES);
      }
      if (v2_is_ok(p)) {
        /* take-off, then the game */
        uint32_t t0 = np_millis();
        bool anim = sti_v2_cfg()->animations;
        while (anim) {
          float u = (float)(np_millis() - t0) / 450.f;
          if (u >= 1) break;
          o.launch = u;
          ui_frame(orbit_scene, &o);
          np_sleep(10);
        }
        if (anim) {
          o.flash = true;
          ui_frame(orbit_scene, &o);
          np_sleep(90);
        }
        o.launch = -1, o.flash = false;
        int r = sti_orbit_open(o.sel);
        if (r != STI_ORBIT_NONE) return r;
        v2_keys_init(&k);
      }
    }
    int d = v2_digit(p);
    if (d == 2) o.speed = (o.speed + 1) % 3;
    if (d == 4) o.comet = now ? now : 1;
    if (d == 5) o.tilt = (o.tilt + 1) % 3;
    ui_frame(orbit_scene, &o);
    np_sleep(o.speed || o.comet ? 8 : 25);
    if (o.comet && now - o.comet > 1800) o.comet = 0;
  }
}
#endif
