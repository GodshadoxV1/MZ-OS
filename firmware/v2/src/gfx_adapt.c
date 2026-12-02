/* MZ V2 — graphics adaptation layer.
 *
 * The V2 draft had its own gfx_clear/gfx_text/gfx_fill that drew straight to
 * the screen: they clashed with the launcher's gfx_fill/gfx_text (same names,
 * other signatures), so the launcher could not link. Here the V2 screens draw
 * with the launcher's strip renderer instead (launcher/src/gfx.h), and this
 * file adds what they share: theme colours (with the accent of the Control
 * Center), header/footer/rows, hexagons, line glyphs, the wallpaper, modal
 * messages, the keyboard and the alphanumeric line editor. */
#include <string.h>
#include "sti_v2_ui.h"
#include "sys.h"

/* ------------------------------------------------------------------ keys */
void v2_keys_init(v2_keys_t *k) {
  k->held = eadk_keyboard_scan();
  k->next = 0;
}

#define V2_REPEAT (V2_ARROWS | V2_KB(eadk_key_backspace))

uint64_t v2_poll(v2_keys_t *k) {
  uint64_t s = eadk_keyboard_scan();
  uint32_t now = np_millis();
  uint64_t pressed = s & ~k->held;
  if (pressed) k->next = now + 380;
  else if ((s & V2_REPEAT) && (int32_t)(now - k->next) >= 0) {
    pressed = s & V2_REPEAT;
    k->next = now + 110;
  }
  k->held = s;
  return pressed;
}

bool v2_is_ok(uint64_t p) { return p & (V2_KB(eadk_key_ok) | V2_KB(eadk_key_exe)); }
bool v2_is_home(uint64_t p) { return p & (V2_KB(eadk_key_home) | V2_KB(eadk_key_on_off)); }
bool v2_is_back(uint64_t p) { return p & V2_KB(eadk_key_back); }

int v2_digit(uint64_t p) {
  static const uint8_t keys[10] = {eadk_key_zero, eadk_key_one, eadk_key_two,   eadk_key_three, eadk_key_four,
                                   eadk_key_five, eadk_key_six, eadk_key_seven, eadk_key_eight, eadk_key_nine};
  for (int i = 0; i < 10; i++)
    if (p & V2_KB(keys[i])) return i;
  return -1;
}

uint64_t v2_wait_press(v2_keys_t *k) {
  for (;;) {
    uint64_t p = v2_poll(k);
    if (p) return p;
    np_sleep(15);
  }
}

/* ------------------------------------------------------------------ accents */
static const struct {
  const char *name;
  uint32_t rgb;
} accents[STI_ACCENT_COUNT] = {
    {"Vert MZ", 0},        {"Orange", 0xFF9800}, {"Rose", 0xFF5C93},  {"Vert", 0x4CC86E}, {"Cyan", 0x22C7E0},
    {"Bleu", 0x4C7DFF},    {"Violet", 0xA66CFF}, {"Rouge", 0xF0503F}, {"Or", 0xF2C14E},  {"Blanc", 0xFFFFFF},
};

uint32_t sti_v2_accent_rgb(int a) { return a > 0 && a < STI_ACCENT_COUNT ? accents[a].rgb : 0; }
const char *sti_v2_accent_name(int a) { return a >= 0 && a < STI_ACCENT_COUNT ? accents[a].name : "?"; }
bool sti_v2_wallpaper_available(int w) {
  /* (Installation and MZ rotation were removed: only the two animated hands) */
  return w == STI_WALL_CHESS || w == STI_WALL_MZ_HANDS;
}
const char *sti_v2_wallpaper_name(int w) {
  return w == STI_WALL_INSTALL ? "Installation" : w == STI_WALL_MZ_ROTATION ? "MZ rotation"
       : w == STI_WALL_CHESS ? "Chess" : w == STI_WALL_MZ_HANDS ? "Mains MZ" : "?";
}

/* ------------------------------------------------------------------ text */
char *v2_put(char *o, const char *s) {
  while (*s) *o++ = *s++;
  *o = 0;
  return o;
}

char *v2_put_uint(char *o, uint32_t v) {
  char d[11];
  int n = 0;
  do d[n++] = (char)('0' + v % 10), v /= 10;
  while (v);
  while (n) *o++ = d[--n];
  *o = 0;
  return o;
}

char *v2_put_2(char *o, uint32_t v) {
  *o++ = (char)('0' + v / 10 % 10);
  *o++ = (char)('0' + v % 10);
  *o = 0;
  return o;
}

