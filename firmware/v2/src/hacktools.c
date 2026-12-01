/* MZ V2 — Hacker: a menu of fake "hacker tools". Everything is visual only:
 * no tool reads, sends or changes anything (no network, no files, no system call
 * beyond drawing and the keyboard). Every name, address and password shown is made
 * up by a random generator.
 *
 * Up/Down choose a tool, OK starts it; in a tool, OK or Back returns to the menu
 * (once it is finished, or at any time), Home leaves MZ's app. */
#include <string.h>
#include "sti_v2_ui.h"

#define LOG_LINES 14
#define LOG_COLS 44
#define LINE_H 12

enum { TOOL_WIFI, TOOL_PORTS, TOOL_CRACK, TOOL_TRACE, TOOL_FIREWALL, TOOL_MAINFRAME, TOOL_SAT, TOOL_MATRIX, N_TOOLS };

static const char *const tool_names[N_TOOLS] = {
    "Scanner Wi-Fi", "Scan de ports", "Craqueur de mot de passe", "Traceur IP",
    "Contournement pare-feu", "Acces mainframe", "Liaison satellite", "Pluie Matrix",
};
static const char *const tool_subs[N_TOOLS] = {
    "wifiscan", "portscan", "crackpass", "traceip", "fwbypass", "mainframe", "satlink", "matrix",
};

static struct {
  char log[LOG_LINES][LOG_COLS + 1];
  int count;
  int tool, step, steps;
  bool done;
  char pass[13];      /* the cracker's (made up) password */
  int locked;         /* its characters found so far */
  uint8_t rain[40];   /* matrix: the head row of each column */
  uint8_t speed[40];
  uint32_t seed;
  int sel;
} H;

static uint32_t rnd(void) {
  H.seed ^= H.seed << 13;
  H.seed ^= H.seed >> 17;
  H.seed ^= H.seed << 5;
  return H.seed;
}
static int rnd_n(int n) { return (int)(rnd() % (uint32_t)n); }

static color_t green(void) { return RGB(40, 255, 110); }
static color_t green_dim(void) { return RGB(20, 120, 55); }

static void log_line(const char *s) {
  if (H.count == LOG_LINES) {
    memmove(H.log[0], H.log[1], sizeof H.log[0] * (LOG_LINES - 1));
    H.count--;
  }
  strncpy(H.log[H.count], s, LOG_COLS);
  H.log[H.count][LOG_COLS] = 0;
  H.count++;
}

static char *put_hex(char *o, uint32_t v, int digits) {
  static const char hx[] = "0123456789ABCDEF";
  for (int k = (digits - 1) * 4; k >= 0; k -= 4) *o++ = hx[(v >> k) & 15];
  *o = 0;
  return o;
}
static char *put_ip(char *o) {
  for (int i = 0; i < 4; i++) {
    o = v2_put_uint(o, (uint32_t)(i == 0 ? 10 + rnd_n(200) : rnd_n(256)));
    if (i < 3) *o++ = '.';
  }
  *o = 0;
  return o;
}

