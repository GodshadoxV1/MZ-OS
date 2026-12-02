/* MZ V2 — MZ Tools: a menu of fake "hacker tools". Everything is visual only:
 * no tool reads, sends or changes anything (no network, no system call beyond
 * drawing and the keyboard). Every name, address and password shown is made up by
 * a random generator. The only file written is mzhack.py, the chosen text colour.
 *
 * Menu: Up/Down choose, OK starts a tool, Left/Right on "Couleur" change the text
 * colour. In a tool, Back returns to the menu, Home leaves MZ's app. Each tool asks
 * something of the player:
 *   Scanner Wi-Fi      choose the network to attack among those found
 *   Scan de ports      type the target address
 *   Craqueur           type the account; every key press finds a letter sooner
 *   Traceur IP         type the address to trace
 *   Pare-feu           press OK while the cursor is in the gap, five layers
 *   Mainframe          type anything: each key writes code, until access
 *   Satellite          aim the dish with the arrows, hold on the signal
 *   Animations         choose one (Pluie Matrix, Oeil MZ, Lycoris, Radar, Hyperespace,
 *                      Hexdump); Up/Down speed, Back to the list */
#include <string.h>
#include "sti_v2_ui.h"
#include "hacktools_logo.inc"

#define LOG_LINES 12
#define LOG_COLS 44
#define LINE_H 12
#define SAVE_NAME "mzhack.py"

enum { TOOL_WIFI, TOOL_PORTS, TOOL_CRACK, TOOL_TRACE, TOOL_FIREWALL, TOOL_MAINFRAME, TOOL_SAT, TOOL_MATRIX, N_TOOLS };
#define ROW_COLOR N_TOOLS /* the last row of the menu */

static const char *const tool_names[N_TOOLS] = {
    "Scanner Wi-Fi", "Scan de ports", "Craqueur de mot de passe", "Traceur IP",
    "Contournement pare-feu", "Acces mainframe", "Liaison satellite", "Animations",
};
static const char *const tool_cmds[N_TOOLS] = {
    "wifiscan", "portscan", "crackpass", "traceip", "fwbypass", "mainframe", "satlink", "anim",
};

static const struct {
  const char *name;
  uint32_t rgb;
} colors[] = {
    {"Vert", 0x28FF6E}, {"Ambre", 0xFFB020}, {"Cyan", 0x30E8FF}, {"Rouge", 0xFF3B3B},
    {"Violet", 0xB070FF}, {"Rose", 0xFF5FC8}, {"Bleu", 0x4C8DFF}, {"Blanc", 0xF0F0F0},
};
#define N_COLORS ((int)(sizeof colors / sizeof colors[0]))

/* phases of a tool */
enum { PH_INPUT, PH_RUN, PH_CHOOSE, PH_GAME, PH_DONE };

static struct {
  char log[LOG_LINES][LOG_COLS + 1];
  int count;
  int tool, phase, step;
  char target[40];    /* what the player typed or chose */
  char pass[13];      /* the cracker's (made up) password */
  int locked;         /* its characters found so far */
  int choice, nchoice;/* Wi-Fi: the network chosen */
  int pos, dir, gap, gapw, layer, fails; /* firewall game */
  int typed;          /* mainframe: characters typed */
  int ax, ay, tx, ty, hold; /* satellite: aim, target, time on target */
  int speed;          /* matrix */
  uint8_t rain[40];
  uint8_t rate[40];
  int anim;           /* Animations: ANIM_* */
  int angle;          /* radar sweep, degrees */
  int16_t bx[6], by[6], blife[6]; /* radar blips */
  int16_t sx[64], sy[64], sz[64]; /* stars: position (x256) and depth */
  uint32_t hexbase;   /* hexdump */
  v2_edit_t ed;
  uint32_t seed;
  int sel, color;
} H;

static uint32_t rnd(void) {
  H.seed ^= H.seed << 13;
  H.seed ^= H.seed >> 17;
  H.seed ^= H.seed << 5;
  return H.seed;
}
static int rnd_n(int n) { return (int)(rnd() % (uint32_t)n); }

/* ---- colour (mzhack.py: "C=<index>") */
static color_t fg(void) { return gfx_rgb(colors[H.color].rgb); }
static color_t fg_dim(void) { return gfx_mix(RGB(0, 0, 0), fg(), 15); }
static color_t fg_bar(void) { return gfx_mix(RGB(0, 0, 0), fg(), 5); }

static void color_load(void) {
  uint32_t n = 0;
  const char *d = (const char *)np_file_read(SAVE_NAME, &n);
  H.color = 0;
  for (uint32_t i = 0; d && i + 2 < n; i++)
    if (d[i] == 'C' && d[i + 1] == '=' && d[i + 2] >= '0' && d[i + 2] < '0' + N_COLORS) H.color = d[i + 2] - '0';
}
uint32_t mz_tools_rgb(void) {
  color_load();
  return colors[H.color].rgb;
}