const char *v2_month_name(int m) {
  static const char *const n[12] = {"Janvier", "Fevrier", "Mars",      "Avril",   "Mai",      "Juin",
                                    "Juillet", "Aout",    "Septembre", "Octobre", "Novembre", "Decembre"};
  return m >= 1 && m <= 12 ? n[m - 1] : "?";
}

const char *v2_day_short(int wd) {
  static const char *const n[7] = {"Lu", "Ma", "Me", "Je", "Ve", "Sa", "Di"};
  return wd >= 0 && wd < 7 ? n[wd] : "?";
}

/* ------------------------------------------------------------------ pieces */
/* The V2 apps' backdrop, as a console: the background with a faint glow of the
 * accent at the top, every third row darker (scanlines), a sparse grid of dots. */
void v2_background(void) {
  const sti_palette_t *p = sti_palette();
  for (int y = gfx_y0; y < gfx_y1; y++) {
    int g = y < 90 ? (90 - y) / 30 : 0;
    color_t c = y % 3 == 2 && !p->light ? gfx_mix(p->bg, RGB(0, 0, 0), 10) : gfx_mix(p->bg, p->acc, g);
    gfx_fill(0, y, SCREEN_W, 1, c);
    if (y % 24 == 12)
      for (int x = 12; x < SCREEN_W; x += 24) gfx_fill(x, y, 1, 1, p->line);
  }
}

/* the HUD's corner brackets around (x, y, w, h) */
void v2_corners(int x, int y, int w, int h, int len, color_t c) {
  gfx_fill(x, y, len, 1, c);
  gfx_fill(x, y, 1, len, c);
  gfx_fill(x + w - len, y, len, 1, c);
  gfx_fill(x + w - 1, y, 1, len, c);
  gfx_fill(x, y + h - 1, len, 1, c);
  gfx_fill(x, y + h - len, 1, len, c);
  gfx_fill(x + w - len, y + h - 1, len, 1, c);
  gfx_fill(x + w - 1, y + h - len, 1, len, c);
}

void v2_battery(int x, int y, color_t c) {
  int level = np_battery_level();
  bool charging = np_battery_charging();
  gfx_rrect_outline(x, y, 19, 10, 3, 1, c, 220);
  gfx_fill(x + 19, y + 3, 2, 4, c);
  if (level < 0) {
    gfx_text_center(&np_font_small, x + 10, y + 9, "?", c, 220);
    return;
  }
  int w = level >= 3 ? 15 : level * 5;
  color_t fill = charging ? RGB(76, 200, 110) : level <= 0 ? RGB(240, 80, 70) : c;
  if (w > 0) gfx_rrect(x + 2, y + 2, w, 6, 2, fill, 256);
}

/* The title bar of an app, as a console: "> TITLE" with a blinking cursor, a line
 * fading out to the right, the time and the battery (or the given text) on the right,
 * and the HUD's corners around the screen. */
void v2_header(const char *title, const char *right) {
  const sti_palette_t *p = sti_palette();
  v2_corners(2, 2, SCREEN_W - 4, SCREEN_H - 4, 10, p->line);
  if (gfx_y0 >= V2_HEAD_H) return;
  char t[40], *o = t;
  *o++ = '>';
  *o++ = ' ';
  for (const char *c = title; *c && o < t + sizeof t - 2; c++) *o++ = (*c >= 'a' && *c <= 'z') ? (char)(*c - 32) : *c;
  *o = 0;
  /* a soft glow behind the title, as on a cathode-ray screen */
  if (!p->light) {
    gfx_text(&np_font_small, 11, 18, t, p->text, 50);
    gfx_text(&np_font_small, 13, 18, t, p->text, 50);
    gfx_text(&np_font_small, 12, 17, t, p->text, 40);
  }
  int tx = gfx_text(&np_font_small, 12, 18, t, p->text, 256);
  if ((np_millis() / 500) & 1) gfx_fill(tx + 2, 9, 5, 10, p->text);
  for (int x = 0; x < SCREEN_W - 20; x += 4)
    gfx_fill(10 + x, V2_HEAD_H - 2, 4, 1, gfx_mix(p->text, p->bg, x * 32 / (SCREEN_W - 20)));
  if (right) {
    gfx_text_right(&np_font_small, SCREEN_W - 12, 18, right, p->dim, 256);
    return;
  }
  v2_battery(SCREEN_W - 34, 9, p->dim);
  sti_datetime_t d = sti_v2_now();
  if (d.valid) {
    char hm[8], *h = v2_put_2(hm, (uint32_t)d.hour);
    *h++ = ':';
    v2_put_2(h, (uint32_t)d.minute);
    gfx_text_right(&np_font_small, SCREEN_W - 42, 18, hm, p->dim, 256);
  }
}