/* one more line of the running tool's log */
static void tool_step(void) {
  static const char *const nets[] = {"Livebox-7A3F", "FreeWifi", "SFR_C2D8", "iPhone de Max", "CDI_Lycee",
                                     "Bbox-91E0", "NETGEAR42", "Salle_Info"};
  static const char *const svcs[] = {"ssh", "http", "https", "ftp", "smtp", "mysql", "rdp", "telnet"};
  static const uint16_t ports[] = {22, 80, 443, 21, 25, 3306, 3389, 23};
  static const char *const cities[] = {"Paris", "Lyon", "Francfort", "Amsterdam", "Londres", "New York",
                                       "Tokyo", "Reykjavik", "Singapour", "Sao Paulo"};
  char l[LOG_COLS + 8], *o = l;
  int s = H.step;
  switch (H.tool) {
    case TOOL_WIFI:
      if (s == 0) { log_line("$ wifiscan --mode=monitor wlan0"); break; }
      if (s < 9) {
        o = v2_put(o, "[");
        o = v2_put_uint(o, (uint32_t)(30 + rnd_n(65)));
        o = v2_put(o, "%] ");
        o = v2_put(o, nets[s - 1]);
        o = v2_put(o, "  ch");
        v2_put_uint(o, (uint32_t)(1 + rnd_n(13)));
        log_line(l);
      } else if (s < 13) {
        o = v2_put(o, "capture handshake... ");
        v2_put_uint(o, (uint32_t)((s - 8) * 25));
        v2_put(o + strlen(o), "%");
        log_line(l);
      } else {
        log_line("CLE WPA2 TROUVEE : ********");
      }
      break;
    case TOOL_PORTS:
      if (s == 0) { o = v2_put(o, "$ portscan "); put_ip(o); log_line(l); break; }
      if (s < 9) {
        o = v2_put_uint(o, ports[s - 1]);
        o = v2_put(o, "/tcp   ");
        o = v2_put(o, rnd_n(3) ? "ouvert   " : "filtre   ");
        v2_put(o, svcs[s - 1]);
        log_line(l);
      } else {
        log_line("8 ports testes, cible vulnerable");
      }
      break;
    case TOOL_CRACK:
      if (s == 0) { log_line("$ crackpass --wordlist=mega.txt admin"); break; }
      if (H.locked < (int)strlen(H.pass)) H.locked++;
      o = v2_put(o, "essai ");
      o = v2_put_uint(o, (uint32_t)(s * 48271u % 900000u + 100000u));
      o = v2_put(o, "  hash ");
      put_hex(o, rnd(), 8);
      log_line(l);
      if (H.locked == (int)strlen(H.pass)) {
        o = v2_put(l, "MOT DE PASSE : ");
        v2_put(o, H.pass);
        log_line(l);
        H.done = true;
      }
      return;
    case TOOL_TRACE:
      if (s == 0) { o = v2_put(o, "$ traceip "); put_ip(o); log_line(l); break; }
      if (s < 10) {
        o = v2_put_uint(o, (uint32_t)s);
        o = v2_put(o, s < 10 ? "  " : " ");
        o = put_ip(o);
        o = v2_put(o, "  ");
        o = v2_put(o, cities[rnd_n(10)]);
        o = v2_put(o, " ");
        o = v2_put_uint(o, (uint32_t)(5 + rnd_n(180)));
        v2_put(o, "ms");
        log_line(l);
      } else {
        log_line("CIBLE LOCALISEE : 48.85N 2.35E");
      }
      break;
    case TOOL_FIREWALL:
      if (s == 0) { log_line("$ fwbypass --stealth"); break; }
      if (s < 11) {
        o = v2_put(o, "couche ");
        o = v2_put_uint(o, (uint32_t)s);
        o = v2_put(o, "/10  0x");
        o = put_hex(o, rnd(), 8);
        v2_put(o, rnd_n(4) ? "  contournee" : "  injectee");
        log_line(l);
      } else {
        log_line("PARE-FEU DESACTIVE");
      }
      break;
    case TOOL_MAINFRAME:
      if (s == 0) { log_line("$ ssh root@mainframe.mz"); break; }
      if (s < 13) {
        o = v2_put(o, "0x");
        o = put_hex(o, (uint32_t)(0x8000u + s * 16), 4);
        for (int i = 0; i < 6; i++) {
          *o++ = ' ';
          o = put_hex(o, rnd(), 4);
        }
        log_line(l);
      } else {
        log_line("ACCES AUTORISE - bienvenue root");
      }
      break;
    case TOOL_SAT:
      if (s == 0) { log_line("$ satlink --orbit=LEO --id=MZ-7"); break; }
      if (s < 10) {
        o = v2_put(o, "signal ");
        o = v2_put_uint(o, (uint32_t)(s * 10));
        o = v2_put(o, "%  az ");
        o = v2_put_uint(o, (uint32_t)rnd_n(360));
        o = v2_put(o, "  el ");
        v2_put_uint(o, (uint32_t)rnd_n(90));
        log_line(l);
      } else {
        log_line("LIAISON ETABLIE - flux video recu");
      }
      break;
    default: break;
  }
  if (++H.step > H.steps) H.done = true;
}