static void color_save(void) {
  char buf[48], *o = v2_put(buf, "# MZ Tools : couleur du texte\nC=");
  *o++ = (char)('0' + H.color);
  *o++ = '\n';
  np_file_write(SAVE_NAME, buf, (uint32_t)(o - buf));
}

/* ---- log */
static void log_line(const char *s) {
  if (H.count == LOG_LINES) {
    memmove(H.log[0], H.log[1], sizeof H.log[0] * (LOG_LINES - 1));
    H.count--;
  }
  strncpy(H.log[H.count], s, LOG_COLS);
  H.log[H.count][LOG_COLS] = 0;
  H.count++;
}
static void log_cat(const char *a, const char *b) {
  char l[LOG_COLS + 1];
  strncpy(l, a, LOG_COLS);
  l[LOG_COLS] = 0;
  strncat(l, b, LOG_COLS - strlen(l));
  log_line(l);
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

enum { ANIM_RAIN, ANIM_EYE, ANIM_LYCORIS, ANIM_RADAR, ANIM_STARS, ANIM_HEX, N_ANIMS };
static const char *const anims[N_ANIMS] = {"Pluie Matrix", "Oeil MZ", "Lycoris", "Radar", "Hyperespace", "Hexdump"};

static const char *const nets[] = {"Livebox-7A3F", "FreeWifi", "SFR_C2D8", "iPhone de Max",
                                   "CDI_Lycee", "Bbox-91E0", "NETGEAR42", "Salle_Info"};
#define N_NETS 6

/* the list of PH_CHOOSE: the Wi-Fi networks, or the animations */
static int choice_n(void) { return H.tool == TOOL_MATRIX ? N_ANIMS : N_NETS; }
static const char *choice_name(int i) { return H.tool == TOOL_MATRIX ? anims[i] : nets[i]; }

/* sin of `deg` degrees, x256 (Bhaskara's approximation, within 0.2%) */
static int sin256(int deg) {
  deg %= 360;
  if (deg < 0) deg += 360;
  int sign = deg >= 180 ? -1 : 1;
  int x = deg % 180;
  return sign * (256 * 4 * x * (180 - x)) / (40500 - x * (180 - x));
}
static int cos256(int deg) { return sin256(deg + 90); }
static int iabs(int v) { return v < 0 ? -v : v; }

static void anim_start(int a) {
  H.anim = a;
  H.speed = 2;
  for (int c = 0; c < 40; c++) {
    H.rain[c] = (uint8_t)rnd_n(18);
    H.rate[c] = (uint8_t)(1 + rnd_n(3));
  }
  for (int i = 0; i < 64; i++) {
    H.sx[i] = (int16_t)(rnd_n(321) - 160);
    H.sy[i] = (int16_t)(rnd_n(241) - 120);
    H.sz[i] = (int16_t)(1 + rnd_n(255));
  }
  for (int i = 0; i < 6; i++) H.blife[i] = 0;
  H.angle = 0;
  H.hexbase = rnd() & 0xFFFF0u;
  H.phase = PH_GAME;
}

/* ---- one step of a running tool (PH_RUN) */
static void run_step(void) {
  static const char *const svcs[] = {"ssh", "http", "https", "ftp", "smtp", "mysql", "rdp", "telnet"};
  static const uint16_t ports[] = {22, 80, 443, 21, 25, 3306, 3389, 23};
  static const char *const cities[] = {"Paris", "Lyon", "Francfort", "Amsterdam", "Londres",
                                       "New York", "Tokyo", "Reykjavik", "Singapour", "Sao Paulo"};
  char l[LOG_COLS + 8], *o = l;
  int s = H.step++;
  switch (H.tool) {
    case TOOL_WIFI:
      if (s < 2) {
        log_line(s ? "ecoute des canaux 1-13..." : "$ wifiscan --mode=monitor wlan0");
      } else if (s < 2 + N_NETS) {
        log_cat("trouve : ", nets[s - 2]);
        if (s == 1 + N_NETS) {
          H.count = 0;
          log_line("6 reseaux trouves. Choisis la cible :");
          H.phase = PH_CHOOSE;
          H.choice = 0;
        }
      } else if (s < 2 + N_NETS + 5) {
        o = v2_put(o, "capture du handshake... ");
        o = v2_put_uint(o, (uint32_t)((s - 1 - N_NETS) * 20));
        v2_put(o, "%");
        log_line(l);
      } else {
        o = v2_put(o, "CLE WPA2 DE ");
        v2_put(o, H.target);
        log_cat(l, " : ********");
        H.phase = PH_DONE;
      }
      break;
    case TOOL_PORTS:
      if (s == 0) {
        log_cat("$ portscan ", H.target);
      } else if (s < 9) {
        o = v2_put_uint(o, ports[s - 1]);
        o = v2_put(o, "/tcp   ");
        o = v2_put(o, rnd_n(3) ? "ouvert   " : "filtre   ");
        v2_put(o, svcs[s - 1]);
        log_line(l);
      } else {
        log_line("8 ports testes : cible vulnerable");
        H.phase = PH_DONE;
      }
      break;
    case TOOL_CRACK:
      if (s == 0) {
        log_cat("$ crackpass --wordlist=mega.txt ", H.target);
        log_line("Appuie sur des touches pour accelerer !");
        break;
      }
      if (s % 4 == 0 && H.locked < (int)strlen(H.pass)) H.locked++;
      o = v2_put(o, "essai ");
      o = v2_put_uint(o, (uint32_t)(s * 48271u % 900000u + 100000u));
      o = v2_put(o, "  hash ");
      put_hex(o, rnd(), 8);
      log_line(l);
      break;
    case TOOL_TRACE:
      if (s == 0) {
        log_cat("$ traceip ", H.target);
      } else if (s < 10) {
        o = v2_put_uint(o, (uint32_t)s);
        o = v2_put(o, "  ");
        o = put_ip(o);
        o = v2_put(o, "  ");
        o = v2_put(o, cities[rnd_n(10)]);
        o = v2_put(o, " ");
        o = v2_put_uint(o, (uint32_t)(5 + rnd_n(180)));
        v2_put(o, "ms");
        log_line(l);
      } else {
        log_line("CIBLE LOCALISEE : 48.85N 2.35E");
        H.phase = PH_DONE;
      }
      break;
    default: break;
  }
}

/* ---- starting a tool */
static void ask(const char *question, const char *preset, bool letters) {
  log_line(question);
  v2_edit_init(&H.ed, 24, letters);
  strncpy(H.ed.text, preset, sizeof H.ed.text - 1);
  H.ed.len = (int)strlen(H.ed.text);
  H.phase = PH_INPUT;
}

static void new_gap(void) {
  H.gapw = 46 - H.layer * 6;
  H.gap = 20 + rnd_n(260 - H.gapw);
}

static void start_tool(int t) {
  memset(H.log, 0, sizeof H.log);
  H.count = 0;
  H.tool = t;
  H.step = 0;
  H.locked = 0;
  H.target[0] = 0;
  static const char alphabet[] = "abcdefghijkmnpqrstuvwxyz23456789";
  int n = 8 + rnd_n(4);
  for (int i = 0; i < n; i++) H.pass[i] = alphabet[rnd_n((int)sizeof alphabet - 1)];
  H.pass[n] = 0;
  char ip[20];
  put_ip(ip);
  H.phase = PH_RUN;
  switch (t) {
    case TOOL_PORTS: ask("Adresse de la cible :", ip, false); break;
    case TOOL_TRACE: ask("Adresse a tracer :", ip, false); break;
    case TOOL_CRACK: ask("Compte a craquer :", "admin", true); break;
    case TOOL_FIREWALL:
      log_line("$ fwbypass --stealth");
      log_line("OK quand le curseur est dans la breche.");
      H.layer = 0;
      H.fails = 0;
      H.pos = 0;
      H.dir = 4;
      new_gap();
      H.phase = PH_GAME;
      break;
    case TOOL_MAINFRAME:
      log_line("$ ssh root@mainframe.mz");
      log_line("Tape n'importe quoi pour injecter du code.");
      H.typed = 0;
      H.phase = PH_GAME;
      break;
    case TOOL_SAT:
      log_line("$ satlink --orbit=LEO --id=MZ-7");
      log_line("Vise le satellite avec les fleches.");
      H.ax = 160;
      H.ay = 120;
      H.tx = 40 + rnd_n(240);
      H.ty = 70 + rnd_n(90);
      H.hold = 0;
      H.phase = PH_GAME;
      break;
    case TOOL_MATRIX:
      log_line("Choisis une animation :");
      H.choice = 0;
      H.phase = PH_CHOOSE;
      break;
    default: break;
  }
}

/* ---- drawing: a CRT console (scanlines, a faint grid, HUD corners) */
static color_t tint(int a32) { return gfx_mix(RGB(0, 0, 0), fg(), a32); }

static void frame_bg(void) {
  color_t line = tint(2);
  for (int y = gfx_y0; y < gfx_y1; y++) {
    /* a dark glow coming from the top, every third row darker (scanlines) */
    int g = y < 120 ? (120 - y) / 40 : 0;
    gfx_fill(0, y, SCREEN_W, 1, y % 3 == 2 ? RGB(0, 0, 0) : tint(g));
    if (y % 24 == 0)
      for (int x = 12; x < SCREEN_W; x += 24) gfx_fill(x, y, 1, 1, tint(6));
  }
  (void)line;
}

/* the HUD's corner brackets around (x, y, w, h) */
static void corners(int x, int y, int w, int h, int len, color_t c) {
  gfx_fill(x, y, len, 1, c);
  gfx_fill(x, y, 1, len, c);
  gfx_fill(x + w - len, y, len, 1, c);
  gfx_fill(x + w - 1, y, 1, len, c);
  gfx_fill(x, y + h - 1, len, 1, c);
  gfx_fill(x, y + h - len, 1, len, c);
  gfx_fill(x + w - len, y + h - 1, len, 1, c);
  gfx_fill(x + w - 1, y + h - len, 1, len, c);
}

/* a horizontal line fading out from the left */
static void fade_line(int x, int y, int w, color_t c) {
  if (y < gfx_y0 || y >= gfx_y1) return;
  for (int i = 0; i < w; i += 4) gfx_fill(x + i, y, 4, 1, gfx_mix(RGB(0, 0, 0), c, 32 - i * 32 / w));
}

static void title_bar(const char *title) {
  if (gfx_y0 < 30) {
    gfx_mask(hack_logo16, 16, 16, 8, 5, fg(), 256);
    gfx_text(&np_font_small, 30, 17, title, fg(), 256);
    /* a blinking "live" dot and the session */
    if ((np_millis() / 500) & 1) gfx_circle(SCREEN_W - 70, 13, 2, RGB(255, 70, 70), 256);
    gfx_text_right(&np_font_small, SCREEN_W - 10, 17, "root@mz", tint(16), 256);
    fade_line(8, 26, SCREEN_W - 16, fg());
  }
  corners(2, 2, SCREEN_W - 4, SCREEN_H - 4, 10, tint(20));
}

static void menu_scene(void *ctx) {
  (void)ctx;
  frame_bg();
  title_bar("MZ TOOLS");
  for (int i = 0; i <= N_TOOLS; i++) {
    int y = 48 + i * 20 + (i == ROW_COLOR ? 6 : 0);
    if (y - 14 >= gfx_y1 || y + 7 <= gfx_y0) continue;
    bool sel = i == H.sel;
    char l[48], *o;
    if (sel) {
      /* a glowing band fading to the right, a solid edge on the left */
      for (int x = 0; x < SCREEN_W - 24; x += 6)
        gfx_fill(12 + x, y - 13, 6, 18, tint(10 - x * 10 / (SCREEN_W - 24)));
      gfx_fill(12, y - 13, 3, 18, fg());
      corners(10, y - 15, SCREEN_W - 20, 22, 5, fg());
    }
    if (i == ROW_COLOR) {
      gfx_text(&np_font_small, 22, y, "COULEUR", sel ? fg() : tint(16), 256);
      for (int c = 0; c < N_COLORS; c++) {
        int x = 110 + c * 24;
        gfx_rrect(x, y - 10, 16, 12, 3, gfx_rgb(colors[c].rgb), 256);
        if (c == H.color) gfx_rrect_outline(x - 3, y - 13, 22, 18, 4, 1, RGB(255, 255, 255), 256);
      }
      continue;
    }
    o = v2_put(l, i < 9 ? "0" : "");
    v2_put_uint(o, (uint32_t)(i + 1));
    gfx_text(&np_font_small, 22, y, l, sel ? fg() : tint(12), 256);
    gfx_text(&np_font_small, 44, y, tool_names[i], sel ? RGB(255, 255, 255) : fg(), 256);
    o = v2_put(l, "./");
    v2_put(o, tool_cmds[i]);
    gfx_text_right(&np_font_small, SCREEN_W - 18, y, l, sel ? fg() : tint(10), 256);
  }
}

static void draw_log(int y0, int max) {
  int first = H.count > max ? H.count - max : 0;
  for (int i = first; i < H.count; i++) {
    int y = y0 + (i - first) * LINE_H;
    if (y - 10 >= gfx_y1 || y + 3 <= gfx_y0) continue;
    bool last = i == H.count - 1;
    bool done = last && H.phase == PH_DONE;
    /* older lines fade a little */
    int age = H.count - 1 - i;
    color_t c = done ? RGB(255, 255, 255) : age > 5 ? tint(18) : fg();
    if (done) gfx_fill(10, y - 11, 3, 14, fg());
    gfx_text(&np_font_small, done ? 18 : 12, y, H.log[i], c, 256);
  }
}

static void bar(int y, int now, int total) {
  if (gfx_y0 < y + 5 && gfx_y1 > y) {
    int w = (SCREEN_W - 24) * now / (total ? total : 1);
    for (int x = 12; x < SCREEN_W - 12; x += 5) gfx_fill(x, y, 3, 5, x - 12 < w ? fg() : fg_bar());
  }
}

static void tool_scene(void *ctx) {
  (void)ctx;
  frame_bg();
  title_bar(tool_names[H.tool]);
  int t = H.tool;
  bool game = t == TOOL_FIREWALL || t == TOOL_SAT || t == TOOL_CRACK || H.phase == PH_INPUT;
  draw_log(46, H.phase == PH_CHOOSE ? 1 : t == TOOL_SAT ? 2 : game ? 10 : LOG_LINES + 2);
  if (H.phase == PH_INPUT && gfx_y0 < 226 && gfx_y1 > 196) {
    /* the prompt, with a blinking cursor */
    char l[48], *o = v2_put(l, "> ");
    o = v2_put(o, H.ed.text);
    if ((np_millis() / 400) & 1) v2_put(o, "_");
    gfx_fill(10, 198, SCREEN_W - 20, 24, fg_bar());
    corners(10, 198, SCREEN_W - 20, 24, 5, fg());
    gfx_text(&np_font_body, 18, 215, l, fg(), 256);
  }
  if (H.phase == PH_CHOOSE) {
    for (int i = 0; i < choice_n(); i++) {
      int y = 76 + i * 22;
      if (y - 13 >= gfx_y1 || y + 5 <= gfx_y0) continue;
      bool sel = i == H.choice;
      if (sel) {
        for (int x = 0; x < SCREEN_W - 24; x += 6) gfx_fill(12 + x, y - 13, 6, 18, tint(10 - x * 10 / (SCREEN_W - 24)));
        corners(10, y - 15, SCREEN_W - 20, 22, 5, fg());
      }
      gfx_text(&np_font_small, 22, y, choice_name(i), sel ? RGB(255, 255, 255) : fg(), 256);
      if (t == TOOL_MATRIX) continue;
      int bars = 1 + (7 * (i + 3)) % 4;
      for (int b = 0; b < 4; b++)
        gfx_fill(SCREEN_W - 48 + b * 7, y - 2 - b * 2, 5, 3 + b * 2, b < bars ? fg() : fg_bar());
    }
  }
  if (t == TOOL_CRACK && H.phase != PH_INPUT && gfx_y0 < 216 && gfx_y1 > 184) {
    char shown[16];
    int n = (int)strlen(H.pass);
    for (int i = 0; i < n; i++) shown[i] = i < H.locked ? H.pass[i] : (char)('!' + rnd_n(90));
    shown[n] = 0;
    gfx_text_scaled(&np_font_small, 40, 212, shown, H.phase == PH_DONE ? RGB(255, 255, 255) : fg(), 2);
  }
  if (t == TOOL_FIREWALL && H.phase == PH_GAME && gfx_y0 < 226 && gfx_y1 > 170) {
    /* the layer: a bar, its gap, the moving cursor */
    gfx_fill(20, 180, 280, 14, fg_bar());
    gfx_fill(20 + H.gap, 180, H.gapw, 14, fg_dim());
    corners(18, 178, 284, 18, 4, fg());
    gfx_fill(20 + H.pos, 174, 4, 26, RGB(255, 255, 255));
    char l[40], *o = v2_put(l, "couche ");
    o = v2_put_uint(o, (uint32_t)(H.layer + 1));
    o = v2_put(o, "/5   alertes ");
    v2_put_uint(o, (uint32_t)H.fails);
    gfx_text(&np_font_small, 20, 218, l, fg(), 256);
  }
  if (t == TOOL_SAT && H.phase != PH_DONE) {
    /* the sky: the satellite (faint), the crosshair */
    int dx = H.ax - H.tx, dy = H.ay - H.ty, d2 = dx * dx + dy * dy;
    int sig = d2 >= 10000 ? 0 : 100 - d2 / 100;
    gfx_circle(H.tx, H.ty, 3, gfx_mix(RGB(0, 0, 0), fg(), sig > 60 ? 32 : 6), 256);
    gfx_fill(H.ax - 12, H.ay, 9, 1, fg());
    gfx_fill(H.ax + 4, H.ay, 9, 1, fg());
    gfx_fill(H.ax, H.ay - 12, 1, 9, fg());
    gfx_fill(H.ax, H.ay + 4, 1, 9, fg());
    char l[40], *o = v2_put(l, "signal ");
    o = v2_put_uint(o, (uint32_t)sig);
    v2_put(o, "%");
    if (gfx_y0 < 222 && gfx_y1 > 208) gfx_text_right(&np_font_small, SCREEN_W - 14, 218, l, fg(), 256);
    bar(224, sig, 100);
  }
  if (t == TOOL_MAINFRAME && H.phase == PH_GAME) bar(224, H.typed, 300);
  if (H.phase == PH_RUN && (t == TOOL_PORTS || t == TOOL_TRACE)) bar(224, H.step, 10);
  if (t == TOOL_CRACK && H.phase != PH_INPUT) bar(224, H.locked, (int)strlen(H.pass));
}

static void radar_scene(void) {
  int cx = SCREEN_W / 2, cy = 124, R = 100;
  /* rings and cross */
  for (int r = 25; r <= R; r += 25)
    for (int a = 0; a < 360; a += (r < 50 ? 6 : 3)) {
      int x = cx + cos256(a) * r / 256, y = cy + sin256(a) * r / 256;
      if (y >= gfx_y0 && y < gfx_y1) gfx_fill(x, y, 1, 1, tint(r == R ? 18 : 9));
    }
  if (cy >= gfx_y0 && cy < gfx_y1) gfx_fill(cx - R, cy, 2 * R, 1, tint(7));
  if (gfx_y0 < cy + R && gfx_y1 > cy - R) gfx_fill(cx, NP_MAX(cy - R, gfx_y0), 1, NP_MIN(cy + R, gfx_y1) - NP_MAX(cy - R, gfx_y0), tint(7));
  /* the sweep and its fading trail */
  for (int k = 0; k < 24; k++) {
    int a = H.angle - k * 2;
    v2_line(cx, cy, cx + cos256(a) * R / 256, cy + sin256(a) * R / 256, k ? 1 : 2, tint(32 - k * 32 / 24));
  }
  for (int i = 0; i < 6; i++)
    if (H.blife[i] > 0) gfx_circle(H.bx[i], H.by[i], 3, gfx_mix(RGB(0, 0, 0), RGB(255, 255, 255), H.blife[i] / 8), 256);
  char l[40], *o = v2_put(l, "AZ ");
  o = v2_put_uint(o, (uint32_t)(H.angle % 360));
  v2_put(o, " deg");
  if (gfx_y0 < 236 && gfx_y1 > 222) gfx_text(&np_font_small, 14, 232, l, fg(), 256);
}

static void stars_scene(void) {
  for (int i = 0; i < 64; i++) {
    int z = H.sz[i];
    int x = SCREEN_W / 2 + H.sx[i] * 64 / z, y = 124 + H.sy[i] * 64 / z;
    int px = 256 - z, len = px / 25 + 1;
    if (y < gfx_y0 - 2 || y >= gfx_y1 + 2) continue;
    color_t c = gfx_mix(RGB(0, 0, 0), px > 190 ? RGB(255, 255, 255) : fg(), 10 + px * 22 / 256);
    int sz = px > 170 ? 3 : 2;
    /* a streak pointing away from the centre */
    int dx = H.sx[i] > 0 ? -1 : 1, dy = H.sy[i] > 0 ? -1 : 1;
    for (int k = 0; k < len; k++) {
      int yy = y + dy * k * iabs(H.sy[i]) / 200;
      if (yy >= gfx_y0 && yy < gfx_y1) gfx_fill(x + dx * k * iabs(H.sx[i]) / 200, yy, sz, sz, c);
    }
  }
}

static void hex_scene(void) {
  static const char hx[] = "0123456789ABCDEF";
  for (int row = 0; row < 16; row++) {
    int y = 46 + row * 12;
    if (y - 10 >= gfx_y1 || y + 3 <= gfx_y0) continue;
    uint32_t addr = H.hexbase + (uint32_t)row * 8;
    char l[48], *o = l;
    o = v2_put(o, "0x");
    for (int k = 20; k >= 0; k -= 4) *o++ = hx[(addr >> k) & 15];
    *o = 0;
    gfx_text(&np_font_small, 12, y, l, tint(14), 256);
    for (int b = 0; b < 8; b++) {
      uint32_t v = (addr + (uint32_t)b) * 2654435761u >> 24;
      char bs[3] = {hx[v >> 4], hx[v & 15], 0};
      bool hot = ((v + (uint32_t)H.angle) % 23) == 0;
      if (hot) gfx_fill(72 + b * 22 - 1, y - 10, 18, 13, fg());
      gfx_text(&np_font_small, 72 + b * 22, y, bs, hot ? RGB(0, 0, 0) : fg(), 256);
      char ch[2] = {(char)(v >= 33 && v < 127 ? v : '.'), 0};
      gfx_text(&np_font_small, 252 + b * 7, y, ch, tint(16), 256);
    }
  }
  /* a glitch bar now and then */
  if ((H.angle / 7) % 5 == 0) {
    int gy = 40 + (H.angle * 37) % 190;
    if (gy >= gfx_y0 && gy < gfx_y1) gfx_fill(0, gy, SCREEN_W, 3, tint(20));
  }
}

static void matrix_scene(void *ctx) {
  (void)ctx;
  frame_bg();
  if (H.anim == ANIM_RADAR) { title_bar("Radar"); radar_scene(); return; }
  if (H.anim == ANIM_STARS) { stars_scene(); return; }
  if (H.anim == ANIM_HEX) { title_bar("Hexdump"); hex_scene(); return; }
  for (int c = 0; c < 40; c++) {
    int x = c * 8;
    for (int k = 0; k < 14; k++) {
      int row = H.rain[c] - k;
      if (row < 0) break;
      int y = row * 12 + 10;
      if (y - 10 >= gfx_y1 || y + 3 <= gfx_y0) continue;
      char ch[2] = {(char)('0' + (rnd() % 43)), 0};
      color_t col = k == 0 ? RGB(230, 255, 230) : gfx_mix(RGB(0, 0, 0), fg(), 32 - k * 2);
      gfx_text(&np_font_small, x, y, ch, col, 256);
    }
  }
}

/* ---- input */
static void mainframe_type(void) {
  static const char *const code[] = {
      "mov r0, #0x1F  ; ouvre le port", "ldr r1, =KERNEL_BASE", "bl  bypass_auth",
      "for k in keys: inject(k)", "if (root) { grant(ALL); }", "xor eax, eax  ; efface les traces",
      "payload = b'\\x90' * 64", "sudo chmod 777 /mainframe", "connect(0xDEAD, 0xBEEF);",
  };
  H.typed += 24;
  log_line(code[rnd_n((int)(sizeof code / sizeof code[0]))]);
  if (H.typed >= 300) {
    log_line("ACCES AUTORISE - bienvenue root");
    H.phase = PH_DONE;
  }
}

static void firewall_press(void) {
  char l[40], *o;
  if (H.pos >= H.gap && H.pos + 4 <= H.gap + H.gapw) {
    o = v2_put(l, "couche ");
    o = v2_put_uint(o, (uint32_t)(H.layer + 1));
    v2_put(o, " contournee");
    log_line(l);
    if (++H.layer == 5) {
      log_line("PARE-FEU DESACTIVE");
      H.phase = PH_DONE;
      return;
    }
    H.dir = H.dir > 0 ? H.dir + 1 : H.dir - 1;
  } else {
    H.fails++;
    log_line("ALERTE : intrusion detectee, recommence");
  }
  new_gap();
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
    if (v2_is_back(p) && t == TOOL_MATRIX && H.phase == PH_GAME) { /* back to the list of animations */
      H.phase = PH_CHOOSE;
      ui_frame(tool_scene, 0);
      continue;
    }
    if (v2_is_back(p)) return 0;
    if (H.phase == PH_DONE && v2_is_ok(p)) return 0;
    bool redraw = false;
    if (p) {
      redraw = true;
      switch (H.phase) {
        case PH_INPUT:
          if (v2_is_ok(p)) {
            strncpy(H.target, H.ed.len ? H.ed.text : "?", sizeof H.target - 1);
            log_cat("> ", H.target);
            H.phase = PH_RUN;
          } else {
            v2_edit_feed(&H.ed, p, k.held);
          }
          break;
        case PH_CHOOSE:
          if (p & V2_KB(eadk_key_up)) H.choice = (H.choice + choice_n() - 1) % choice_n();
          if (p & V2_KB(eadk_key_down)) H.choice = (H.choice + 1) % choice_n();
          if (v2_is_ok(p) && t == TOOL_MATRIX) {
            if (H.choice == ANIM_EYE || H.choice == ANIM_LYCORIS) {
              if (mz_eye_watch(H.choice == ANIM_LYCORIS) == STI_V2_QUIT) return STI_V2_QUIT;
              v2_keys_init(&k);
            } else {
              anim_start(H.choice);
            }
          } else if (v2_is_ok(p)) {
            strncpy(H.target, nets[H.choice], sizeof H.target - 1);
            H.count = 0;
            log_cat("attaque de ", H.target);
            H.phase = PH_RUN;
          }
          break;
        case PH_RUN:
          if (t == TOOL_CRACK && H.locked < (int)strlen(H.pass) && rnd_n(3) == 0) H.locked++;
          break;
        case PH_GAME:
          if (t == TOOL_FIREWALL && v2_is_ok(p)) firewall_press();
          if (t == TOOL_MAINFRAME) mainframe_type();
          if (t == TOOL_MATRIX && (p & V2_KB(eadk_key_up)) && H.speed > 1) H.speed--;
          if (t == TOOL_MATRIX && (p & V2_KB(eadk_key_down)) && H.speed < 6) H.speed++;
          break;
        default: break;
      }
    }
    uint32_t now = np_millis();
    if ((int32_t)(now - next) >= 0) {
      tick++;
      redraw = true;
      if (t == TOOL_MATRIX && H.phase == PH_GAME) {
        if (H.anim == ANIM_RAIN) {
          for (int c = 0; c < 40; c++)
            if (tick % H.rate[c] == 0 && ++H.rain[c] > 32) H.rain[c] = (uint8_t)rnd_n(4);
        } else if (H.anim == ANIM_RADAR) {
          H.angle += 4;
          for (int i = 0; i < 6; i++)
            if (H.blife[i] > 0) H.blife[i]--;
          if (rnd_n(12) == 0) { /* a blip where the sweep passes */
            int i = rnd_n(6), r = 20 + rnd_n(78);
            H.bx[i] = (int16_t)(SCREEN_W / 2 + cos256(H.angle) * r / 256);
            H.by[i] = (int16_t)(124 + sin256(H.angle) * r / 256);
            H.blife[i] = 256;
          }
        } else if (H.anim == ANIM_STARS) {
          for (int i = 0; i < 64; i++) {
            H.sz[i] = (int16_t)(H.sz[i] - 3);
            int x = SCREEN_W / 2 + H.sx[i] * 64 / NP_MAX(H.sz[i], 1), y = 124 + H.sy[i] * 64 / NP_MAX(H.sz[i], 1);
            if (H.sz[i] < 8 || x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H) {
              H.sx[i] = (int16_t)(rnd_n(321) - 160);
              H.sy[i] = (int16_t)(rnd_n(241) - 120);
              H.sz[i] = 255;
            }
          }
        } else if (H.anim == ANIM_HEX) {
          H.angle++;
          if (tick % 3 == 0) H.hexbase += 8;
        }
        next = now + (uint32_t)(20 * H.speed);
      } else if (H.phase == PH_GAME && t == TOOL_FIREWALL) {
        H.pos += H.dir;
        if (H.pos < 0 || H.pos > 276) H.dir = -H.dir, H.pos += 2 * H.dir;
        next = now + 25;
      } else if (H.phase == PH_GAME && t == TOOL_SAT) {
        uint64_t held = k.held;
        if (held & V2_KB(eadk_key_left)) H.ax -= 3;
        if (held & V2_KB(eadk_key_right)) H.ax += 3;
        if (held & V2_KB(eadk_key_up)) H.ay -= 3;
        if (held & V2_KB(eadk_key_down)) H.ay += 3;
        H.ax = H.ax < 8 ? 8 : H.ax > SCREEN_W - 8 ? SCREEN_W - 8 : H.ax;
        H.ay = H.ay < 36 ? 36 : H.ay > 205 ? 205 : H.ay;
        if (tick % 6 == 0) H.tx += rnd_n(3) - 1, H.ty += rnd_n(3) - 1; /* it drifts */
        int dx = H.ax - H.tx, dy = H.ay - H.ty;
        H.hold = dx * dx + dy * dy < 50 ? H.hold + 1 : 0;
        if (H.hold == 40) {
          log_line("LIAISON ETABLIE - flux video recu");
          H.phase = PH_DONE;
        }
        next = now + 30;
      } else if (H.phase == PH_RUN) {
        run_step();
        if (t == TOOL_CRACK && H.locked >= (int)strlen(H.pass)) {
          log_cat("MOT DE PASSE : ", H.pass);
          H.phase = PH_DONE;
        }
        next = now + (t == TOOL_CRACK ? 90 : 160 + (uint32_t)rnd_n(160));
      } else {
        next = now + 200; /* the cursor blinks */
      }
    }
    if (redraw) ui_frame(t == TOOL_MATRIX && H.phase == PH_GAME ? matrix_scene : tool_scene, 0);
    else np_sleep(6);
  }
}

int sti_v2_hacktools(void) {
  v2_wallpaper_invalidate();
  H.seed = np_millis() * 2654435761u | 1u;
  color_load();
  mz_eye_play(MZ_EYE_APP);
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
    if (p & V2_KB(eadk_key_up)) H.sel = (H.sel + N_TOOLS) % (N_TOOLS + 1), dirty = true;
    if (p & V2_KB(eadk_key_down)) H.sel = (H.sel + 1) % (N_TOOLS + 1), dirty = true;
    if (H.sel == ROW_COLOR && (p & (V2_KB(eadk_key_left) | V2_KB(eadk_key_right)))) {
      H.color = (H.color + ((p & V2_KB(eadk_key_left)) ? N_COLORS - 1 : 1)) % N_COLORS;
      color_save();
      dirty = true;
    }
    if (v2_is_ok(p) && H.sel < N_TOOLS) {
      if (run_tool(H.sel) == STI_V2_QUIT) return STI_V2_QUIT;
      v2_keys_init(&k);
      dirty = true;
    }
  }
}