/* (no more key hints at the bottom of the apps) */
void v2_footer(const char *hint) { (void)hint; }

/* The home screen's caption: the selected cell's description, without a bar */
void v2_caption(const char *text) {
  if (gfx_y1 <= V2_FOOT_Y) return;
  gfx_text_center(&np_font_small, SCREEN_W / 2 + 1, V2_FOOT_Y + 14, text, RGB(0, 0, 0), 200);
  gfx_text_center(&np_font_small, SCREEN_W / 2, V2_FOOT_Y + 13, text, sti_palette()->dim, 256);
}

void v2_panel(int x, int y, int w, int h, int r) {
  const sti_palette_t *p = sti_palette();
  gfx_rrect(x, y, w, h, r < 4 ? r : 4, gfx_mix(p->bg, p->text, 3), 256);
  v2_corners(x, y, w, h, 6, p->dim);
}

/* A row of a list, as in MZ Tools: the selected one in a band of the colour fading
 * to the right, a solid edge and the HUD's corners; the others as plain text. */
void v2_row(int y, int h, bool sel, const char *label, const char *value, bool arrows) {
  if (y - 3 >= gfx_y1 || y + h + 3 <= gfx_y0) return;
  const sti_palette_t *p = sti_palette();
  if (sel) {
    for (int x = 0; x < SCREEN_W - 24; x += 6)
      gfx_fill(12 + x, y, 6, h, gfx_mix(p->bg, p->text, 10 - x * 10 / (SCREEN_W - 24)));
    gfx_fill(12, y, 3, h, p->text);
    v2_corners(10, y - 2, SCREEN_W - 20, h + 4, 5, p->text);
  } else {
    for (int x = 22; x < SCREEN_W - 22; x += 3) gfx_fill(x, y + h, 1, 1, p->line);
  }
  color_t fg = sel ? RGB(255, 255, 255) : p->text;
  int base = y + h / 2 + 4;
  gfx_text(&np_font_small, 22, base, label, fg, 256);
  if (!value) return;
  if (arrows) {
    char v[40], *o = v2_put(v, "< ");
    o = v2_put(o, value);
    v2_put(o, " >");
    gfx_text_right(&np_font_small, SCREEN_W - 20, base, v, sel ? fg : p->dim, 256);
  } else {
    gfx_text_right(&np_font_small, SCREEN_W - 20, base, value, sel ? fg : p->dim, 256);
  }
}

/* A row with its index before the label, as "01" (the badge's text; its colour is
 * not used in the hacker look) */
void v2_row_badge(int y, int h, bool sel, uint32_t badge_rgb, const char *badge, const char *label, const char *value,
                  bool arrows) {
  (void)badge_rgb;
  if (y - 3 >= gfx_y1 || y + h + 3 <= gfx_y0) return;
  v2_row(y, h, sel, "", value, arrows);
  const sti_palette_t *p = sti_palette();
  int base = y + h / 2 + 4;
  if (badge && badge[0]) {
    char b[8], *o = b;
    if (badge[1] == 0 && badge[0] >= '0' && badge[0] <= '9') *o++ = '0';
    v2_put(o, badge);
    gfx_text(&np_font_small, 22, base, b, sel ? p->text : p->dim, 256);
  }
  gfx_text(&np_font_small, 46, base, label, sel ? RGB(255, 255, 255) : p->text, 256);
}

/* Pointy-top hexagon of circumradius r, anti-aliased on its slanted edges. */
void v2_hex(int cx, int cy, int r, color_t c, int a) {
  float hw = r * 0.8660254f;
  int y0 = NP_MAX(cy - r, gfx_y0), y1 = NP_MIN(cy + r, gfx_y1);
  for (int y = y0; y < y1; y++) {
    float dy = (float)y + 0.5f - (float)cy;
    if (dy < 0) dy = -dy;
    float half = dy <= r * 0.5f ? hw : hw * (r - dy) / (r * 0.5f);
    if (half <= 0) continue;
    int ih = (int)half;
    float frac = half - (float)ih;
    if (ih > 0) gfx_fill_alpha(cx - ih, y, 2 * ih, 1, c, a);
    int fa = (int)(frac * (float)a);
    if (fa > 8) {
      gfx_fill_alpha(cx - ih - 1, y, 1, 1, c, fa);
      gfx_fill_alpha(cx + ih, y, 1, 1, c, fa);
    }
  }
}

