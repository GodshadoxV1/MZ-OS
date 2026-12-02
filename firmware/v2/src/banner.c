/* MZ V2 — Texte defilant: a text of your own scrolls across the screen, at the size, in the
 * colour and at the speed you choose (it replaces the Gallery on the home screen).
 *
 * The settings screen: Texte (typed with the keyboard, Alpha for letters, Shift for capitals),
 * Taille (1 to 9 times the title font), Couleur, Vitesse, and a preview. OK starts the
 * scrolling, full screen on black; Back comes back. Saved in the Python script mztexte.py. */
#include <string.h>
#include "sti_v2_ui.h"
#include "sys.h"

const uint8_t *np_file_read(const char *name, uint32_t *len);
bool np_file_write(const char *name, const void *data, uint32_t len);

#define SAVE_NAME "mztexte.py"
#define SIZE_MAX_ 9
enum { R_TEXT, R_SIZE, R_COLOR, R_SPEED, N_ROWS };

static const struct {
  const char *name;
  uint32_t rgb; /* 0: the colour of the OS (Centre de controle) */
} colors[] = {
    {"Blanc", 0xFFFFFF}, {"Rouge", 0xFF3B30}, {"Orange", 0xFF9500}, {"Jaune", 0xFFD60A},
    {"Vert", 0x34C759},  {"Cyan", 0x32D7F0},  {"Bleu", 0x0A84FF},   {"Violet", 0xBF5AF2},
    {"Rose", 0xFF5C93},  {"MZ", 0},
};
#define N_COLORS (int)(sizeof colors / sizeof colors[0])
static const struct {
  const char *name;
  int px_per_s;
} speeds[] = {{"Lente", 50}, {"Normale", 110}, {"Rapide", 220}, {"Tres rapide", 400}};
#define N_SPEEDS (int)(sizeof speeds / sizeof speeds[0])

typedef struct {
  v2_edit_t ed;
  int size, color, speed, row;
} banner_t;

static color_t text_color(const banner_t *b) {
  return colors[b->color].rgb ? gfx_rgb(colors[b->color].rgb) : sti_palette()->acc;
}
static const char *shown(const banner_t *b) { return b->ed.len ? b->ed.text : "MZ"; }

/* ------------------------------------------------------------------ file */
static int digit(const char *s, uint32_t n, const char *key, int max, int dflt) {
  uint32_t kl = (uint32_t)strlen(key);
  for (uint32_t i = 0; i + kl < n; i++)
    if ((i == 0 || s[i - 1] == '\n' || s[i - 1] == 0) && !strncmp(s + i, key, kl)) {
      int v = s[i + kl] - '0';
      return v >= 0 && v <= max ? v : dflt;
    }
  return dflt;
}

static void load(banner_t *b) {
  v2_edit_init(&b->ed, 36, true);
  b->size = 4, b->color = 0, b->speed = 1, b->row = 0;
  uint32_t n = 0;
  const char *s = (const char *)np_file_read(SAVE_NAME, &n);
  if (!s || !n) return;
  b->size = digit(s, n, "S=", SIZE_MAX_, 4);
  if (b->size < 1) b->size = 1;
  b->color = digit(s, n, "C=", N_COLORS - 1, 0);
  b->speed = digit(s, n, "V=", N_SPEEDS - 1, 1);
  for (uint32_t i = 0; i + 2 < n; i++) {
    if ((i && s[i - 1] != '\n' && s[i - 1] != 0) || s[i] != 'T' || s[i + 1] != '=') continue;
    for (uint32_t j = i + 2; j < n && s[j] != '\n' && s[j] && b->ed.len < b->ed.cap; j++) b->ed.text[b->ed.len++] = s[j];
    b->ed.text[b->ed.len] = 0;
    break;
  }
}

static void save(const banner_t *b) {
  char buf[96], *o = buf;
  *o++ = 0; /* Python's auto-import flag: off */
  o = v2_put(o, "# MZ : texte defilant (ne pas modifier)\nT=");
  o = v2_put(o, b->ed.text);
  o = v2_put(o, "\nS=");
  o = v2_put_uint(o, (uint32_t)b->size);
  o = v2_put(o, "\nC=");
  o = v2_put_uint(o, (uint32_t)b->color);
  o = v2_put(o, "\nV=");
  o = v2_put_uint(o, (uint32_t)b->speed);
  o = v2_put(o, "\n");
  np_file_write(SAVE_NAME, buf, (uint32_t)(o - buf) + 1);
}

/* ------------------------------------------------------------------ scrolling */
typedef struct {
  const banner_t *b;
  int x, width;
} scroll_t;

static int baseline(int size) {
  const np_font_t *f = &np_font_title;
  return SCREEN_H / 2 + (f->ascent - f->descent) * size / 2;
}

static void scroll_scene(void *ctx) {
  scroll_t *s = ctx;
  gfx_fill(0, gfx_y0, SCREEN_W, gfx_y1 - gfx_y0, 0);
  gfx_text_scaled(&np_font_title, s->x, baseline(s->b->size), shown(s->b), text_color(s->b), s->b->size);
}

