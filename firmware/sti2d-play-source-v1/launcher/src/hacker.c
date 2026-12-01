/* MZ Play as a terminal: the games are files of /jeux, in white phosphor on black.
 *
 * The look comes from HACKER-OS by derim00 (github.com/derim00/hacker-os, CC BY-NC-SA 4.0), a
 * terminal home screen for the calculator; this is MZ's own drawing of it, only for choosing a
 * game, in white instead of green. Left: the games as files ("tetris.exe"), the chosen one on
 * a white bar. Right: the target, its initial behind scanlines, its name, its tagline and a
 * PID. Below: the prompt, "root@mzplay:~# ./tetris.exe" and a blinking cursor. Opening plays a
 * short code rain; OK types "sudo ./tetris.exe", the password, a progress bar, then
 * "ACCES AUTORISE", and the game starts.
 *
 * Keys: Up/Down a game, Left/Right a page, OK/EXE start it, Shift favourite, Toolbox the cards
 * of MZ Play (Matrices IA, Jeux, Favoris, Parametres), Back or Home leave: in MZ (STI_USERLAND,
 * pi pi from MZ's home) back to MZ's home; in the pack app (STI_PACK) out of the app, which
 * is MZ's home again. */
#include <string.h>
#include "ui.h"
#include "sti2d.h"
#include "sti2d_v2.h"
#include "sti_v2_ui.h"

#if STI_USERLAND || STI_PACK
#define MAX_GAMES (STI_MAX_APPS + 40)
#define ROWS 9
#define ROW_H 17
#define LIST_Y 24
#define PANEL_X 190

typedef struct {
  const char *name[MAX_GAMES];
  bool fav[MAX_GAMES];
  int n, sel;
  uint32_t start; /* when the screen opened (code rain) */
  int launch_ms;  /* the launch sequence: -1, else its time */
} hack_t;

static color_t white(void) { return gfx_rgb(0xEDEDED); }
static color_t dim(void) { return gfx_rgb(0x8E8E8E); }
static color_t faint(void) { return gfx_rgb(0x2E2E2E); }

/* "Pac-Man" -> "pac-man.exe" (14 letters at most) */
static void file_name(const char *name, char *out) {
  int n = 0;
  for (const char *s = name; *s && n < 14; s++) {
    char c = *s;
    if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    if (c == ' ') c = '_';
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') out[n++] = c;
  }
  if (!n) out[n++] = 'x';
  strcpy(out + n, ".exe");
}

static char *put(char *o, const char *s) {
  while (*s) *o++ = *s++;
  *o = 0;
  return o;
}
static char *put_uint(char *o, unsigned v) {
  char t[12];
  int n = 0;
  do t[n++] = (char)('0' + v % 10), v /= 10; while (v);
  while (n) *o++ = t[--n];
  *o = 0;
  return o;
}

static uint32_t rnd(uint32_t x) {
  x ^= x << 13, x ^= x >> 17, x ^= x << 5;
  return x;
}

static void scanlines(void) {
  for (int y = gfx_y0 + (gfx_y0 & 1); y < gfx_y1; y += 2) gfx_fill_alpha(0, y, SCREEN_W, 1, 0, 45);
}

/* falling columns of characters, for t ms */
static void rain(uint32_t t, int alpha) {
  static const char glyphs[] = "0123456789ABCDEF<>/#$%&*+=?";
  for (int col = 0; col < 32; col++) {
    uint32_t h = rnd((uint32_t)col * 2654435761u + 7);
    int speed = 90 + (int)(h % 140), head = (int)(t * (uint32_t)speed / 1000) - (int)(h >> 8) % 120;
    for (int k = 0; k < 9; k++) {
      int y = head - k * 13;
      if (y < 10 || y > SCREEN_H + 10 || y - 10 >= gfx_y1 || y < gfx_y0) continue;
      char c[2] = {glyphs[rnd(h + (uint32_t)k * 31 + t / 90) % (sizeof glyphs - 1)], 0};
      gfx_text_center(&np_font_small, col * 10 + 5, y, c, k ? dim() : white(), alpha * (9 - k) / 9);
    }
  }
}

/* ------------------------------------------------------------------ the screen */
static void top_bar(const hack_t *h) {
  if (gfx_y0 >= 20) return;
  gfx_text(&np_font_small, 6, 13, "root@mzplay  /jeux", white(), 256);
  char t[24], *o = t;
  int pages = h->n ? (h->n + ROWS - 1) / ROWS : 1;
  o = put_uint(o, (unsigned)h->n);
  o = put(o, h->n == 1 ? " fichier  " : " fichiers  ");
  o = put_uint(o, (unsigned)(h->sel / ROWS + 1));
  o = put(o, "/");
  put_uint(o, (unsigned)pages);
  gfx_text_right(&np_font_small, SCREEN_W - 6, 13, t, dim(), 256);
  gfx_fill(0, 19, SCREEN_W, 1, faint());
}

