/* MZ V2 — Hacker: a menu of fake "hacker tools". Everything is visual only:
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
 *   Pluie Matrix       Up/Down speed */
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
    "Contournement pare-feu", "Acces mainframe", "Liaison satellite", "Pluie Matrix",
};
static const char *const tool_cmds[N_TOOLS] = {
    "wifiscan", "portscan", "crackpass", "traceip", "fwbypass", "mainframe", "satlink", "matrix",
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
static void color_save(void) {
  char buf[48], *o = v2_put(buf, "# MZ Hacker : couleur du texte\nC=");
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

static const char *const nets[] = {"Livebox-7A3F", "FreeWifi", "SFR_C2D8", "iPhone de Max",
                                   "CDI_Lycee", "Bbox-91E0", "NETGEAR42", "Salle_Info"};
#define N_NETS 6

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
      H.speed = 2;
      for (int c = 0; c < 40; c++) {
        H.rain[c] = (uint8_t)rnd_n(18);
        H.rate[c] = (uint8_t)(1 + rnd_n(3));
      }
      H.phase = PH_GAME;
      break;
    default: break;
  }
}

/* ---- drawing */
static void frame_bg(void) { gfx_fill(0, gfx_y0, SCREEN_W, gfx_y1 - gfx_y0, RGB(0, 0, 0)); }

static void title_bar(const char *title) {
  if (gfx_y0 < 24) {
    gfx_fill(0, 0, SCREEN_W, 22, fg_bar());
    gfx_mask(hack_logo16, 16, 16, 5, 3, fg(), 256);
    gfx_text(&np_font_small, 26, 15, title, fg(), 256);
    gfx_text_right(&np_font_small, SCREEN_W - 8, 15, "root@mz", fg_dim(), 256);
  }
}

static void footer(const char *hint) {
  if (gfx_y1 > 206) {
    gfx_fill(0, 206, SCREEN_W, 34, fg_bar());
    gfx_text(&np_font_small, 8, 219, "SIMULATION : aucune action reelle", fg_dim(), 256);
    gfx_text(&np_font_small, 8, 233, hint, fg(), 256);
  }
}

static void splash_scene(void *ctx) {
  int t = *(int *)ctx; /* 0..32 */
  frame_bg();
  color_t c = gfx_mix(RGB(0, 0, 0), fg(), t);
  gfx_mask(hack_logo64, 64, 64, SCREEN_W / 2 - 32, 62, c, 256);
  gfx_text_center(&np_font_title, SCREEN_W / 2, 158, "MZ HACKER", c, 256);
  gfx_text_center(&np_font_small, SCREEN_W / 2, 178, "outils de simulation", gfx_mix(RGB(0, 0, 0), fg(), t / 2), 256);
}

static void menu_scene(void *ctx) {
  (void)ctx;
  frame_bg();
  title_bar("MZ HACKER TOOLS");
  for (int i = 0; i <= N_TOOLS; i++) {
    int y = 38 + i * 19;
    if (y - 13 >= gfx_y1 || y + 6 <= gfx_y0) continue;
    bool sel = i == H.sel;
    if (sel) gfx_fill(4, y - 13, SCREEN_W - 8, 18, fg());
    color_t c = sel ? RGB(0, 0, 0) : fg();
    char l[48], *o = v2_put(l, sel ? "> " : "  ");
    v2_put(o, i == ROW_COLOR ? "Couleur du texte" : tool_names[i]);
    gfx_text(&np_font_small, 10, y, l, c, 256);
    if (i == ROW_COLOR) {
      o = v2_put(l, "< ");
      o = v2_put(o, colors[H.color].name);
      v2_put(o, " >");
      gfx_text_right(&np_font_small, SCREEN_W - 10, y, l, c, 256);
    } else {
      gfx_text_right(&np_font_small, SCREEN_W - 10, y, tool_cmds[i], sel ? RGB(0, 0, 0) : fg_dim(), sel ? 140 : 256);
    }
  }
  footer(H.sel == ROW_COLOR ? "< > couleur   Back quitter" : "OK lancer   Back quitter");
}

static void draw_log(int y0, int max) {
  int first = H.count > max ? H.count - max : 0;
  for (int i = first; i < H.count; i++) {
    int y = y0 + (i - first) * LINE_H;
    if (y - 10 >= gfx_y1 || y + 3 <= gfx_y0) continue;
    bool last = i == H.count - 1;
    gfx_text(&np_font_small, 8, y, H.log[i], last && H.phase == PH_DONE ? RGB(255, 255, 255) : fg(), 256);
  }
}

static void bar(int y, int now, int total) {
  if (gfx_y0 < y + 5 && gfx_y1 > y) {
    gfx_fill(8, y, SCREEN_W - 16, 5, fg_bar());
    gfx_fill(8, y, (SCREEN_W - 16) * now / (total ? total : 1), 5, fg());
  }
}

static const char *hint(void) {
  switch (H.phase) {
    case PH_INPUT: return "OK valider   <- effacer   Back menu";
    case PH_CHOOSE: return "Haut/Bas choisir   OK attaquer";
    case PH_DONE: return "Termine.  OK ou Back : menu";
    default: break;
  }
  switch (H.tool) {
    case TOOL_CRACK: return "Touches : accelerer   Back menu";
    case TOOL_FIREWALL: return "OK : passer la couche   Back menu";
    case TOOL_MAINFRAME: return "Tape vite !   Back menu";
    case TOOL_SAT: return "Fleches : viser   Back menu";
    case TOOL_MATRIX: return "Haut/Bas vitesse   Back menu";
    default: return "En cours...   Back menu";
  }
}