void v2_line(int x0, int y0, int x1, int y1, int t, color_t c) {
  int dx = x1 - x0, dy = y1 - y0;
  int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
  int steps = NP_MAX(adx, ady) * 2;
  if (steps == 0) steps = 1;
  int lo = t / 2;
  for (int i = 0; i <= steps; i++) {
    int x = x0 + dx * i / steps, y = y0 + dy * i / steps;
    if (y + t - lo < gfx_y0 || y - lo >= gfx_y1) continue;
    gfx_fill(x - lo, y - lo, t, t, c);
  }
}

/* ring of outer radius r and thickness t, anti-aliased */
static void ring(int cx, int cy, int r, int t, color_t c) {
  int y0 = NP_MAX(cy - r - 1, gfx_y0), y1 = NP_MIN(cy + r + 1, gfx_y1);
  float ro = (float)r, ri = (float)(r - t);
  for (int y = y0; y < y1; y++) {
    float fy = (float)y + 0.5f - (float)cy;
    for (int x = cx - r - 1; x <= cx + r; x++) {
      float fx = (float)x + 0.5f - (float)cx;
      float d2 = fx * fx + fy * fy;
      if (d2 > (ro + 1) * (ro + 1) || d2 < (ri - 1) * (ri - 1)) continue;
      /* distance to the ring's band, approximated through d2 */
      float d = d2 > ro * ro ? (d2 - ro * ro) / (2 * ro) : d2 < ri * ri ? (ri * ri - d2) / (2 * (ri > 1 ? ri : 1)) : 0;
      int a = d <= 0 ? 256 : d >= 1 ? 0 : (int)((1 - d) * 256);
      if (a > 0 && x >= 0 && x < SCREEN_W) gfx_fill_alpha(x, y, 1, 1, c, a);
    }
  }
}