/* ---- drawing */
static void frame_bg(void) {
  gfx_fill(0, gfx_y0, SCREEN_W, gfx_y1 - gfx_y0, RGB(0, 0, 0));
}

static void title_bar(const char *title) {
  if (gfx_y0 < 24) {
    gfx_fill(0, 0, SCREEN_W, 22, RGB(0, 40, 15));
    gfx_text(&np_font_small, 8, 15, title, green(), 256);
    gfx_text_right(&np_font_small, SCREEN_W - 8, 15, "root@mz", green_dim(), 256);
  }
}

static void sim_note(const char *hint) {
  if (gfx_y1 > 206) {
    gfx_fill(0, 206, SCREEN_W, 34, RGB(0, 20, 8));
    gfx_text(&np_font_small, 8, 219, "SIMULATION : aucune action reelle", green_dim(), 256);
    gfx_text(&np_font_small, 8, 233, hint, green(), 256);
  }
}

static void menu_scene(void *ctx) {
  (void)ctx;
  frame_bg();
  title_bar("MZ HACKER TOOLS v1.0");
  for (int i = 0; i < N_TOOLS; i++) {
    int y = 40 + i * 21;
    if (y - 14 >= gfx_y1 || y + 6 <= gfx_y0) continue;
    bool sel = i == H.sel;
    if (sel) gfx_fill(4, y - 14, SCREEN_W - 8, 19, green());
    color_t c = sel ? RGB(0, 0, 0) : green();
    char l[48], *o = v2_put(l, sel ? "> " : "  ");
    v2_put(o, tool_names[i]);
    gfx_text(&np_font_small, 10, y, l, c, 256);
    gfx_text_right(&np_font_small, SCREEN_W - 10, y, tool_subs[i], sel ? RGB(0, 60, 20) : green_dim(), 256);
  }
  sim_note("OK lancer   Back quitter");
}

static void tool_scene(void *ctx) {
  (void)ctx;
  frame_bg();
  title_bar(tool_names[H.tool]);
  for (int i = 0; i < H.count; i++) {
    int y = 38 + i * LINE_H;
    if (y - 10 >= gfx_y1 || y + 3 <= gfx_y0) continue;
    bool last = i == H.count - 1;
    gfx_text(&np_font_small, 8, y, H.log[i], last && H.done ? RGB(255, 255, 255) : green(), 256);
  }
  if (H.tool == TOOL_CRACK && !H.done && gfx_y0 < 200 && gfx_y1 > 170) {
    /* the password, its found characters fixed, the others still rolling */
    char shown[16];
    int n = (int)strlen(H.pass);
    for (int i = 0; i < n; i++) shown[i] = i < H.locked ? H.pass[i] : (char)('!' + rnd_n(90));
    shown[n] = 0;
    gfx_text_scaled(&np_font_small, 40, 195, shown, RGB(255, 255, 255), 2);
  }
  /* progress bar */
  if (gfx_y0 < 204 && gfx_y1 > 198) {
    int total = H.tool == TOOL_CRACK ? (int)strlen(H.pass) : H.steps;
    int now = H.tool == TOOL_CRACK ? H.locked : H.step;
    if (H.done) now = total;
    gfx_fill(8, 198, SCREEN_W - 16, 5, green_dim());
    gfx_fill(8, 198, (SCREEN_W - 16) * now / (total ? total : 1), 5, green());
  }
  sim_note(H.done ? "Termine.  OK ou Back : menu" : "En cours...  Back : arreter");
}