static void tool_scene(void *ctx) {
  (void)ctx;
  frame_bg();
  title_bar(tool_names[H.tool]);
  int t = H.tool;
  bool game = t == TOOL_FIREWALL || t == TOOL_SAT || t == TOOL_CRACK || H.phase == PH_INPUT;
  draw_log(38, H.phase == PH_CHOOSE ? 1 : t == TOOL_SAT ? 2 : game ? 9 : LOG_LINES);
  if (H.phase == PH_INPUT && gfx_y0 < 200 && gfx_y1 > 170) {
    /* the prompt, with a blinking cursor */
    char l[48], *o = v2_put(l, "> ");
    o = v2_put(o, H.ed.text);
    if ((np_millis() / 400) & 1) v2_put(o, "_");
    gfx_fill(4, 172, SCREEN_W - 8, 22, fg_bar());
    gfx_text(&np_font_body, 10, 189, l, fg(), 256);
  }
  if (H.phase == PH_CHOOSE) {
    for (int i = 0; i < N_NETS; i++) {
      int y = 62 + i * 18;
      if (y - 13 >= gfx_y1 || y + 5 <= gfx_y0) continue;
      bool sel = i == H.choice;
      if (sel) gfx_fill(4, y - 13, SCREEN_W - 8, 17, fg());
      char l[40], *o = v2_put(l, sel ? "> " : "  ");
      o = v2_put(o, nets[i]);
      gfx_text(&np_font_small, 10, y, l, sel ? RGB(0, 0, 0) : fg(), 256);
      int bars = 1 + (7 * (i + 3)) % 4;
      for (int b = 0; b < 4; b++)
        gfx_fill(SCREEN_W - 40 + b * 7, y - 2 - b * 2, 5, 3 + b * 2, b < bars ? (sel ? RGB(0, 0, 0) : fg()) : fg_bar());
    }
  }
  if (t == TOOL_CRACK && H.phase != PH_INPUT && gfx_y0 < 200 && gfx_y1 > 168) {
    char shown[16];
    int n = (int)strlen(H.pass);
    for (int i = 0; i < n; i++) shown[i] = i < H.locked ? H.pass[i] : (char)('!' + rnd_n(90));
    shown[n] = 0;
    gfx_text_scaled(&np_font_small, 40, 194, shown, H.phase == PH_DONE ? RGB(255, 255, 255) : fg(), 2);
  }
  if (t == TOOL_FIREWALL && H.phase == PH_GAME && gfx_y0 < 200 && gfx_y1 > 150) {
    /* the layer: a bar, its gap, the moving cursor */
    gfx_fill(20, 160, 280, 14, fg_bar());
    gfx_fill(20 + H.gap, 160, H.gapw, 14, fg_dim());
    gfx_fill(20 + H.pos, 154, 4, 26, RGB(255, 255, 255));
    char l[40], *o = v2_put(l, "couche ");
    o = v2_put_uint(o, (uint32_t)(H.layer + 1));
    o = v2_put(o, "/5   alertes ");
    v2_put_uint(o, (uint32_t)H.fails);
    gfx_text(&np_font_small, 20, 194, l, fg(), 256);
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
    if (gfx_y0 < 200 && gfx_y1 > 186) gfx_text_right(&np_font_small, SCREEN_W - 8, 196, l, fg(), 256);
    bar(200, sig, 100);
  }
  if (t == TOOL_MAINFRAME && H.phase == PH_GAME) bar(200, H.typed, 300);
  if (H.phase == PH_RUN && (t == TOOL_PORTS || t == TOOL_TRACE)) bar(200, H.step, 10);
  if (t == TOOL_CRACK && H.phase != PH_INPUT) bar(200, H.locked, (int)strlen(H.pass));
  footer(hint());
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
      color_t col = k == 0 ? RGB(230, 255, 230) : gfx_mix(RGB(0, 0, 0), fg(), 32 - k * 2);
      gfx_text(&np_font_small, x, y, ch, col, 256);
    }
  }
  footer(hint());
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
          if (p & V2_KB(eadk_key_up)) H.choice = (H.choice + N_NETS - 1) % N_NETS;
          if (p & V2_KB(eadk_key_down)) H.choice = (H.choice + 1) % N_NETS;
          if (v2_is_ok(p)) {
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
      if (t == TOOL_MATRIX) {
        for (int c = 0; c < 40; c++)
          if (tick % H.rate[c] == 0 && ++H.rain[c] > 32) H.rain[c] = (uint8_t)rnd_n(4);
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
        H.ay = H.ay < 30 ? 30 : H.ay > 195 ? 195 : H.ay;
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
    if (redraw) ui_frame(t == TOOL_MATRIX ? matrix_scene : tool_scene, 0);
    else np_sleep(6);
  }
}

static void splash(void) {
  v2_keys_t k;
  v2_keys_init(&k);
  uint32_t start = np_millis();
  for (;;) {
    uint32_t e = np_millis() - start;
    if (e > 1300 || v2_poll(&k)) break;
    int t = e < 500 ? (int)(e * 32 / 500) : 32;
    ui_frame(splash_scene, &t);
    np_sleep(20);
  }
}

int sti_v2_hacktools(void) {
  v2_wallpaper_invalidate();
  H.seed = np_millis() * 2654435761u | 1u;
  color_load();
  splash();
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