void v2_glyph(int id, int cx, int cy, color_t c) {
  switch (id) {
    case V2_GLYPH_GAMES:
      gfx_rrect_outline(cx - 14, cy - 8, 28, 16, 8, 2, c, 256);
      v2_line(cx - 9, cy, cx - 3, cy, 2, c);
      v2_line(cx - 6, cy - 3, cx - 6, cy + 3, 2, c);
      gfx_circle(cx + 5, cy + 2, 2, c, 256);
      gfx_circle(cx + 9, cy - 2, 2, c, 256);
      break;
    case V2_GLYPH_STAR: {
      int px[10], py[10];
      static const int8_t sx[10] = {0, 4, 13, 6, 8, 0, -8, -6, -13, -4};
      static const int8_t sy[10] = {-13, -4, -4, 3, 12, 7, 12, 3, -4, -4};
      for (int i = 0; i < 10; i++) px[i] = cx + sx[i], py[i] = cy + sy[i];
      for (int i = 0; i < 10; i++) v2_line(px[i], py[i], px[(i + 1) % 10], py[(i + 1) % 10], 2, c);
      break;
    }
    case V2_GLYPH_AI:
      gfx_rrect_outline(cx - 9, cy - 9, 18, 18, 4, 2, c, 256);
      for (int i = -4; i <= 4; i += 4) {
        v2_line(cx + i, cy - 13, cx + i, cy - 10, 2, c);
        v2_line(cx + i, cy + 10, cx + i, cy + 13, 2, c);
        v2_line(cx - 13, cy + i, cx - 10, cy + i, 2, c);
        v2_line(cx + 10, cy + i, cx + 13, cy + i, 2, c);
      }
      gfx_rrect(cx - 4, cy - 4, 8, 8, 2, c, 256);
      break;
    case V2_GLYPH_APPS:
      for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) gfx_rrect_outline(cx - 11 + i * 12, cy - 11 + j * 12, 10, 10, 3, 2, c, 256);
      break;
    case V2_GLYPH_CLOCK:
      ring(cx, cy, 13, 2, c);
      v2_line(cx, cy, cx, cy - 8, 2, c);
      v2_line(cx, cy, cx + 6, cy + 3, 2, c);
      break;
    case V2_GLYPH_CALENDAR:
      gfx_rrect_outline(cx - 12, cy - 9, 24, 21, 4, 2, c, 256);
      gfx_fill(cx - 11, cy - 8, 22, 5, c);
      v2_line(cx - 6, cy - 13, cx - 6, cy - 9, 2, c);
      v2_line(cx + 6, cy - 13, cx + 6, cy - 9, 2, c);
      for (int j = 0; j < 2; j++)
        for (int i = 0; i < 3; i++) gfx_fill(cx - 7 + i * 6, cy + 1 + j * 5, 3, 3, c);
      break;
    case V2_GLYPH_TEXT: /* a line of text and an arrow: the text scrolls to the left */
      gfx_rrect_outline(cx - 13, cy - 10, 26, 20, 4, 2, c, 256);
      v2_line(cx - 4, cy - 5, cx + 6, cy - 5, 2, c);
      v2_line(cx + 1, cy - 5, cx + 1, cy + 2, 2, c);
      v2_line(cx - 8, cy + 5, cx + 8, cy + 5, 2, c);
      v2_line(cx - 8, cy + 5, cx - 5, cy + 2, 2, c);
      v2_line(cx - 8, cy + 5, cx - 5, cy + 8, 2, c);
      break;
    case V2_GLYPH_TERMINAL:
      gfx_rrect_outline(cx - 13, cy - 10, 26, 20, 4, 2, c, 256);
      v2_line(cx - 8, cy - 4, cx - 4, cy, 2, c);
      v2_line(cx - 4, cy, cx - 8, cy + 4, 2, c);
      v2_line(cx - 1, cy + 5, cx + 7, cy + 5, 2, c);
      break;
    case V2_GLYPH_CONTROL:
      v2_line(cx - 12, cy - 6, cx + 12, cy - 6, 2, c);
      v2_line(cx - 12, cy + 6, cx + 12, cy + 6, 2, c);
      ring(cx - 4, cy - 6, 4, 2, c);
      ring(cx + 5, cy + 6, 4, 2, c);
      break;
    case V2_GLYPH_INFO:
      ring(cx, cy, 13, 2, c);
      gfx_fill(cx - 1, cy - 2, 3, 9, c);
      gfx_fill(cx - 1, cy - 7, 3, 3, c);
      break;
    case V2_GLYPH_FILES:
      gfx_rrect_outline(cx - 10, cy - 13, 20, 26, 3, 2, c, 256);
      v2_line(cx + 3, cy - 13, cx + 10, cy - 6, 2, c);
      v2_line(cx + 3, cy - 13, cx + 3, cy - 6, 2, c);
      v2_line(cx + 3, cy - 6, cx + 10, cy - 6, 2, c);
      v2_line(cx - 6, cy, cx + 6, cy, 2, c);
      v2_line(cx - 6, cy + 5, cx + 6, cy + 5, 2, c);
      break;
    case V2_GLYPH_MATHS:
      gfx_rrect_outline(cx - 11, cy - 13, 22, 26, 4, 2, c, 256);
      gfx_fill(cx - 7, cy - 9, 14, 6, c);
      for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) gfx_fill(cx - 7 + i * 6, cy + 1 + j * 4, 3, 2, c);
      break;
    case V2_GLYPH_LOCK:
      gfx_rrect(cx - 10, cy - 2, 20, 15, 4, c, 256);
      v2_line(cx - 6, cy - 2, cx - 6, cy - 7, 2, c);
      v2_line(cx + 6, cy - 2, cx + 6, cy - 7, 2, c);
      v2_line(cx - 6, cy - 7, cx - 3, cy - 11, 2, c);
      v2_line(cx + 6, cy - 7, cx + 3, cy - 11, 2, c);
      v2_line(cx - 3, cy - 11, cx + 3, cy - 11, 2, c);
      break;
    default:
      break;
  }
}

/* ------------------------------------------------------------------ wallpaper */
static const unsigned char install_art[] = {
#include "install_wallpaper.inc"
  3 /* Installer's default wallpaper: 0 = STIMG, 1 = rotating MZ, 2 = Chess, 3 = Mains MZ. */
};
/* The installer can replace this resource in its private copy of the DFU. */
static const volatile unsigned char *const art = install_art + 16;
uint8_t sti_install_wallpaper_default(void) {
  int mode = art[32 + 9600 + 16];
  /* modes 0 (image) and 1 (rotating MZ) are no longer offered: Mains MZ instead */
  return mode == 2 ? STI_WALL_CHESS : STI_WALL_MZ_HANDS;
}

