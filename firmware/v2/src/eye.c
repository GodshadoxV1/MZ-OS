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
  /* the line, typed under the eye */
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

void mz_eye_play(int mode) {
  v2_keys_t k;
  v2_keys_init(&k);
  uint32_t start = np_millis();
  eye_t e;
  memset(&e, 0, sizeof e);
  uint32_t leaving = 0; /* switching on: when OK was pressed */
  for (;;) {
    int t = (int)(np_millis() - start);
    uint64_t p = v2_poll(&k);
    if (!eye_at(mode, t, &e)) break;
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
int mz_eye_watch(void) {
  v2_keys_t k;
  v2_keys_init(&k);
  uint32_t start = np_millis();
  eye_t e;
  memset(&e, 0, sizeof e);
  for (;;) {
    uint64_t p = v2_poll(&k);
    if (v2_is_home(p)) return STI_V2_QUIT;
    if (v2_is_back(p)) return STI_V2_BACK;
    eye_at(MZ_EYE_WATCH, (int)(np_millis() - start), &e);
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
  color_t strip[SCREEN_W * EYE_STRIP_H];
  color_t *saved = gfx_buf;
  gfx_buf = strip;
  gfx_strip_h = EYE_STRIP_H;
  mz_eye_play(mode);
  gfx_strip_h = STRIP_H;
  gfx_buf = saved;
}
#endif