static void matrix_scene(void *ctx) {
  (void)ctx;
  frame_bg();
  for (int c = 0; c < 40; c++) {
    int x = c * 8;
    for (int k = 0; k < 14; k++) {
      int row = H.rain[c] - k;
      if (row < 0) break;
      int y = row * 12 + 10;
      if (y - 10 >= gfx_y1 || y + 3 <= gfx_y0) continue;
      char ch[2] = {(char)('0' + (rnd() % 43)), 0};
      color_t col = k == 0 ? RGB(220, 255, 220) : gfx_mix(RGB(0, 0, 0), green(), 32 - k * 2);
      gfx_text(&np_font_small, x, y, ch, col, 256);
    }
  }
  sim_note("Back : menu");
}

static void start_tool(int t) {
  memset(H.log, 0, sizeof H.log);
  H.count = 0;
  H.tool = t;
  H.step = 0;
  H.done = false;
  H.locked = 0;
  static const int steps[N_TOOLS] = {13, 9, 99, 10, 11, 13, 10, 0};
  H.steps = steps[t];
  static const char alphabet[] = "abcdefghijkmnpqrstuvwxyz23456789";
  int n = 8 + rnd_n(4);
  for (int i = 0; i < n; i++) H.pass[i] = alphabet[rnd_n((int)sizeof alphabet - 1)];
  H.pass[n] = 0;
  for (int c = 0; c < 40; c++) {
    H.rain[c] = (uint8_t)rnd_n(18);
    H.speed[c] = (uint8_t)(1 + rnd_n(3));
  }
}

/* runs the chosen tool; returns STI_V2_QUIT for Home, else 0 */
static int run_tool(int t) {
  start_tool(t);
  v2_keys_t k;
  v2_keys_init(&k);
  uint32_t next = np_millis();
  int tick = 0;
  for (;;) {
    uint64_t p = v2_poll(&k);
    if (v2_is_home(p)) return STI_V2_QUIT;
    if (v2_is_back(p) || (H.done && v2_is_ok(p))) return 0;
    uint32_t now = np_millis();
    if ((int32_t)(now - next) >= 0) {
      tick++;
      if (t == TOOL_MATRIX) {
        for (int c = 0; c < 40; c++)
          if (tick % H.speed[c] == 0 && ++H.rain[c] > 32) H.rain[c] = (uint8_t)rnd_n(4);
        ui_frame(matrix_scene, 0);
        next = now + 60;
      } else {
        if (!H.done && (t != TOOL_CRACK || tick % 3 == 0)) tool_step();
        ui_frame(tool_scene, 0);
        next = now + (t == TOOL_CRACK ? 60 : 180 + (uint32_t)rnd_n(160));
      }
    } else {
      np_sleep(8);
    }
  }
}

int sti_v2_hacktools(void) {
  v2_wallpaper_invalidate();
  H.seed = np_millis() * 2654435761u | 1u;
  v2_keys_t k;
  v2_keys_init(&k);
  bool dirty = true;
  for (;;) {
    if (dirty) {
      ui_frame(menu_scene, 0);
      dirty = false;
    }
    uint64_t p = v2_wait_press(&k);
    if (v2_is_home(p)) return STI_V2_QUIT;
    if (v2_is_back(p)) return STI_V2_BACK;
    if (p & V2_KB(eadk_key_up)) H.sel = (H.sel + N_TOOLS - 1) % N_TOOLS, dirty = true;
    if (p & V2_KB(eadk_key_down)) H.sel = (H.sel + 1) % N_TOOLS, dirty = true;
    if (v2_is_ok(p)) {
      if (run_tool(H.sel) == STI_V2_QUIT) return STI_V2_QUIT;
      v2_keys_init(&k);
      dirty = true;
    }
  }
}