uint32_t sti_install_wallpaper_id(void) {
  uint32_t hash = 2166136261u;
  for (int i = 0; i < 32 + 9600; i++) hash = (hash ^ art[i]) * 16777619u;
  if (sti_install_wallpaper_default() == STI_WALL_MZ_ROTATION) hash ^= 0x40000000u;
  if (sti_install_wallpaper_default() == STI_WALL_CHESS) hash ^= 0x20000000u;
  if (sti_install_wallpaper_default() == STI_WALL_MZ_HANDS) hash ^= 0x60000000u;
  return hash & 0x7fffffffu;
}

static void draw_install_wallpaper(void) {
  color_t colors[16];
  for (int i = 0; i < 16; i++)
    colors[i] = gfx_mix((color_t)((art[2*i] << 8) | art[2*i+1]), gfx_rgb(0x12141a), 14);
  for (int y = gfx_y0; y < gfx_y1; y++) {
    color_t *dst = gfx_buf + (y - gfx_y0) * SCREEN_W;
    for (int x = 0; x < SCREEN_W; x += 4) {
      unsigned char pair = art[32 + (y / 2) * 80 + x / 4];
      dst[x] = dst[x+1] = colors[pair >> 4];
      dst[x+2] = dst[x+3] = colors[pair & 15];
    }
  }
}
/* Nothing to prepare any more: the wallpapers are in flash (the Gallery's image wallpaper
 * was removed). Kept for the screens that call them. */
void v2_wallpaper_prepare(void) {}
void v2_wallpaper_invalidate(void) {}

/* ------------------------------------------------------------------ Chess */
#include "chess_wallpaper.inc"

/* One row of spans (see userland/tools/make_chess_wallpaper.py) into the strip. */
static void chess_row(const uint8_t *r, color_t *dst) {
  int n = *r++;
  while (n--) {
    int x = r[0] | (r[1] << 8), len = r[2];
    r += 3;
    color_t *d = dst + x;
    for (int i = 0; i < len; i++) d[i] = chess_palette[r[i]];
    r += len;
  }
}

/* The hands, still, and the pawn (or the MZ logo) turned by step / CHESS_STEPS of a turn
 * around its middle, in the middle of a black screen. The sprite is stored once, upright, at
 * twice the screen's scale: each pixel of its disc takes the sprite's pixel it comes from
 * (Q14 sine table). */
static void draw_chess(int step, bool logo) {
  const uint8_t *spr = logo ? chess_logo : chess_pawn;
  const int sw = logo ? LOGO_SW : CHESS_SW, sh = logo ? LOGO_SH : CHESS_SH, rad = logo ? LOGO_R : CHESS_R;
  gfx_fill(0, gfx_y0, SCREEN_W, gfx_y1 - gfx_y0, 0);
  step = ((step % CHESS_STEPS) + CHESS_STEPS) % CHESS_STEPS;
  int32_t sn = chess_sin[step], cs = chess_sin[(step + CHESS_STEPS / 4) % CHESS_STEPS];
  int y0 = NP_MAX(gfx_y0, CHESS_Y), y1 = NP_MIN(gfx_y1, CHESS_Y + CHESS_H);
  for (int y = y0; y < y1; y++) {
    color_t *dst = gfx_buf + (y - gfx_y0) * SCREEN_W;
    int by = y - CHESS_Y;
    chess_row(chess_hands + chess_rows[by], dst);
    int dy = by - CHESS_CY;
    if (dy < -rad || dy > rad) continue;
    for (int dx = -rad; dx <= rad; dx++) {
      int sx = ((cs * dx + sn * dy) >> 13) + sw / 2;
      int sy = ((-sn * dx + cs * dy) >> 13) + sh / 2;
      if (sx < 0 || sx >= sw || sy < 0 || sy >= sh) continue;
      uint8_t c = spr[sy * sw + sx];
      if (c) dst[CHESS_CX + dx] = chess_palette[c];
    }
  }
}
int sti_v2_chess_frames(void) { return CHESS_STEPS; }
int sti_v2_chess_frame_ms(void) { return CHESS_STEP_MS; }