static void list(const hack_t *h) {
  int first = h->sel / ROWS * ROWS;
  for (int i = 0; i < ROWS && first + i < h->n; i++) {
    int k = first + i, y = LIST_Y + i * ROW_H;
    if (y >= gfx_y1 || y + ROW_H <= gfx_y0) continue;
    char f[24];
    file_name(h->name[k], f);
    bool sel = k == h->sel;
    if (sel) gfx_fill(4, y, PANEL_X - 12, ROW_H - 2, white());
    color_t c = sel ? 0 : white();
    gfx_text(&np_font_small, 8, y + 11, sel ? ">" : " ", c, 256);
    gfx_text(&np_font_small, 18, y + 11, f, c, 256);
    if (h->fav[k]) gfx_text_right(&np_font_small, PANEL_X - 12, y + 11, "*fav", sel ? 0 : dim(), 256);
  }
  if (!h->n && LIST_Y < gfx_y1) {
    gfx_text(&np_font_small, 8, LIST_Y + 11, "ls: /jeux est vide", white(), 256);
    gfx_text(&np_font_small, 8, LIST_Y + 28, "installe des jeux avec", dim(), 256);
    gfx_text(&np_font_small, 8, LIST_Y + 42, "l'installateur MZ", dim(), 256);
  }
  gfx_fill(PANEL_X - 4, 22, 1, 156, faint());
}

static void target(const hack_t *h) {
  const int x = PANEL_X + 4, w = SCREEN_W - x - 6;
  gfx_text(&np_font_small, x, 33, "[ CIBLE ]", dim(), 256);
  if (!h->n) return;
  int k = h->sel, bx = x + (w - 62) / 2, by = 40;
  /* the initial, big, behind scanlines */
  gfx_rrect_outline(bx, by, 62, 52, 4, 1, white(), 256);
  char ini[2] = {h->name[k][0], 0};
  if (ini[0] >= 'a' && ini[0] <= 'z') ini[0] = (char)(ini[0] - 32);
  int iw = gfx_text_width(&np_font_title, ini) * 2;
  gfx_text_scaled(&np_font_title, bx + 31 - iw / 2, by + 41, ini, white(), 2);
  for (int y = by + 2; y < by + 50; y += 3)
    if (y >= gfx_y0 && y < gfx_y1) gfx_fill_alpha(bx + 2, y, 58, 1, 0, 150);
  gfx_text_center(&np_font_body, x + w / 2, 110, h->name[k], white(), 256);
  const char *sub = sti_hacker_sub(k);
  if (!sub) sub = sti_hacker_in_pack(k) ? "pack MZ Play" : "jeu installe";
  gfx_paragraph(&np_font_small, x + w / 2, 126, w, 12, sub, dim(), 256);
  char pid[20];
  put_uint(put(pid, "PID "), 1337u + (unsigned)k * 7u);
  gfx_text(&np_font_small, x, 170, pid, dim(), 256);
  if (h->fav[k]) gfx_text_right(&np_font_small, SCREEN_W - 6, 170, "FAVORI", white(), 256);
}

static void prompt(const hack_t *h, uint32_t now) {
  if (gfx_y1 <= 182) return;
  gfx_fill(0, 181, SCREEN_W, 1, faint());
  char line[48], *o = put(line, "root@mzplay:~# ");
  if (h->n) {
    o = put(o, "./");
    file_name(h->name[h->sel], o);
  }
  gfx_text(&np_font_small, 6, 198, line, white(), 256);
  if ((now / 450) % 2 == 0) gfx_fill(8 + gfx_text_width(&np_font_small, line), 188, 6, 12, white());
  gfx_text(&np_font_small, 6, 220, "OK lancer   Shift favori   < > page", dim(), 256);
  gfx_text(&np_font_small, 6, 234, "Boite a outils : menu   Back : quitter", dim(), 256);
}