static int run_scroll(const banner_t *b) {
  scroll_t s = {b, SCREEN_W, gfx_text_width(&np_font_title, shown(b)) * b->size};
  v2_keys_t k;
  v2_keys_init(&k);
  uint32_t start = np_millis();
  int last = -1;
  for (;;) {
    uint64_t p = v2_poll(&k);
    if (v2_is_home(p)) return STI_V2_QUIT;
    if (v2_is_back(p) || v2_is_ok(p)) return STI_V2_BACK;
    /* from the right edge to past the left one, then again */
    uint32_t span = (uint32_t)(SCREEN_W + s.width);
    int x = SCREEN_W - (int)(((np_millis() - start) * (uint32_t)speeds[b->speed].px_per_s / 1000) % span);
    if (x != last) {
      s.x = last = x;
      ui_frame(scroll_scene, &s);
    } else {
      np_sleep(4);
    }
  }
}

/* ------------------------------------------------------------------ settings */
#define ROW_H 24
#define ROW_STEP 27

static void banner_scene(void *ctx) {
  banner_t *b = ctx;
  const sti_palette_t *p = sti_palette();
  v2_background();
  v2_header("Texte defilant", NULL);
  int y = V2_HEAD_H + 6;
  if (y < gfx_y1 && y + 22 > gfx_y0) v2_edit_draw(&b->ed, 8, y, SCREEN_W - 16, b->row == R_TEXT);
  if (!b->ed.len && y < gfx_y1 && y + 22 > gfx_y0)
    gfx_text(&np_font_body, 16, y + 16, "Ecris ton texte", p->dim, 200);
  char v[16];
  v2_put_uint(v, (uint32_t)b->size);
  v2_row_badge(y + ROW_STEP, ROW_H, b->row == R_SIZE, 0x3E8BFF, "T", "Taille", v, true);
  v2_row_badge(y + 2 * ROW_STEP, ROW_H, b->row == R_COLOR, 0xFF6B9E, "C", "Couleur", colors[b->color].name, true);
  int sy = y + 2 * ROW_STEP;
  if (sy < gfx_y1 && sy + ROW_H > gfx_y0) {
    gfx_rrect(160, sy + 6, 12, 12, 4, text_color(b), 256);
    gfx_rrect_outline(160, sy + 6, 12, 12, 4, 1, RGB(255, 255, 255), 160);
  }
  v2_row_badge(y + 3 * ROW_STEP, ROW_H, b->row == R_SPEED, 0x22C08A, "V", "Vitesse", speeds[b->speed].name, true);
  /* preview: the start of the text at its size, on black */
  int py = y + 4 * ROW_STEP + 6, ph = SCREEN_H - 8 - py;
  /* a screen in a glowing frame, with a LIVE chip */
  gfx_shadow(8, py + 2, SCREEN_W - 16, ph, 10, 6, 110);
  gfx_rrect(8, py, SCREEN_W - 16, ph, 10, 0, 256);
  for (int k = 0; k < 4; k++) /* faint scanlines */
    for (int yy = py + 3 + k; yy < py + ph - 3; yy += 4)
      if (k == 0 && yy >= gfx_y0 && yy < gfx_y1) gfx_fill(12, yy, SCREEN_W - 24, 1, RGB(14, 14, 18));
  int size = b->size, h = (np_font_title.ascent + np_font_title.descent) * size;
  while (size > 1 && h > ph - 6) size--, h = (np_font_title.ascent + np_font_title.descent) * size;
  if (py + 2 < gfx_y1 && py + ph - 2 > gfx_y0)
    gfx_text_scaled(&np_font_title, 16, py + ph / 2 + (np_font_title.ascent - np_font_title.descent) * size / 2,
                    shown(b), text_color(b), size);
  gfx_rrect_outline(8, py, SCREEN_W - 16, ph, 10, 1, p->acc, 150);
  if (py + 14 > gfx_y0 && py + 2 < gfx_y1) {
    gfx_rrect(SCREEN_W - 58, py + 5, 44, 13, 6, RGB(220, 40, 60), 256);
    gfx_circle(SCREEN_W - 50, py + 11, 2, RGB(255, 255, 255), 256);
    gfx_text(&np_font_small, SCREEN_W - 45, py + 15, "LIVE", RGB(255, 255, 255), 256);
  }
}

int sti_v2_banner(void) {
  static banner_t b;
  load(&b);
  v2_keys_t k;
  v2_keys_init(&k);
  bool dirty = true;
  for (;;) {
    uint64_t p = v2_poll(&k);
    if (v2_is_home(p)) return STI_V2_QUIT;
    if (v2_is_back(p)) {
      save(&b);
      return STI_V2_BACK;
    }
    if (p & V2_KB(eadk_key_up)) b.row = (b.row + N_ROWS - 1) % N_ROWS, dirty = true;
    else if (p & V2_KB(eadk_key_down)) b.row = (b.row + 1) % N_ROWS, dirty = true;
    else if (v2_is_ok(p)) {
      save(&b);
      int r = run_scroll(&b);
      if (r == STI_V2_QUIT) return r;
      v2_keys_init(&k);
      dirty = true;
    } else if (b.row == R_TEXT) {
      if (p && v2_edit_feed(&b.ed, p, k.held)) dirty = true;
    } else {
      int d = (p & V2_KB(eadk_key_left)) ? -1 : (p & V2_KB(eadk_key_right)) ? 1 : 0;
      if (d) {
        if (b.row == R_SIZE) b.size = (b.size - 1 + d + SIZE_MAX_) % SIZE_MAX_ + 1;
        if (b.row == R_COLOR) b.color = (b.color + d + N_COLORS) % N_COLORS;
        if (b.row == R_SPEED) b.speed = (b.speed + d + N_SPEEDS) % N_SPEEDS;
        dirty = true;
      }
    }
    if (dirty) {
      ui_frame(banner_scene, &b);
      dirty = false;
    } else {
      np_sleep(12);
    }
  }
}