/* One revolution is 64 frames. The logo fits beside the middle row of apps. */
static int logo_sine(int frame) {
  static const uint16_t quarter[] = {0, 25, 50, 74, 98, 121, 142, 162, 181, 198, 213, 226, 237, 245, 251, 255, 256};
  int i = frame & 31;
  int value = quarter[i <= 16 ? i : 32 - i];
  return frame & 32 ? -value : value;
}

static void draw_mz_rotation(int frame, color_t ink) {
  const int cx = 40, cy = 112;
  gfx_fill(0, gfx_y0, SCREEN_W, gfx_y1 - gfx_y0, 0);
  if (gfx_y1 < cy - 34 || gfx_y0 > cy + 34) return;
  static const int8_t vertices[][2] = {
    {-28, 12}, {-28, -12}, {-16, 2}, {-4, -12}, {-4, 12}, /* M */
    {4, -12}, {28, -12}, {4, 12}, {28, 12}                 /* Z */
  };
  int c = logo_sine(frame + 16), s = logo_sine(frame);
  int last_x = 0, last_y = 0;
  for (int i = 0; i < (int)(sizeof vertices / sizeof vertices[0]); i++) {
    int x = cx + (vertices[i][0] * c - vertices[i][1] * s) / 256;
    int y = cy + (vertices[i][0] * s + vertices[i][1] * c) / 256;
    if (i != 0 && i != 5) v2_line(last_x, last_y, x, y, 4, ink);
    last_x = x;
    last_y = y;
  }
}

/* frame: the animation's step (MZ rotation: 0..63, Chess: 0..CHESS_STEPS-1, the pawn's angle) */
void v2_wallpaper(int frame) {
  const sti_palette_t *p = sti_palette();
  switch (sti_v2_cfg()->wallpaper) {
    case STI_WALL_MZ_ROTATION:
      draw_mz_rotation(frame, gfx_mix(0xffff, p->acc, 18));
      return;
    case STI_WALL_CHESS:
    case STI_WALL_MZ_HANDS:
      draw_chess(frame, sti_v2_cfg()->wallpaper == STI_WALL_MZ_HANDS);
      return;
    default:
      draw_install_wallpaper();
      return;
  }
}

/* ------------------------------------------------------------------ modals */
typedef struct {
  const char *title, *l1, *l2;
  bool ask;
} modal_t;

static void modal_scene(void *ctx) {
  modal_t *m = ctx;
  const sti_palette_t *p = sti_palette();
  v2_background();
  int x = 24, y = 56, w = SCREEN_W - 48, h = 128;
  gfx_rrect(x, y, w, h, 4, gfx_mix(p->bg, p->text, 3), 250);
  v2_corners(x, y, w, h, 8, p->text);
  char t[48], *o = v2_put(t, "[ ");
  for (const char *c = m->title; *c && o < t + 40; c++) *o++ = (*c >= 'a' && *c <= 'z') ? (char)(*c - 32) : *c;
  v2_put(o, " ]");
  gfx_text_center(&np_font_small, SCREEN_W / 2, y + 22, t, p->text, 256);
  for (int i = 0; i < w - 32; i += 3) gfx_fill(x + 16 + i, y + 32, 1, 1, p->dim);
  int b = gfx_paragraph(&np_font_small, SCREEN_W / 2, y + 52, w - 32, 13, m->l1, RGB(255, 255, 255), 256);
  if (m->l2) gfx_paragraph(&np_font_small, SCREEN_W / 2, b + 4, w - 32, 13, m->l2, p->dim, 256);
  if (m->ask) {
    gfx_text_center(&np_font_small, x + w / 4, y + h - 12, "[ CONFIRMER ]", p->text, 256);
    gfx_text_center(&np_font_small, x + 3 * w / 4, y + h - 12, "[ ANNULER ]", p->dim, 256);
  } else {
    gfx_text_center(&np_font_small, SCREEN_W / 2, y + h - 12, "[ FERMER ]", p->text, 256);
  }
}

static bool modal(const char *title, const char *l1, const char *l2, bool ask) {
  modal_t m = {title, l1, l2, ask};
  v2_keys_t k;
  v2_keys_init(&k);
  ui_frame(modal_scene, &m);
  for (;;) {
    uint64_t p = v2_wait_press(&k);
    if (v2_is_ok(p)) return true;
    if (v2_is_back(p) || v2_is_home(p)) return false;
  }
}

bool v2_confirm(const char *title, const char *l1, const char *l2) { return modal(title, l1, l2, true); }
void v2_message(const char *title, const char *l1, const char *l2) { modal(title, l1, l2, false); }