/* OK: sudo, the password, the firewall, ACCES AUTORISE */
static void launch_scene(const hack_t *h) {
  int t = h->launch_ms;
  char f[24], line[48];
  file_name(h->name[h->sel], f);
  put(put(line, "root@mzplay:~# sudo ./"), f);
  int typed = NP_MIN(t / 12, (int)strlen(line));
  line[typed] = 0;
  gfx_text(&np_font_small, 8, 40, line, white(), 256);
  if (t > 380) {
    char pw[40], *o = put(pw, "[sudo] mot de passe : ");
    for (int i = 0; i < NP_MIN((t - 380) / 35, 8); i++) *o++ = '*';
    *o = 0;
    gfx_text(&np_font_small, 8, 58, pw, white(), 256);
  }
  if (t > 700) {
    gfx_text(&np_font_small, 8, 76, "contournement du pare-feu...", white(), 256);
    int p = NP_MIN((t - 700) * 100 / 420, 100);
    gfx_rrect_outline(8, 84, 230, 12, 2, 1, white(), 256);
    gfx_fill(10, 86, 226 * p / 100, 8, white());
    char pc[8];
    put(put_uint(pc, (unsigned)p), "%");
    gfx_text(&np_font_small, 246, 94, pc, white(), 256);
  }
  if (t > 1150) {
    int w = gfx_text_width(&np_font_title, "ACCES AUTORISE");
    gfx_rrect_outline((SCREEN_W - w) / 2 - 14, 128, w + 28, 44, 4, 2, white(), 256);
    gfx_text_center(&np_font_title, SCREEN_W / 2, 158, "ACCES AUTORISE", white(), 256);
  }
}

static void hack_scene(void *ctx) {
  hack_t *h = ctx;
  uint32_t now = np_millis();
  gfx_fill(0, gfx_y0, SCREEN_W, gfx_y1 - gfx_y0, 0);
  if (h->launch_ms >= 0) {
    launch_scene(h);
  } else {
    uint32_t t = now - h->start;
    if (t < 700) {
      rain(t, 256);
    } else {
      top_bar(h);
      list(h);
      target(h);
      prompt(h, now);
      if (t < 1100) rain(t, (int)(1100 - t) * 256 / 400);
    }
  }
  scanlines();
}

/* ------------------------------------------------------------------ keys */
static int leave(void) {
#if STI_USERLAND
  sti_v2_set_env(STI_ENV_OS); /* MZ's home */
  return STI_V2_SWITCH_ENV;
#else
  return STI_QUIT; /* out of the app: MZ's home */
#endif
}

int sti_hacker(bool returning) {
  static hack_t h;
  int keep = returning ? h.sel : 0;
  memset(&h, 0, sizeof h);
  h.n = sti_hacker_items(h.name, h.fav, MAX_GAMES);
  h.sel = keep < h.n ? keep : 0;
  h.launch_ms = -1;
  bool anim = sti_v2_cfg()->animations;
  h.start = np_millis() - (returning || !anim ? 2000 : 0);
  ui_init();
  v2_keys_t k;
  v2_keys_init(&k);
  for (;;) {
    uint32_t now = np_millis();
    uint64_t p = v2_poll(&k);
#if STI_USERLAND
    if (sti_v2_pi_feed((p & V2_KB(eadk_key_pi)) != 0, now)) {
      sti_v2_set_env(STI_ENV_OS);
      return STI_V2_SWITCH_ENV;
    }
#endif
    if (v2_is_home(p) || v2_is_back(p)) return leave();
    if (p & V2_KB(eadk_key_toolbox)) return STI_HACKER_CARDS;
    if (h.n) {
      int pages = (h.n + ROWS - 1) / ROWS, page = h.sel / ROWS;
      if (p & V2_KB(eadk_key_up)) h.sel = (h.sel + h.n - 1) % h.n;
      if (p & V2_KB(eadk_key_down)) h.sel = (h.sel + 1) % h.n;
      if (p & V2_KB(eadk_key_left)) h.sel = ((page + pages - 1) % pages) * ROWS;
      if (p & V2_KB(eadk_key_right)) h.sel = ((page + 1) % pages) * ROWS;
      if (h.sel >= h.n) h.sel = h.n - 1;
      if (p & V2_KB(eadk_key_shift)) {
        sti_hacker_fav(h.sel);
        h.n = sti_hacker_items(h.name, h.fav, MAX_GAMES);
      }
      if (v2_is_ok(p)) {
        uint32_t t0 = np_millis();
        while (anim) {
          h.launch_ms = (int)(np_millis() - t0);
          if (h.launch_ms > 1500) break;
          ui_frame(hack_scene, &h);
          np_sleep(10);
        }
        h.launch_ms = -1;
        int r = sti_hacker_open(h.sel);
        if (r != STI_HACKER_NONE) return r;
        v2_keys_init(&k);
      }
    }
    ui_frame(hack_scene, &h);
    np_sleep(now - h.start < 1200 ? 10 : 30);
  }
}
#endif