/* ------------------------------------------------------------------ line editor */
/* NumWorks keyboard. Alpha mode: the letters printed on the keys (a = exp ...
 * z = +), "-" on minus, a space on 0, "." on the dot; Shift held: capitals.
 * Digit mode: digits and the operators. Alpha once: the next key only;
 * Alpha twice: alpha lock; Alpha again: digits. */
char v2_key_char(uint64_t p, bool alpha, bool shift) {
  static const uint8_t letter_keys[26] = {
      eadk_key_exp,    eadk_key_ln,     eadk_key_log,  eadk_key_imaginary,        eadk_key_comma,
      eadk_key_power,  eadk_key_sine,   eadk_key_cosine, eadk_key_tangent,        eadk_key_pi,
      eadk_key_sqrt,   eadk_key_square, eadk_key_seven,  eadk_key_eight,          eadk_key_nine,
      eadk_key_left_parenthesis, eadk_key_right_parenthesis, eadk_key_four, eadk_key_five, eadk_key_six,
      eadk_key_multiplication, eadk_key_division, eadk_key_one, eadk_key_two, eadk_key_three, eadk_key_plus};
  if (alpha) {
    for (int i = 0; i < 26; i++)
      if (p & V2_KB(letter_keys[i])) return (char)((shift ? 'A' : 'a') + i);
    if (p & V2_KB(eadk_key_minus)) return '-';
    if (p & V2_KB(eadk_key_zero)) return ' ';
    if (p & V2_KB(eadk_key_dot)) return '.';
    return 0;
  }
  int d = v2_digit(p);
  if (d >= 0) return (char)('0' + d);
  static const struct {
    uint8_t key;
    char c;
  } ops[] = {{eadk_key_dot, '.'},   {eadk_key_minus, '-'},          {eadk_key_plus, '+'},
             {eadk_key_multiplication, '*'}, {eadk_key_division, '/'}, {eadk_key_left_parenthesis, '('},
             {eadk_key_right_parenthesis, ')'}, {eadk_key_comma, ','}, {eadk_key_power, '^'}};
  for (unsigned i = 0; i < sizeof ops / sizeof ops[0]; i++)
    if (p & V2_KB(ops[i].key)) return ops[i].c;
  return 0;
}

void v2_edit_init(v2_edit_t *e, int cap, bool alpha_lock) {
  memset(e, 0, sizeof *e);
  e->cap = cap < (int)sizeof e->text - 1 ? cap : (int)sizeof e->text - 1;
  e->alpha_lock = alpha_lock;
}

bool v2_edit_feed(v2_edit_t *e, uint64_t p, uint64_t held) {
  if (p & V2_KB(eadk_key_alpha)) {
    if (e->alpha_lock) e->alpha_lock = false, e->alpha_once = false;
    else if (e->alpha_once) e->alpha_lock = true, e->alpha_once = false;
    else e->alpha_once = true;
    return true;
  }
  if (p & V2_KB(eadk_key_backspace)) {
    if (!e->len) return false;
    e->text[--e->len] = 0;
    return true;
  }
  char ch = v2_key_char(p, e->alpha_lock || e->alpha_once, (held & V2_KB(eadk_key_shift)) != 0);
  if (!ch) return false;
  e->alpha_once = false;
  if (e->len >= e->cap) return true;
  e->text[e->len++] = ch;
  e->text[e->len] = 0;
  return true;
}

void v2_edit_draw(const v2_edit_t *e, int x, int y, int w, bool focused) {
  const sti_palette_t *p = sti_palette();
  gfx_fill(x, y, w, 22, gfx_mix(p->bg, p->text, focused ? 4 : 2));
  if (focused) v2_corners(x, y, w, 22, 5, p->text);
  int tx = gfx_text(&np_font_small, x + 8, y + 15, "$", p->dim, 256);
  tx = gfx_text(&np_font_small, tx + 5, y + 15, e->text, RGB(255, 255, 255), 256);
  if (focused && (np_millis() / 450) % 2 == 0) gfx_fill(tx + 1, y + 5, 6, 12, p->text);
  const char *mode = e->alpha_lock ? "abc" : e->alpha_once ? "a" : "123";
  char m[12], *o = v2_put(m, "[");
  o = v2_put(o, mode);
  v2_put(o, "]");
  gfx_text_right(&np_font_small, x + w - 6, y + 15, m, e->alpha_lock || e->alpha_once ? p->text : p->dim, 256);
}
