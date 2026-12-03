/* MZ V2 — Tamagotchi: a virtual pet, in place of "Mes apps" on the home screen.
 *
 * An egg hatches into one of three pets, drawn at random: an axolotl, a dragon
 * or a fox. It grows (Bebe, Enfant, Adulte), gets hungry, bored, tired and
 * dirty, leaves droppings, falls ill, throws tantrums, and dies if it is left
 * without care: then a new egg comes (the next generation).
 *
 * The screen: the gauges as small icons over the room, the room, and a row of
 * nine icon buttons (the name of the selected one floats above it).
 *   Manger    Repas (+faim, +poids) or Friandise (+joie, too many make it ill)
 *   Jouer     eight games, each with its record: Gauche ou droite, Attrape-fruits,
 *             Saut, Memoire, Gobelets, Chifoumi, Reflexe, Plus ou moins
 *   Laver     cleans the droppings and the pet
 *   Dormir    lights off: it sleeps and gets its energy back (Reveiller)
 *   Soigner   medicine when it is ill (one or two doses)
 *   Gronder   during a tantrum (a "!" without a need): discipline; else it is sad
 *   Etat      age, weight, discipline, generation, forgotten care, all the gauges
 *   Boutique  by department (hats, face, neck, decors, furniture), one item on sale
 *             each day; what is selected is tried on
 *   Options   Personnaliser (theme Kawaii or Realiste, colour, black and white,
 *             the dragon's style, head, face, neck, decor, furniture), rename it,
 *             or a new egg (each species has its own egg)
 *
 * Time goes on while the calculator is on, the app open or not (the clock of the
 * Control Center counts the time switched off when the date was set). While it
 * was not watched, the pet cannot die: its health stops at 5.
 * Everything is kept in mztama2.py. Arrows choose, OK acts, Back leaves. */
#include <math.h>
#include <string.h>
#include "sti_v2_ui.h"

/* The save is always SAVE_LEN bytes: Epsilon's storage rewrites a record of the same size in place, while a
 * record that changes size has to be removed and added again, which can fail (then nothing was saved). */
#define SAVE_NAME "mztama2.py"
#define OLD_SAVE_NAME "mztama.py" /* (variable size, from before) */
#define SAVE_LEN 480
enum { SP_AXOLOTL, SP_DRAGON, SP_FOX, N_SPECIES };
enum { ST_EGG, ST_BABY, ST_CHILD, ST_ADULT, ST_DEAD };
enum { S_HUNGER, S_HAPPY, S_ENERGY, S_HYGIENE, S_HEALTH, N_STATS };
enum { G_SIDE, G_CATCH, G_JUMP, G_SIMON, G_CUPS, G_RPS, G_REFLEX, G_GUESS, N_GAMES };

static const char *const species_name[N_SPECIES] = {"Axolotl", "Dragon", "Renard"};
static const char *const default_name[N_SPECIES] = {"Axolo", "Draco", "Roukie"};
static const char *const stage_name[] = {"Oeuf", "Bebe", "Enfant", "Adulte", "Etoile"};
static const char *const stat_name[N_STATS] = {"Faim", "Joie", "Energie", "Hygiene", "Sante"};

#define EGG_MS 20000u      /* time watched before the egg hatches */
#define CHILD_AGE 60u      /* minutes */
#define ADULT_AGE 360u
#define CATCHUP_MAX 1440u  /* minutes counted while the app was closed, at most */
#define ROOM_Y 28   /* the room, under the header */
#define FLOOR_Y 162
#define GROUND 190
#define ROOM_B 208  /* then the row of buttons */

/* ------------------------------------------------------------------ state */
typedef struct {
  uint8_t species, stage, sick, asleep, poops, caprice, medicine, snacks;
  uint8_t theme, color, mono, head, face, neck, decor, furn; /* Personnaliser (kept for the next eggs) */
  uint8_t style;   /* the dragon's style */
  int coins;       /* earned by caring for it, spent in the Boutique */
  uint64_t owned;  /* the items bought (bits of shop[]) */
  int best[N_GAMES];
  char name[13];
  float stat[N_STATS]; /* 0..100 */
  float discipline;    /* 0..100 */
  int weight;          /* grams */
  uint32_t age;        /* minutes lived */
  uint32_t egg_ms;
  int mistakes, generation, poop_timer, caprice_min;
  int zero_min[2];     /* minutes spent at 0 in hunger and joy (forgotten care) */
  uint32_t last_ms;    /* np_millis() of the last minute counted */
  int32_t last_wall;   /* wall-clock minute of the last save, -1: unknown */
} pet_t;
static pet_t P;

enum { FX_NONE, FX_EAT, FX_SNACK, FX_WASH, FX_HEAL, FX_SCOLD, FX_LOVE, FX_NO, FX_HATCH, FX_EVOLVE };
static struct {
  uint32_t t;            /* animation clock, ms */
  float x, tx;           /* position on the floor, target */
  int dir;               /* 1: looks right, -1: left */
  int fx;
  uint32_t fx_t0;
  char msg[44];
  uint32_t msg_until;
  int sel;
  uint32_t seed;
  uint32_t blink_at;
  int game_look;         /* Gauche ou droite: -1, 0 (front), 1 */
  bool freeze;           /* it stays where it is (Personnaliser) */
  int coin_gain;         /* the last coins earned, floating up */
  uint32_t coin_t0;
  float lift;            /* height of a jump (Saut) */
} A;

static uint32_t rnd(void) {
  A.seed ^= A.seed << 13;
  A.seed ^= A.seed >> 17;
  A.seed ^= A.seed << 5;
  return A.seed;
}
static int rnd_n(int n) { return (int)(rnd() % (uint32_t)n); }
static float minf(float a, float b) { return a < b ? a : b; }
static float maxf(float a, float b) { return a > b ? a : b; }
static float clampf(float v) { return v < 0 ? 0 : v > 100 ? 100 : v; }

static void say(const char *s, uint32_t ms) {
  strncpy(A.msg, s, sizeof A.msg - 1);
  A.msg[sizeof A.msg - 1] = 0;
  A.msg_until = A.t + ms;
}
static void say2(const char *a, const char *b, uint32_t ms) {
  char l[44];
  strncpy(l, a, 43);
  l[43] = 0;
  strncat(l, b, 43 - strlen(l));
  say(l, ms);
}
static void effect(int fx) {
  A.fx = fx;
  A.fx_t0 = A.t;
}
static uint32_t fx_age(void) { return A.t - A.fx_t0; }
static void earn(int n) {
  if (n <= 0) return;
  P.coins = NP_MIN(P.coins + n, 99999);
  A.coin_gain = n, A.coin_t0 = A.t;
}

/* ------------------------------------------------------------------ wall clock */
static int32_t wall_minutes(void) {
  sti_datetime_t d = sti_v2_now();
  if (!d.valid || d.year < 2000) return -1;
  int32_t days = 0;
  for (int y = 2000; y < d.year; y++) days += (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ? 366 : 365;
  for (int m = 1; m < d.month; m++) days += sti_v2_days_in_month(d.year, m);
  days += d.day - 1;
  return days * 1440 + d.hour * 60 + d.minute;
}

/* ------------------------------------------------------------------ save */
static void new_egg(int generation) {
  pet_t old = P;
  memset(&P, 0, sizeof P);
  P.theme = old.theme, P.color = old.color, P.mono = old.mono, P.head = old.head, P.face = old.face;
  P.neck = old.neck, P.decor = old.decor, P.furn = old.furn;
  P.coins = old.coins, P.owned = old.owned; /* the coins, the things bought and the records stay */
  memcpy(P.best, old.best, sizeof P.best);
  P.stage = ST_EGG;
  P.species = (uint8_t)rnd_n(N_SPECIES); /* its egg tells which */
  P.style = (uint8_t)rnd_n(4);           /* (a dragon's style) */
  for (int i = 0; i < N_STATS; i++) P.stat[i] = 80;
  P.stat[S_HEALTH] = 100;
  P.discipline = 0;
  P.weight = 5;
  P.generation = generation;
  P.poop_timer = 90;
  P.last_ms = np_millis();
  P.last_wall = wall_minutes();
  strcpy(P.name, "?");
}

static int field(const char *s, uint32_t n, const char *key, int def) {
  size_t k = strlen(key);
  for (uint32_t i = 0; i + k < n; i++) {
    if ((i && s[i - 1] != '\n') || memcmp(s + i, key, k)) continue;
    uint32_t j = i + (uint32_t)k;
    bool neg = j < n && s[j] == '-';
    if (neg) j++;
    if (j >= n || s[j] < '0' || s[j] > '9') return def;
    int v = 0;
    while (j < n && s[j] >= '0' && s[j] <= '9') v = v * 10 + (s[j++] - '0');
    return neg ? -v : v;
  }
  return def;
}

static bool load(void) {
  uint32_t n = 0;
  const char *s = (const char *)np_file_read(SAVE_NAME, &n);
  if (!s || !n || field(s, n, "V=", 0) != 1) s = (const char *)np_file_read(OLD_SAVE_NAME, &n);
  if (!s || !n || field(s, n, "V=", 0) != 1) return false;
  memset(&P, 0, sizeof P);
  P.species = (uint8_t)NP_CLAMP(field(s, n, "S=", 0), 0, N_SPECIES - 1);
  P.stage = (uint8_t)NP_CLAMP(field(s, n, "G=", 0), ST_EGG, ST_DEAD);
  for (int i = 0; i < N_STATS; i++) {
    char key[4] = {'0' + (char)i, '=', 0};
    P.stat[i] = clampf((float)field(s, n, key, 800) / 10.f);
  }
  P.discipline = clampf((float)field(s, n, "D=", 0) / 10.f);
  P.weight = NP_CLAMP(field(s, n, "W=", 5), 1, 99);
  P.age = (uint32_t)NP_MAX(field(s, n, "A=", 0), 0);
  P.egg_ms = (uint32_t)NP_MAX(field(s, n, "E=", 0), 0);
  P.sick = field(s, n, "K=", 0) != 0;
  P.medicine = (uint8_t)NP_CLAMP(field(s, n, "Q=", 0), 0, 3);
  P.asleep = field(s, n, "Z=", 0) != 0;
  P.poops = (uint8_t)NP_CLAMP(field(s, n, "P=", 0), 0, 4);
  P.snacks = (uint8_t)NP_CLAMP(field(s, n, "J=", 0), 0, 9);
  P.mistakes = NP_MAX(field(s, n, "M=", 0), 0);
  P.generation = NP_MAX(field(s, n, "R=", 1), 1);
  P.poop_timer = field(s, n, "T=", 90);
  P.zero_min[0] = field(s, n, "H=", 0);
  P.zero_min[1] = field(s, n, "B=", 0);
  P.last_ms = (uint32_t)field(s, n, "L=", 0);
  P.last_wall = field(s, n, "C=", -1);
  P.theme = (uint8_t)NP_CLAMP(field(s, n, "X=", 0), 0, 1);
  P.color = (uint8_t)NP_CLAMP(field(s, n, "Y=", 0), 0, 7);
  P.mono = field(s, n, "NB=", 0) != 0;
  P.style = (uint8_t)NP_CLAMP(field(s, n, "DS=", 0), 0, 3);
  P.head = (uint8_t)NP_CLAMP(field(s, n, "AH=", 0), 0, 10);
  P.face = (uint8_t)NP_CLAMP(field(s, n, "AF=", 0), 0, 6);
  P.neck = (uint8_t)NP_CLAMP(field(s, n, "AN=", 0), 0, 6);
  if (field(s, n, "AH=", -1) < 0) { /* a save from before: one accessory */
    static const uint8_t h[7] = {0, 1, 3, 0, 0, 2, 4}, f[7] = {0, 0, 0, 1, 0, 0, 0}, k[7] = {0, 0, 0, 0, 1, 0, 0};
    int u = NP_CLAMP(field(s, n, "U=", 0), 0, 6);
    P.head = h[u], P.face = f[u], P.neck = k[u];
  }
  P.decor = (uint8_t)NP_CLAMP(field(s, n, "O=", 0), 0, 8);
  P.furn = (uint8_t)NP_CLAMP(field(s, n, "F=", 0), 0, 9);
  P.coins = NP_CLAMP(field(s, n, "$=", 0), 0, 99999);
  P.owned = (uint64_t)(uint32_t)field(s, n, "I=", 0) | (uint64_t)(uint32_t)field(s, n, "I2=", 0) << 30;
  if (field(s, n, "I=", -1) < 0) P.owned = 0x3FFF; /* a pet from before the Boutique keeps what it wears */
  for (int i = 0; i < N_GAMES; i++) {
    char key[4] = {'G', '0' + (char)i, '=', 0};
    P.best[i] = NP_CLAMP(field(s, n, key, 0), 0, 999);
  }
  strcpy(P.name, default_name[P.species]);
  for (uint32_t i = 0; i + 3 < n; i++) {
    if (s[i] != 'N' || s[i + 1] != '=' || s[i + 2] != '"' || (i && s[i - 1] != '\n')) continue;
    int k = 0;
    for (uint32_t j = i + 3; j < n && s[j] != '"' && s[j] != '\n' && k < 12; j++) P.name[k++] = s[j];
    P.name[k] = 0;
    break;
  }
  if (!P.name[0]) strcpy(P.name, default_name[P.species]);
  return true;
}

static char *kv(char *o, const char *key, int v) {
  o = v2_put(o, key);
  if (v < 0) *o++ = '-', v = -v;
  o = v2_put_uint(o, (uint32_t)v);
  return v2_put(o, "\n");
}

static void save(void) {
  char buf[SAVE_LEN + 64], *o = v2_put(buf, "# MZ Tamagotchi (ne pas modifier)\n");
  P.last_wall = wall_minutes();
  o = kv(o, "V=", 1);
  o = kv(o, "S=", P.species);
  o = kv(o, "G=", P.stage);
  for (int i = 0; i < N_STATS; i++) {
    char key[4] = {'0' + (char)i, '=', 0};
    o = kv(o, key, (int)(P.stat[i] * 10.f + .5f));
  }
  o = kv(o, "D=", (int)(P.discipline * 10.f + .5f));
  o = kv(o, "W=", P.weight);
  o = kv(o, "A=", (int)P.age);
  o = kv(o, "E=", (int)P.egg_ms);
  o = kv(o, "K=", P.sick);
  o = kv(o, "Q=", P.medicine);
  o = kv(o, "Z=", P.asleep);
  o = kv(o, "P=", P.poops);
  o = kv(o, "J=", P.snacks);
  o = kv(o, "M=", P.mistakes);
  o = kv(o, "R=", P.generation);
  o = kv(o, "T=", P.poop_timer);
  o = kv(o, "H=", P.zero_min[0]);
  o = kv(o, "B=", P.zero_min[1]);
  o = kv(o, "L=", (int)(P.last_ms & 0x7FFFFFFF));
  o = kv(o, "C=", P.last_wall);
  o = kv(o, "X=", P.theme);
  o = kv(o, "Y=", P.color);
  o = kv(o, "NB=", P.mono);
  o = kv(o, "DS=", P.style);
  o = kv(o, "AH=", P.head);
  o = kv(o, "AF=", P.face);
  o = kv(o, "AN=", P.neck);
  o = kv(o, "O=", P.decor);
  o = kv(o, "F=", P.furn);
  o = kv(o, "$=", P.coins);
  o = kv(o, "I=", (int)(P.owned & 0x3FFFFFFF));
  o = kv(o, "I2=", (int)(P.owned >> 30 & 0x3FFFFFFF));
  for (int i = 0; i < N_GAMES; i++) {
    char key[4] = {'G', '0' + (char)i, '=', 0};
    o = kv(o, key, P.best[i]);
  }
  o = v2_put(o, "N=\"");
  o = v2_put(o, P.name);
  o = v2_put(o, "\"\n");
  if (o > buf + SAVE_LEN) return; /* (cannot be: at most about 420 bytes) */
  while (o < buf + SAVE_LEN - 1) *o++ = ' ';
  *o++ = '\n';
  np_file_write(SAVE_NAME, buf, SAVE_LEN);
}

/* ------------------------------------------------------------------ life */
static bool needs_care(void) {
  if (P.stage == ST_EGG || P.stage == ST_DEAD) return false;
  return P.stat[S_HUNGER] < 25 || P.stat[S_HAPPY] < 25 || P.poops >= 2 || P.sick ||
         (P.stat[S_ENERGY] < 15 && !P.asleep) || P.caprice;
}

static bool majestic(void) { return P.stage == ST_ADULT && P.mistakes <= 2; }

/* one minute of the pet's life; live: watched (it can die), else catching up */
static void live_minute(bool live) {
  if (P.stage == ST_EGG || P.stage == ST_DEAD) return;
  const float h = 1.f / 60.f;
  P.age++;
  if (P.asleep) {
    P.stat[S_HUNGER] -= 4 * h;
    P.stat[S_ENERGY] += 30 * h;
    P.stat[S_HAPPY] -= 2 * h;
    if (P.stat[S_ENERGY] >= 100) {
      P.asleep = 0;
      if (live) say2(P.name, " se reveille !", 2500);
    }
  } else {
    P.stat[S_HUNGER] -= 10 * h;
    P.stat[S_ENERGY] -= 7 * h;
    P.stat[S_HAPPY] -= 7 * h;
    if (P.stat[S_ENERGY] <= 0) {
      P.asleep = 1; /* it falls asleep where it stands */
      if (live) say2(P.name, " s'endort d'epuisement", 2500);
    }
    if (--P.poop_timer <= 0) {
      if (P.poops < 4) P.poops++;
      P.poop_timer = 110 + rnd_n(70);
    }
    /* tantrums: a call without a need, a quarter of an hour */
    if (P.caprice) {
      if (++P.caprice_min > 15) P.caprice = 0;
    } else if (rnd_n(200) == 0 && P.discipline < 100) {
      P.caprice = 1, P.caprice_min = 0;
    }
  }
  P.stat[S_HYGIENE] -= (4 + 8 * P.poops) * h;
  if (P.age % 120 == 0 && P.snacks) P.snacks--;
  /* a coin an hour while it is doing well */
  if (P.age % 60 == 0 && P.stat[S_HEALTH] > 60 && P.stat[S_HUNGER] > 30 && P.stat[S_HAPPY] > 30) P.coins++;
  if (P.age % 60 == 0 && !P.sick) {
    int risk = (P.stat[S_HYGIENE] < 25) + (P.poops >= 3) + (P.snacks >= 4) + (P.stat[S_HUNGER] <= 0);
    if (rnd_n(100) < risk * 15) {
      P.sick = 1, P.medicine = (uint8_t)(1 + rnd_n(2));
      if (live) say2(P.name, " est malade !", 3000);
    }
  }
  float dh = 0;
  if (P.sick) dh -= 8;
  if (P.stat[S_HUNGER] <= 0) dh -= 10;
  if (P.stat[S_HAPPY] <= 0) dh -= 4;
  if (P.stat[S_HYGIENE] <= 0) dh -= 3;
  if (!P.sick && P.stat[S_HUNGER] > 30 && P.stat[S_HAPPY] > 20) dh += 5;
  P.stat[S_HEALTH] += dh * h;
  for (int i = 0; i < N_STATS; i++) P.stat[i] = clampf(P.stat[i]);
  for (int i = 0; i < 2; i++) {
    int s = i ? S_HAPPY : S_HUNGER;
    if (P.stat[s] <= 0) {
      if (++P.zero_min[i] == 60) P.mistakes++;
    } else {
      P.zero_min[i] = 0;
    }
  }
  if (P.stage == ST_BABY && P.age >= CHILD_AGE) {
    P.stage = ST_CHILD;
    if (live) effect(FX_EVOLVE), say2(P.name, " a grandi : Enfant !", 3500);
    earn(25);
  } else if (P.stage == ST_CHILD && P.age >= ADULT_AGE) {
    P.stage = ST_ADULT;
    if (live) effect(FX_EVOLVE), say(majestic() ? "Adulte majestueux !" : "Il est devenu adulte !", 3500);
    earn(majestic() ? 60 : 30);
  }
  if (P.stat[S_HEALTH] <= 0) {
    if (live) {
      P.stage = ST_DEAD;
      P.asleep = 0;
    } else {
      P.stat[S_HEALTH] = 5;
    }
  }
}

/* the minutes gone by since the last visit (catch up, it cannot die) */
static void catch_up(void) {
  uint32_t now = np_millis();
  int32_t wall = wall_minutes();
  uint32_t el = 0;
  if (wall >= 0 && P.last_wall >= 0 && wall >= P.last_wall) el = (uint32_t)(wall - P.last_wall);
  else if (P.last_ms && now >= P.last_ms) el = (now - P.last_ms) / 60000;
  if (el > CATCHUP_MAX) el = CATCHUP_MAX;
  for (uint32_t i = 0; i < el; i++) live_minute(false);
  P.last_ms = now;
}

/* ------------------------------------------------------------------ drawing */
/* Two themes. Kawaii: flat colours, a dark outline. Realistic: every part is
 * lit as a volume (light from the top left, a highlight on the glossy ones) and
 * textured in the pet's own coordinates (skin speckles, scales, fur, horn rings,
 * membranes), the outlines are a darker shade of the part, the eyes have an iris. */
#define OUT RGB(24, 16, 22)
static float S;      /* scale of the pet */
static float PX, PY; /* its ground point */
static int DIR;
static float SQ = 1; /* vertical squash (breathing, sleeping) */
static float LOOKF;  /* 1: the pupils look where it faces, 0: at you */
static bool REAL;    /* the realistic theme */
enum { MAT_PLAIN, MAT_SKIN, MAT_SCALE, MAT_FUR, MAT_HORN, MAT_MEMBRANE };
static int MAT;          /* the material of the next parts */
static uint32_t IRIS;    /* realistic eyes: iris colour */
static int PUPIL;        /* 0 round, 1 slit, 2 large and dark (axolotl) */
static uint32_t BODY;    /* the main colour (eyelids) */
#define RND(v) ((long)floorf((v) + .5f))

static bool MONO; /* the pet in black and white */
static uint32_t mono(uint32_t rgb) {
  if (!MONO) return rgb;
  uint32_t y = ((rgb >> 16 & 255) * 77 + (rgb >> 8 & 255) * 150 + (rgb & 255) * 29) >> 8;
  return y * 0x010101u;
}
static color_t C(uint32_t rgb) { return gfx_rgb(mono(rgb)); }
static float X(float v) { return PX + v * S * (float)DIR; }
static float Y(float v) { return PY + v * S * SQ; }

static uint32_t hash2(int x, int y) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
static color_t *pix(int x, int y) { return &gfx_buf[(y - gfx_y0) * SCREEN_W + x]; }

static void ell(float cx, float cy, float rx, float ry, color_t c, int a) {
  if (rx < .5f || ry < .5f) return;
  int y0 = (int)floorf(cy - ry), y1 = (int)ceilf(cy + ry);
  if (y0 < gfx_y0) y0 = gfx_y0;
  if (y1 > gfx_y1 - 1) y1 = gfx_y1 - 1;
  for (int y = y0; y <= y1; y++) {
    float dy = ((float)y + .5f - cy) / ry, q = 1 - dy * dy;
    if (q <= 0) continue;
    float dx = rx * sqrtf(q);
    int xa = (int)RND(cx - dx), xb = (int)RND(cx + dx);
    if (xb <= xa) continue;
    if (a >= 256) gfx_fill(xa, y, xb - xa, 1, c);
    else gfx_fill_alpha(xa, y, xb - xa, 1, c, a);
  }
}

/* the texture of a material at (lu, lv), in pet units: a factor near 1 */
static float texture(int mat, float lu, float lv) {
  switch (mat) {
    case MAT_SKIN: {
      uint32_t h = hash2((int)floorf(lu * .7f), (int)floorf(lv * .7f));
      return (h & 63) == 0 ? .9f : .98f + (float)((h >> 8) & 15) * .0025f;
    }
    case MAT_SCALE: {
      float rv = lv / 3.4f;
      int row = (int)floorf(rv);
      float cu = lu / 4.6f + ((row & 1) ? .5f : 0), fx = cu - floorf(cu) - .5f, fy = rv - (float)row;
      float d = fx * fx * 1.6f + fy * fy;
      return d > .62f ? .9f : 1.04f - d * .15f;
    }
    case MAT_FUR: {
      uint32_t h = hash2((int)floorf(lu * 1.3f + lv * .25f), (int)floorf(lv * .3f));
      return .93f + (float)(h & 255) * .0005f;
    }
    case MAT_HORN: return ((int)floorf(lv * .45f) & 1) ? .95f : 1.03f;
    case MAT_MEMBRANE: {
      uint32_t h = hash2((int)floorf(lu * .5f), (int)floorf(lv * .5f));
      return .94f + (float)(h & 15) * .007f;
    }
    default: return 1;
  }
}
static float gloss_of(int mat) {
  return mat == MAT_SKIN ? 1.f : mat == MAT_SCALE ? .7f : mat == MAT_HORN ? .6f : mat == MAT_PLAIN ? .8f : .15f;
}

/* one lit pixel: (u, v, nz) the normal of the volume */
static void shade_px(int x, int y, float u, float v, float nz, const float *rgb, float gloss, int mat) {
  float d = -.42f * u - .5f * v + .76f * nz;
  if (d < 0) d = 0;
  float k = .66f + .48f * d; /* soft: a bright ambient, the light only models */
  if (mat != MAT_PLAIN) k *= texture(mat, ((float)x - PX) / S * (float)DIR, ((float)y - PY) / S);
  float sp = d > .86f ? (d - .86f) * 7.f : 0;
  sp = sp * sp * gloss * 230.f;
  int r = (int)(rgb[0] * k + sp), g = (int)(rgb[1] * k + sp), b = (int)(rgb[2] * k + sp);
  r = r > 255 ? 255 : r, g = g > 255 ? 255 : g, b = b > 255 ? 255 : b;
  *pix(x, y) = RGB(r, g, b);
}
static void split(uint32_t c, float *f) {
  f[0] = (float)(c >> 16 & 255), f[1] = (float)(c >> 8 & 255), f[2] = (float)(c & 255);
}

static void ell_real(float cx, float cy, float rx, float ry, uint32_t rgb, int mat) {
  if (rx < .5f || ry < .5f) return;
  float f[3], gl = gloss_of(mat);
  split(mono(rgb), f);
  int y0 = NP_MAX((int)floorf(cy - ry), gfx_y0), y1 = NP_MIN((int)ceilf(cy + ry), gfx_y1 - 1);
  for (int y = y0; y <= y1; y++) {
    float v = ((float)y + .5f - cy) / ry, q = 1 - v * v;
    if (q <= 0) continue;
    float dx = rx * sqrtf(q);
    int xa = NP_MAX((int)RND(cx - dx), 0), xb = NP_MIN((int)RND(cx + dx), SCREEN_W);
    for (int x = xa; x < xb; x++) {
      float u = ((float)x + .5f - cx) / rx, w = 1 - u * u - v * v;
      shade_px(x, y, u, v, w > 0 ? sqrtf(w) : 0, f, gl, mat);
    }
  }
}

/* a triangle; with real != 0, lit and textured (rgb), else flat (c, a) */
static void tri_any(float x0, float y0, float x1, float y1, float x2, float y2, color_t c, int a, bool real,
                    uint32_t rgb, int mat) {
  float lo = minf(y0, minf(y1, y2)), hi = maxf(y0, maxf(y1, y2));
  int ya = NP_MAX((int)floorf(lo), gfx_y0), yb = NP_MIN((int)ceilf(hi), gfx_y1 - 1);
  const float xs[3] = {x0, x1, x2}, ys[3] = {y0, y1, y2};
  float f[3], gl = gloss_of(mat);
  split(mono(rgb), f);
  for (int y = ya; y <= yb; y++) {
    float yc = (float)y + .5f, mn = 1e9f, mx = -1e9f;
    for (int e = 0; e < 3; e++) {
      float xa = xs[e], ya2 = ys[e], xb = xs[(e + 1) % 3], yb2 = ys[(e + 1) % 3];
      if ((yc < ya2) == (yc < yb2)) continue;
      float x = xa + (yc - ya2) * (xb - xa) / (yb2 - ya2);
      mn = minf(mn, x), mx = maxf(mx, x);
    }
    if (mx < mn) continue;
    int l = (int)RND(mn), r = (int)RND(mx);
    if (r <= l) continue;
    if (real) {
      float v = hi > lo ? (yc - lo) / (hi - lo) * 1.6f - .8f : 0, w = (float)(r - l);
      for (int x = NP_MAX(l, 0); x < NP_MIN(r, SCREEN_W); x++) {
        float u = ((float)x - (float)l) / w * 1.2f - .6f;
        shade_px(x, y, u, v, .62f, f, gl * .5f, mat);
      }
    } else if (a >= 256) {
      gfx_fill(l, y, r - l, 1, c);
    } else {
      gfx_fill_alpha(l, y, r - l, 1, c, a);
    }
  }
}
static void tri(float x0, float y0, float x1, float y1, float x2, float y2, color_t c, int a) {
  tri_any(x0, y0, x1, y1, x2, y2, c, a, false, 0, 0);
}

static uint32_t darker(uint32_t rgb) { return gfx_lerp888(rgb, 0x281418, REAL ? 105 : 256); }

/* a part with its outline (E, T) or a detail without (D, DT), in pet units */
static void E(float x, float y, float rx, float ry, uint32_t rgb) {
  if (REAL) {
    float o = .8f + .4f * S;
    ell(X(x), Y(y), rx * S + o, ry * S * SQ + o, C(darker(rgb)), 256);
    ell_real(X(x), Y(y), rx * S, ry * S * SQ, rgb, MAT);
    return;
  }
  float o = 1.6f + .6f * S;
  ell(X(x), Y(y), rx * S + o, ry * S * SQ + o, OUT, 256);
  ell(X(x), Y(y), rx * S, ry * S * SQ, C(rgb), 256);
}
static void D(float x, float y, float rx, float ry, uint32_t rgb) {
  if (REAL) ell_real(X(x), Y(y), rx * S, ry * S * SQ, rgb, MAT);
  else ell(X(x), Y(y), rx * S, ry * S * SQ, C(rgb), 256);
}
static void DT(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgb) {
  tri_any(X(x0), Y(y0), X(x1), Y(y1), X(x2), Y(y2), C(rgb), 256, REAL, rgb, MAT);
}
static void T(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgb) {
  float cx = (x0 + x1 + x2) / 3, cy = (y0 + y1 + y2) / 3, g = (REAL ? .8f + .4f * S : 1.6f + .6f * S) / S;
  float v[6] = {x0, y0, x1, y1, x2, y2};
  for (int i = 0; i < 3; i++) {
    float dx = v[2 * i] - cx, dy = v[2 * i + 1] - cy, l = sqrtf(dx * dx + dy * dy);
    if (l > 0) v[2 * i] += dx / l * g * 1.7f, v[2 * i + 1] += dy / l * g * 1.7f;
  }
  tri(X(v[0]), Y(v[1]), X(v[2]), Y(v[3]), X(v[4]), Y(v[5]), REAL ? C(darker(rgb)) : OUT, 256);
  DT(x0, y0, x1, y1, x2, y2, rgb);
}
/* an upright rectangle, in pet units */
static void R(float x0, float y0, float x1, float y1, uint32_t rgb, bool outline) {
  float a = X(x0), b = X(x1);
  if (a > b) {
    float t = a;
    a = b, b = t;
  }
  int o = outline ? (REAL ? 1 : 2) : 0;
  if (o) gfx_fill((int)a - o, (int)Y(y0) - o, (int)(b - a) + 2 * o, (int)(Y(y1) - Y(y0)) + 2 * o, REAL ? C(darker(rgb)) : OUT);
  if (REAL) {
    DT(x0, y0, x1, y0, x1, y1, rgb), DT(x0, y0, x1, y1, x0, y1, rgb);
  } else {
    gfx_fill((int)a, (int)Y(y0), (int)(b - a), (int)(Y(y1) - Y(y0)), C(rgb));
  }
}
static void L(float x0, float y0, float x1, float y1, color_t c) {
  v2_line((int)X(x0), (int)Y(y0), (int)X(x1), (int)Y(y1), S > .7f ? 2 : 1, c);
}

/* eyes and mouth, by mood */
enum { M_NORMAL, M_HAPPY, M_SAD, M_SLEEP, M_EAT, M_SICK, M_ANGRY, M_DEAD };
static void eye(float x, float y, float r, int mood, bool blink) {
  color_t ink = REAL ? C(gfx_lerp888(BODY, 0x281418, 170)) : OUT;
  if (mood == M_SLEEP || (blink && mood != M_DEAD)) {
    L(x - r, y + 1, x, y + 2, ink);
    L(x, y + 2, x + r, y + 1, ink);
  } else if (mood == M_HAPPY) {
    L(x - r, y + 2, x, y - 2, ink);
    L(x, y - 2, x + r, y + 2, ink);
  } else if (mood == M_DEAD) {
    L(x - r, y - r, x + r, y + r, ink);
    L(x - r, y + r, x + r, y - r, ink);
  } else {
    float lx = r * .35f * LOOKF;
    if (REAL) {
      float ex = X(x + lx), ey = Y(y), rr = r * S;
      /* big, round, shining eyes: an iris, a large pupil, two highlights */
      rr *= 1.18f;
      ell(ex, ey, rr + 1, rr * 1.18f + 1, C(gfx_lerp888(BODY, 0x281418, 150)), 256);
      int m = MAT;
      ell_real(ex, ey, rr, rr * 1.18f, IRIS, MAT_PLAIN);
      MAT = m;
      ell(ex, ey + rr * .1f, rr * (PUPIL == 2 ? .78f : .62f), rr * (PUPIL == 2 ? .92f : .74f), RGB(20, 12, 24), 256);
      ell(ex - rr * .34f, ey - rr * .4f, rr * .38f, rr * .38f, RGB(255, 255, 255), 250);
      ell(ex + rr * .3f, ey + rr * .38f, rr * .17f, rr * .17f, RGB(255, 255, 255), 220);
    } else {
      D(x + lx, y, r, r * 1.2f, 0x1A1018);
      D(x + lx - r * .35f, y - r * .4f, r * .38f, r * .38f, 0xFFFFFF);
      D(x + lx + r * .3f, y + r * .35f, r * .18f, r * .18f, 0xFFFFFF);
    }
    if (mood == M_SAD || mood == M_SICK) L(x - r, y - r * 1.9f, x + r, y - r * 1.4f, ink);
    if (mood == M_ANGRY) L(x - r, y - r * 1.4f, x + r, y - r * 1.9f, ink);
  }
}
static void mouth(float x, float y, float w, int mood, uint32_t t) {
  color_t ink = REAL ? C(gfx_lerp888(BODY, 0x281418, 170)) : OUT;
  int m = MAT;
  MAT = MAT_PLAIN;
  if (mood == M_EAT) {
    float o = (t / 160) % 2 ? 3.5f : 1.5f;
    D(x, y + 1, w * .45f, o, 0x7A1E2C);
  } else if (mood == M_HAPPY) {
    D(x, y, w * .6f, 3.2f, 0x7A1E2C);
    D(x, y + 1.6f, w * .35f, 1.5f, 0xFF7A8C);
  } else if (mood == M_SAD || mood == M_SICK || mood == M_ANGRY) {
    L(x - w * .5f, y + 2, x, y, ink);
    L(x, y, x + w * .5f, y + 2, ink);
  } else if (mood == M_SLEEP) {
    D(x, y + 1, 1.6f, 1.6f, 0x7A1E2C);
  } else if (mood != M_DEAD) {
    L(x - w * .5f, y, x - w * .2f, y + 2, ink);
    L(x - w * .2f, y + 2, x, y, ink);
    L(x, y, x + w * .2f, y + 2, ink);
    L(x + w * .2f, y + 2, x + w * .5f, y, ink);
  }
  MAT = m;
}

/* ---- colours of each pet (Personnaliser > Couleur; Noir, Blanc and Pie are black and white) */
typedef struct {
  const char *name;
  uint32_t body, belly, acc, acc2, dark, extra, iris, blush;
} pal_t;
#define N_COLORS 8
static const pal_t pals[N_SPECIES][N_COLORS] = {
    {
        /* axolotl: body, belly, gills, gill tips, spots, cheeks, iris */
        {"Rose", 0xFFA6C9, 0xFFD9E8, 0xE24F8A, 0xFF86B6, 0xE88AB0, 0xFF6FA0, 0x8A6A9A, 0},
        {"Dore", 0xFFD27A, 0xFFF0C8, 0xF08A3A, 0xFFB46A, 0xE0A850, 0xFF9A6A, 0x8A6A9A, 0},
        {"Sauvage", 0x7D8A58, 0xB4BE8C, 0x8E4A62, 0xB06A80, 0x4E5A34, 0xC08070, 0x8A6A9A, 0},
        {"Bleu", 0x86A8EC, 0xCADBFF, 0x4A5FD0, 0x7A8CFF, 0x5E7AC8, 0xB08CF0, 0x8A6A9A, 0},
        {"Albinos", 0xFFF2EC, 0xFFFFFF, 0xFF5A7A, 0xFF8CA0, 0xF0D0D0, 0xFFA0B0, 0xE85A78, 0},
        {"Noir", 0x34343A, 0x55555E, 0x1C1C20, 0x6E6E78, 0x18181C, 0x5E5E68, 0xB8B8C2, 0},
        {"Blanc", 0xF6F6F6, 0xFFFFFF, 0xD2D2D2, 0xB8B8B8, 0xD8D8D8, 0xE0E0E0, 0x44444C, 0},
        {"Pie", 0xF4F4F4, 0xFFFFFF, 0x26262A, 0x5A5A62, 0x1E1E22, 0xCFCFCF, 0x2E2E34, 0},
    },
    {
        /* dragon: body, belly, wings, inside of the wings, nostrils, spikes, iris, blush */
        {"Vert", 0x4FC46A, 0xF4E3A1, 0x9A6BE0, 0xC9A8F5, 0x24602F, 0xFF8A3D, 0xF0B040, 0xFF8FA6},
        {"Rouge", 0xD8453A, 0xFFD9A0, 0xF0A040, 0xFFD27A, 0x6A1A14, 0xFFE07A, 0xF0B040, 0xFF8FA6},
        {"Bleu", 0x3E7BE0, 0xCFE6FF, 0x2FB8C8, 0x9AEAF0, 0x16306A, 0xFFFFFF, 0x7AD8F0, 0xFF8FA6},
        {"Nuit", 0x3A3552, 0xB8A8D8, 0x8E2C4A, 0xD05A7A, 0x120E20, 0xC03A5A, 0xF0B040, 0xFF8FA6},
        {"Or", 0xE8B84A, 0xFFF0C0, 0xC8643A, 0xF0A070, 0x6A4A10, 0xFFFFFF, 0xF0B040, 0xFF8FA6},
        {"Noir", 0x2E2E34, 0x5C5C66, 0x1C1C20, 0x6A6A74, 0x0E0E10, 0xD8D8D8, 0xD2D2DA, 0x5E5E68},
        {"Blanc", 0xF2F2F2, 0xFFFFFF, 0xCFCFCF, 0xEAEAEA, 0x8A8A8A, 0xB4B4B4, 0x4A4A52, 0xD4D4D4},
        {"Pie", 0x222226, 0xF6F6F6, 0xF0F0F0, 0xFFFFFF, 0x000000, 0xFFFFFF, 0xC4C4CC, 0x6A6A72},
    },
    {
        /* fox: body, chest and muzzle, inside of the ears, -, paws and tips, -, iris, blush */
        {"Roux", 0xF2892E, 0xFFF3E3, 0xFFC79E, 0, 0x3B2A22, 0, 0xB8742A, 0xFF8FA6},
        {"Arctique", 0xE6EAF2, 0xFFFFFF, 0xFFC9D0, 0, 0x8A90A0, 0, 0x6AB0E8, 0xFF8FA6},
        {"Argente", 0x5E6270, 0xDCE0E8, 0xC8A8B0, 0, 0x1A1A22, 0, 0xB8742A, 0xFF8FA6},
        {"Fennec", 0xE9C08A, 0xFFF3E3, 0xFFB8A0, 0, 0x8A6A4A, 0, 0xB8742A, 0xFF8FA6},
        {"Bonbon", 0xFF9ACB, 0xFFF0F7, 0xFFD0E6, 0, 0x8A3A6A, 0, 0xB8742A, 0xFF8FA6},
        {"Noir", 0x2C2C30, 0x505058, 0x5E5E66, 0, 0x121214, 0, 0xBCBCC4, 0x5E5E68},
        {"Blanc", 0xF4F4F4, 0xFFFFFF, 0xDADADA, 0, 0x9A9A9A, 0, 0x4A4A52, 0xD4D4D4},
        {"Pie", 0x202024, 0xFFFFFF, 0xEDEDED, 0, 0xF2F2F2, 0, 0xC4C4CC, 0x6A6A72},
    },
};
static const pal_t *pal(void) { return &pals[P.species][P.color % N_COLORS]; }
static uint32_t lighter(uint32_t c, int t) { return gfx_lerp888(c, 0xFFFFFF, t); }

static void axolotl(int mood, uint32_t t, bool blink, bool baby) {
  const pal_t *c = pal();
  BODY = c->body, IRIS = c->iris, PUPIL = 2;
  float wig = sinf((float)t / 260.f) * 3;
  MAT = MAT_SKIN;
  E(25, -15 + wig * .5f, 19, 7, c->body); /* tail */
  MAT = MAT_MEMBRANE;
  D(29, -18 + wig * .5f, 14, 2.4f, c->belly); /* its fin */
  MAT = MAT_SKIN;
  E(-14, -5, 6, 5, c->body), E(14, -5, 6, 5, c->body); /* legs */
  E(0, -22, 21, 17, c->body);
  D(0, -18, 12, 10, c->belly);
  MAT = MAT_MEMBRANE;
  for (int side = -1; side <= 1; side += 2) /* three fronds of gills a side */
    for (int k = 0; k < 3; k++) {
      float a = (-38.f + 38.f * (float)k) * 3.14159f / 180.f + sinf((float)t / 300.f + (float)k) * .12f;
      float dx = cosf(a) * (float)side, dy = -sinf(a);
      for (int j = 0; j < 4; j++) {
        float r = 6.2f - (float)j * 1.2f;
        E((float)side * 29 + dx * (6 + (float)j * 6.5f), -60 + dy * (6 + (float)j * 6.5f), r, r,
          j == 3 ? c->acc2 : c->acc);
      }
      if (REAL) /* the filaments of the gills */
        for (int j = 0; j < 4; j++) {
          float px = (float)side * 29 + dx * (6 + (float)j * 6.5f), py = -60 + dy * (6 + (float)j * 6.5f);
          L(px, py, px - dy * 4 * (float)side, py + dx * 4 * (float)side, C(lighter(c->acc2, 90)));
        }
    }
  MAT = MAT_SKIN;
  E(0, -56, 35, 25, c->body);
  if (!REAL) D(0, -72, 20, 5, lighter(c->body, 90)); /* a light on the head */
  D(-6, -70, 2.2f, 2.2f, c->dark), D(7, -73, 1.8f, 1.8f, c->dark), D(15, -67, 1.6f, 1.6f, c->dark);
  MAT = MAT_PLAIN;
  if (REAL) {
    ell(X(-21), Y(-48), 6 * S, 3.4f * S, C(c->extra), 110), ell(X(21), Y(-48), 6 * S, 3.4f * S, C(c->extra), 110);
  } else {
    D(-21, -48, 6, 3.4f, c->extra), D(21, -48, 6, 3.4f, c->extra);
  }
  float er = baby ? 5.4f : 4.6f;
  eye(-13, -58, er, mood, blink), eye(13, -58, er, mood, blink);
  mouth(0, -47, 12, mood, t);
}

/* ---- the dragon's styles (drawn at random in the egg, Personnaliser > Style) */
enum { DS_CLASSIC, DS_SPIKY, DS_ORIENTAL, DS_CRYSTAL, N_DSTYLES };
static const char *const dstyle_name[N_DSTYLES] = {"Classique", "Epineux", "Oriental", "Cristal"};
static const uint32_t dragon_horn[N_COLORS] = {0xFFF1D0, 0xFFF1D0, 0xFFF1D0, 0xC8C0D8, 0xFFF1D0, 0xBEBEC4, 0xD8D8D8, 0xF4F4F4};

/* a thick line in pet units (antlers, whiskers) */
static void LL(float x0, float y0, float x1, float y1, float w, uint32_t rgb) {
  int n = (int)(w * S) + 1;
  for (int i = 0; i < n; i++) {
    float o = ((float)i - (float)(n - 1) / 2) / S;
    v2_line((int)X(x0 + o * .3f), (int)Y(y0 + o), (int)X(x1 + o * .3f), (int)Y(y1 + o), 1, C(rgb));
  }
}
/* a crystal: a long diamond, see-through, with a light edge */
static void crystal(float x0, float y0, float x1, float y1, float w, uint32_t rgb, int a) {
  float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
  if (l <= 0) return;
  float nx = -dy / l * w, ny = dx / l * w, mx = x0 + dx * .35f, my = y0 + dy * .35f;
  tri(X(x0), Y(y0), X(mx + nx), Y(my + ny), X(x1), Y(y1), C(rgb), a);
  tri(X(x0), Y(y0), X(mx - nx), Y(my - ny), X(x1), Y(y1), C(lighter(rgb, 110)), a);
  v2_line((int)X(x0), (int)Y(y0), (int)X(x1), (int)Y(y1), 1, C(0xFFFFFF));
}
static void sparkle(float x, float y, float r, uint32_t rgb) {
  int cx = (int)x, cy = (int)y, k = (int)r;
  gfx_fill(cx - k, cy, 2 * k + 1, 1, C(rgb));
  gfx_fill(cx, cy - k, 1, 2 * k + 1, C(rgb));
  gfx_circle(cx, cy, 1, C(rgb), 256);
}

static void dragon(int mood, uint32_t t, bool blink, bool baby) {
  const pal_t *c = pal();
  const int st = P.style % N_DSTYLES;
  const uint32_t horn = dragon_horn[P.color % N_COLORS];
  BODY = c->body, IRIS = st == DS_CRYSTAL ? 0x7AE8F8 : c->iris, PUPIL = 0;
  float flap = sinf((float)t / 180.f) * (baby ? 4 : 8), wag = sinf((float)t / 300.f) * 3;
  float hl = baby ? 0 : 6;
  /* behind: the wings, or the mane */
  if (st == DS_ORIENTAL) {
    MAT = MAT_FUR;
    for (int k = 5; k >= 0; k--) {
      float a = (float)k / 5.f;
      for (int side = -1; side <= 1; side += 2) {
        float wv = sinf((float)t / 260.f + (float)k * .9f + (float)side) * 3;
        E((float)side * (16 + a * 16) + wv * .4f, -80 + a * 50, 10 - a * 4, 8 - a * 3, k % 2 ? c->acc : c->acc2);
      }
    }
  } else if (st == DS_CRYSTAL) {
    MAT = MAT_PLAIN;
    for (int side = -1; side <= 1; side += 2) {
      float sd = (float)side;
      for (int k = 2; k >= 0; k--) {
        float len = (baby ? 26 : 42) - (float)k * 8, an = .9f - (float)k * .45f;
        float tx = sd * (10 + cosf(an) * len), ty = -42 - sinf(an) * len + flap * (1 - (float)k * .3f);
        crystal(sd * 9, -38, tx, ty, 6 - (float)k, c->acc2, 190);
        if ((t / 160 + (uint32_t)k + (uint32_t)(side + 1)) % 9 == 0) sparkle(X(tx), Y(ty), 3 * S + 1, 0xFFFFFF);
      }
    }
  } else {
    MAT = MAT_MEMBRANE;
    for (int side = -1; side <= 1; side += 2) { /* bat wings */
      float sd = (float)side, tipx = sd * (baby ? 34 : 50), tipy = -72 + flap;
      T(sd * 8, -40, tipx, tipy, sd * 40, -26 + flap * .5f, c->acc);
      DT(sd * 12, -38, sd * (baby ? 30 : 44), -64 + flap, sd * 34, -30 + flap * .5f, c->acc2);
      if (st == DS_SPIKY) { /* a claw at the top, a jagged edge */
        MAT = MAT_HORN;
        T(tipx, tipy, tipx + sd * 7, tipy - 7, tipx - sd * 1, tipy + 5, horn);
        for (int k = 0; k < 3; k++) {
          float bx = sd * (18 + (float)k * 8), by = -34 + (float)k * 2 + flap * .4f;
          DT(bx - sd * 3, by, bx + sd * 3, by + 1, bx, by + 6, c->acc);
        }
        MAT = MAT_MEMBRANE;
      }
      if (REAL) /* the bones of the wing */
        for (int k = 0; k < 3; k++) {
          float tx = sd * (20 + (float)k * 8), ty = -60 + (float)k * 10 + flap * (.8f - (float)k * .2f);
          L(sd * 9, -40, tx, ty, C(gfx_lerp888(c->acc, 0x100808, 120)));
        }
    }
  }
  /* the tail */
  MAT = MAT_SCALE;
  if (st == DS_ORIENTAL) { /* long and waving, a tuft at its end */
    for (int pass = 0; pass < 2; pass++)
      for (int k = 0; k < 9; k++) {
        float a = (float)k / 8.f, wv = sinf((float)t / 300.f - (float)k * .6f) * 4 * a;
        float x = 12 + a * 46, y = -10 - a * 26 + wv, rx = 8 - a * 4, ry = 7 - a * 3.5f;
        if (pass) D(x, y, rx, ry, c->body);
        else ell(X(x), Y(y), rx * S + (REAL ? 1.2f : 2.2f), ry * S + (REAL ? 1.2f : 2.2f), REAL ? C(darker(c->body)) : OUT, 256);
      }
    MAT = MAT_FUR;
    float wv = sinf((float)t / 300.f - 4.8f) * 4;
    E(62, -40 + wv, 6, 5, c->acc), E(66, -44 + wv, 4, 4, c->acc2);
  } else {
    T(8, -12, 10, -30, 44, -8 + wag, c->body);
    if (st == DS_CRYSTAL) {
      MAT = MAT_PLAIN;
      crystal(40, -6 + wag, 56, -14 + wag, 5, c->acc2, 220);
    } else {
      MAT = MAT_HORN;
      T(40, -8 + wag, 52, -18 + wag, 51, -1 + wag, c->extra);
      if (st == DS_SPIKY)
        for (int k = 0; k < 3; k++) {
          float bx = 16 + (float)k * 9, by = -24 + (float)k * 5 + wag * (float)k / 3;
          T(bx - 3, by, bx + 3, by + 1, bx + 1, by - 7, c->extra);
        }
    }
  }
  MAT = MAT_SCALE;
  E(-13, -5, 7, 6, c->body), E(13, -5, 7, 6, c->body);
  E(0, -24, 21, 20, c->body);
  MAT = MAT_HORN;
  D(0, -20, 12, 14, c->belly);
  if (!REAL)
    for (int i = 0; i < 3; i++) D(0, -28 + (float)i * 6, 9 - (float)i, .9f, gfx_lerp888(c->belly, 0x6A5020, 70));
  MAT = MAT_SCALE;
  E(-18, -27, 5, 6, c->body), E(18, -27, 5, 6, c->body); /* arms */
  /* horns, behind the head */
  MAT = MAT_HORN;
  switch (st) {
    case DS_SPIKY:
      T(-15, -74, -6, -78, -26, -100 - hl, horn), T(15, -74, 6, -78, 26, -100 - hl, horn);
      T(-26, -62, -22, -70, -38, -74, horn), T(26, -62, 22, -70, 38, -74, horn);
      for (int k = -1; k <= 1; k++) T((float)k * 7 - 3, -80, (float)k * 7 + 3, -80, (float)k * 7, -90 - (k ? 0 : 4), c->extra);
      break;
    case DS_ORIENTAL: /* antlers */
      for (int sd = -1; sd <= 1; sd += 2) {
        float s2 = (float)sd;
        LL(s2 * 11, -76, s2 * 17, -98 - hl, 3, horn);
        LL(s2 * 15, -90, s2 * 26, -96 - hl * .5f, 2.4f, horn);
        LL(s2 * 17, -96, s2 * 12, -106 - hl, 2.2f, horn);
      }
      break;
    case DS_CRYSTAL:
      MAT = MAT_PLAIN;
      crystal(-13, -74, -22, -98 - hl, 4, c->acc2, 220), crystal(13, -74, 22, -98 - hl, 4, c->acc2, 220);
      break;
    default:
      T(-15, -74, -6, -78, -21, -92 - hl, horn), T(15, -74, 6, -78, 21, -92 - hl, horn);
      T(-4, -80, 4, -80, 0, -90, c->extra);
      break;
  }
  MAT = MAT_SCALE;
  E(0, -58, 30, 24, c->body);
  if (!REAL) D(0, -72, 16, 4, lighter(c->body, 60));
  E(0, -47, 17, 10.5f, lighter(c->body, 50)); /* snout */
  MAT = MAT_PLAIN;
  D(-5, -49, 1.6f, 1.6f, c->dark), D(5, -49, 1.6f, 1.6f, c->dark);
  if (st == DS_ORIENTAL) { /* long whiskers, waving, and a little beard */
    for (int sd = -1; sd <= 1; sd += 2) {
      float s2 = (float)sd, w1 = sinf((float)t / 400.f + s2) * 3, w2 = sinf((float)t / 330.f + s2) * 5;
      LL(s2 * 9, -47, s2 * 24, -50 + w1, 1.4f, c->acc);
      LL(s2 * 24, -50 + w1, s2 * 38, -42 + w2, 1.2f, c->acc);
      LL(s2 * 38, -42 + w2, s2 * 44, -32 + w2, 1, c->acc);
    }
    DT(-4, -38, 4, -38, 0, -28, c->acc);
  }
  if (st == DS_CRYSTAL) { /* a gem on the forehead, glowing */
    float pulse = .6f + .4f * sinf((float)t / 400.f);
    ell(X(0), Y(-72), 7 * S, 7 * S, C(0x7AE8F8), (int)(90 * pulse));
    T(-3.5f, -72, 3.5f, -72, 0, -78, 0x6AD8F0), T(-3.5f, -72, 3.5f, -72, 0, -66, 0x3AA8D8);
  }
  if (!REAL) D(-22, -52, 5, 3, c->blush), D(22, -52, 5, 3, c->blush);
  else ell(X(-22), Y(-52), 5.5f * S, 3.2f * S, C(c->blush), 120), ell(X(22), Y(-52), 5.5f * S, 3.2f * S, C(c->blush), 120);
  float er = baby ? 5.2f : 4.5f;
  eye(-12, -62, er, mood, blink), eye(12, -62, er, mood, blink);
  mouth(0, -42, 10, mood, t);
  if (mood == M_HAPPY && !baby && (t / 900) % 3 == 0) { /* a little flame (frost for the crystal one) */
    float f = (float)(t % 900) / 900.f;
    bool ice = st == DS_CRYSTAL;
    ell(X(-24 - f * 20), Y(-44), (6 + f * 8) * S, (4 + f * 4) * S, C(ice ? 0x7AD8F8 : 0xFF8A3D), 220);
    ell(X(-22 - f * 18), Y(-44), (3 + f * 4) * S, (2 + f * 2) * S, C(ice ? 0xFFFFFF : 0xFFE07A), 230);
  }
}

static void fox(int mood, uint32_t t, bool blink, bool baby) {
  const pal_t *c = pal();
  BODY = c->body, IRIS = c->iris, PUPIL = 0;
  float wag = sinf((float)t / 220.f) * 5;
  MAT = MAT_FUR;
  E(24, -18, 11, 11, c->body); /* tail */
  E(33 + wag * .4f, -38, 12, 21, c->body);
  E(36 + wag * .6f, -56, 8, 8, c->belly);
  E(-11, -5, 6, 6, c->dark), E(11, -5, 6, 6, c->dark);
  E(0, -23, 19, 18, c->body);
  D(0, -25, 10, 13, c->belly);
  float ear = mood == M_SAD || mood == M_SICK ? 8 : 0, el = baby ? 6 : 0;
  for (int side = -1; side <= 1; side += 2) {
    float sd = (float)side;
    T(sd * 28, -62, sd * 8, -74, sd * (24 + ear), -100 + el + ear, c->body);
    DT(sd * 22, -68, sd * 12, -73, sd * (22 + ear), -92 + el + ear, c->acc);
    DT(sd * (25 + ear * .9f), -92 + el + ear, sd * (19 + ear * .9f), -93 + el + ear, sd * (24 + ear),
       -100 + el + ear, c->dark);
  }
  E(0, -56, 31, 23, c->body);
  D(-14, -47, 16, 10, c->belly), D(14, -47, 16, 10, c->belly);
  D(0, -44, 10, 7, c->belly);
  MAT = MAT_PLAIN;
  D(0, -50, 4, 3, P.color == 7 ? 0x101012 : c->dark);
  if (REAL) /* whiskers */
    for (int side = -1; side <= 1; side += 2)
      for (int k = 0; k < 2; k++) L((float)side * 9, -45 + (float)k * 2, (float)side * 24, -48 + (float)k * 5, C(0x9A8A8A));
  if (REAL) ell(X(-18), Y(-49), 5 * S, 3 * S, C(c->blush), 110), ell(X(18), Y(-49), 5 * S, 3 * S, C(c->blush), 110);
  float er = baby ? 5.2f : 4.4f;
  eye(-12, -59, er, mood, blink), eye(12, -59, er, mood, blink);
  mouth(0, -43, 9, mood, t);
}

/* ---- what it wears: one thing on the head, on the face, around the neck */
enum { HD_NONE, HD_BOW, HD_FLOWER, HD_HAT, HD_CROWN, HD_CAP, HD_BEANIE, HD_WIZARD, HD_PIRATE, HD_HALO, HD_BAND, N_HEAD };
static const char *const head_name[N_HEAD] = {"Aucun",    "Noeud",   "Fleur",  "Haut-de-forme", "Couronne", "Casquette",
                                              "Bonnet",   "Sorcier", "Pirate", "Aureole",       "Bandeau"};
enum { FC_NONE, FC_GLASSES, FC_SUN, FC_MONOCLE, FC_MUSTACHE, FC_MASK, FC_HEARTS, N_FACE };
static const char *const face_name[N_FACE] = {"Aucun", "Lunettes", "Lunettes noires", "Monocle", "Moustache", "Masque",
                                              "Lunettes coeur"};
enum { NK_NONE, NK_SCARF, NK_BOWTIE, NK_PEARLS, NK_CAPE, NK_MEDAL, NK_BANDANA, N_NECK };
static const char *const neck_name[N_NECK] = {"Aucun", "Echarpe", "Noeud papillon", "Collier", "Cape", "Medaille",
                                              "Bandana"};

static void heart(int x, int y, int r, color_t c) {
  gfx_circle(x - r / 2, y, r / 2 + 1, c, 256);
  gfx_circle(x + r / 2, y, r / 2 + 1, c, 256);
  tri((float)(x - r - 1), (float)y + 1, (float)(x + r + 1), (float)y + 1, (float)x, (float)(y + r + 3), c, 256);
}

static void crown(float top) {
  float cy = top - 2;
  MAT = MAT_PLAIN;
  T(-10, cy, 10, cy, 0, cy - 2, 0xFFD23A);
  DT(-10, cy, -6, cy - 9, -3, cy, 0xFFD23A), DT(-3, cy, 0, cy - 11, 3, cy, 0xFFD23A), DT(3, cy, 6, cy - 9, 10, cy, 0xFFD23A);
  D(0, cy - 4, 1.5f, 1.5f, 0xE24F8A);
}
/* where things go on each pet, in pet units */
typedef struct {
  float top, eye_y, eye_x, er, neck, mouth;
} fit_t;
static int g_mood;
static bool g_blink;

static void wear_head(int a, const fit_t *f) {
  float top = f->top;
  MAT = MAT_PLAIN;
  switch (a) {
    case HD_BOW:
      T(-17, top + 7, -29, top + 1, -29, top + 13, 0xFF4F8A);
      T(-17, top + 7, -5, top + 1, -5, top + 13, 0xFF4F8A);
      E(-17, top + 7, 3.5f, 3.5f, 0xFF7FAA);
      break;
    case HD_FLOWER:
      for (int k = 0; k < 5; k++) {
        float an = (float)k * 1.2566f;
        E(19 + cosf(an) * 5, top + 8 + sinf(an) * 5, 4, 4, 0xFF8FC0);
      }
      E(19, top + 8, 2.6f, 2.6f, 0xFFE45A);
      break;
    case HD_HAT:
      R(-10, top - 19, 10, top, 0x22222C, true);
      R(-10, top - 6, 10, top - 2, 0xE24F4A, false);
      E(0, top + 1, 17, 3.2f, 0x22222C);
      break;
    case HD_CROWN: crown(top); break;
    case HD_CAP:
      E(13, top + 5, 14, 3.4f, 0x1F5DB0); /* the visor, where it looks */
      E(0, top + 2, 17, 10, 0x2F7DE0);
      D(0, top - 1, 15, 3, 0x4A98F0);
      D(0, top - 7, 2.2f, 2.2f, 0xFFFFFF);
      break;
    case HD_BEANIE:
      E(0, top + 3, 19, 12, 0xE24F6A);
      for (int k = -2; k <= 2; k++) D((float)k * 6, top + 1, 1.2f, 8, 0xC83A56);
      E(0, top + 11, 21, 4, 0xFFF0F2);
      E(0, top - 10, 5.5f, 5.5f, 0xFFFFFF);
      break;
    case HD_WIZARD:
      T(-16, top + 4, 16, top + 4, 7, top - 36, 0x5A3AB0);
      D(-2, top - 8, 1.8f, 1.8f, 0xFFE45A), D(6, top - 20, 1.4f, 1.4f, 0xFFE45A), D(-6, top - 2, 1.2f, 1.2f, 0xFFFFFF);
      E(0, top + 4, 24, 4, 0x4A2A90);
      break;
    case HD_PIRATE:
      T(-22, top + 3, 22, top + 3, 0, top - 16, 0x1E1E24);
      E(0, top + 2, 23, 5, 0x1E1E24);
      D(0, top - 5, 3, 2.6f, 0xFFFFFF);
      D(-1, top - 5.5f, .8f, .8f, 0x1E1E24), D(1, top - 5.5f, .8f, .8f, 0x1E1E24);
      L(-3, top - 1, 3, top - 3, C(0xFFFFFF)), L(-3, top - 3, 3, top - 1, C(0xFFFFFF));
      break;
    case HD_HALO: {
      float by = top - 12 + sinf((float)A.t / 500.f) * 2;
      ell(X(0), Y(by), 19 * S, 6 * S, C(0xFFE07A), 70);
      for (int k = 0; k < 28; k++) {
        float an = (float)k * .2244f;
        gfx_circle((int)X(cosf(an) * 15), (int)Y(by + sinf(an) * 4), S > .7f ? 2 : 1, C(0xFFD23A), 256);
      }
      break;
    }
    case HD_BAND: {
      float y = f->eye_y - f->er * 3.4f;
      E(0, y, 30, 4, 0xE0303A);
      T(26, y, 40, y - 7, 38, y + 2, 0xE0303A), T(26, y, 40, y + 2, 34, y + 9, 0xC0202A);
      D(0, y, 4, 2.6f, 0xFFFFFF);
      break;
    }
    default: break;
  }
}

static void wear_face(int a, const fit_t *f) {
  MAT = MAT_PLAIN;
  float eye_x = f->eye_x, eye_y = f->eye_y, er = f->er;
  switch (a) {
    case FC_GLASSES:
    case FC_SUN:
      for (int s = -1; s <= 1; s += 2) {
        float ex = X((float)s * eye_x), ey = Y(eye_y), rr = er * S * 1.7f;
        ell(ex, ey, rr + 1.5f, rr * .85f + 1.5f, RGB(20, 20, 24), 256);
        ell(ex, ey, rr, rr * .85f, a == FC_SUN ? RGB(14, 14, 18) : RGB(30, 34, 52), a == FC_SUN ? 256 : 235);
        v2_line((int)(ex - rr * .5f), (int)(ey - rr * .3f), (int)(ex - rr * .1f), (int)(ey - rr * .55f), 1,
                RGB(200, 210, 255));
      }
      L(-eye_x + er * 1.7f, eye_y - 1, eye_x - er * 1.7f, eye_y - 1, RGB(20, 20, 24));
      break;
    case FC_MONOCLE: {
      float ex = X(eye_x), ey = Y(eye_y), rr = er * S * 1.8f;
      ell(ex, ey, rr + 1.6f, rr + 1.6f, C(0xD8A830), 256);
      ell(ex, ey, rr, rr, C(0xCFE8FF), 120);
      eye(eye_x, eye_y, er, g_mood, g_blink);
      v2_line((int)(ex + rr), (int)ey, (int)X(eye_x + er * 3), (int)Y(eye_y + 22), 1, C(0xD8A830));
      break;
    }
    case FC_MUSTACHE: {
      float y = f->mouth - 3.5f;
      E(-6, y, 7, 2.8f, 0x3A2A22), E(6, y, 7, 2.8f, 0x3A2A22);
      E(-12.5f, y - 2.5f, 2.4f, 2.4f, 0x3A2A22), E(12.5f, y - 2.5f, 2.4f, 2.4f, 0x3A2A22);
      break;
    }
    case FC_MASK:
      E(0, eye_y, eye_x + er * 2.8f, er * 1.9f, 0x23233A);
      T(eye_x + er * 2.4f, eye_y, eye_x + er * 4.6f, eye_y - 6, eye_x + er * 4.2f, eye_y + 5, 0x23233A);
      for (int s = -1; s <= 1; s += 2) {
        ell(X((float)s * eye_x), Y(eye_y), er * S * 1.35f, er * S * 1.35f, C(0xFFFFFF), 256);
        eye((float)s * eye_x, eye_y, er, g_mood, g_blink);
      }
      break;
    case FC_HEARTS:
      for (int s = -1; s <= 1; s += 2) {
        int r = (int)(er * S * 1.7f) + 1;
        heart((int)X((float)s * eye_x), (int)Y(eye_y) - r / 2, r, C(0xFF3F7A));
        heart((int)X((float)s * eye_x), (int)Y(eye_y) - r / 2 + 1, r - 2, C(0xFF7FA8));
      }
      L(-eye_x + er * 1.7f, eye_y - 2, eye_x - er * 1.7f, eye_y - 2, C(0xFF3F7A));
      break;
    default: break;
  }
}

static void wear_neck(int a, const fit_t *f) {
  float neck = f->neck;
  MAT = MAT_PLAIN;
  switch (a) {
    case NK_SCARF:
      E(0, neck, 22, 5, 0xE0453A);
      for (int i = -2; i <= 2; i++) D((float)i * 8, neck, 1.5f, 4, 0xFFF0E0);
      T(8, neck + 2, 18, neck + 3, 14, neck + 20, 0xE0453A);
      break;
    case NK_BOWTIE:
      T(0, neck + 2, -12, neck - 5, -12, neck + 9, 0xE0303A), T(0, neck + 2, 12, neck - 5, 12, neck + 9, 0xE0303A);
      E(0, neck + 2, 3, 3, 0xB01A28);
      break;
    case NK_PEARLS:
      for (int k = -4; k <= 4; k++) E((float)k * 4.8f, neck + 1 + (float)(k * k) * .3f, 2.3f, 2.3f, 0xF4F0FF);
      break;
    case NK_CAPE: D(-8, neck + 1, 3.5f, 3.5f, 0xFFD23A), D(8, neck + 1, 3.5f, 3.5f, 0xFFD23A); break;
    case NK_MEDAL:
      DT(-9, neck, -3, neck, 0, neck + 11, 0x2F6AE0), DT(9, neck, 3, neck, 0, neck + 11, 0xE0303A);
      E(0, neck + 14, 5.5f, 5.5f, 0xFFC83A);
      D(0, neck + 14, 3, 3, 0xFFE47A);
      break;
    case NK_BANDANA:
      T(-19, neck - 1, 19, neck - 1, 0, neck + 16, 0x2A6AE0);
      D(-7, neck + 3, 1.3f, 1.3f, 0xFFFFFF), D(5, neck + 2, 1.3f, 1.3f, 0xFFFFFF), D(0, neck + 9, 1.3f, 1.3f, 0xFFFFFF);
      break;
    default: break;
  }
}
/* the cape, behind the pet */
static void cape_back(const fit_t *f) {
  float n = f->neck, sw = sinf((float)A.t / 500.f) * 2;
  MAT = MAT_MEMBRANE;
  T(-18, n, 18, n, 34 + sw, -2, 0xC8283A);
  T(-18, n, 34 + sw, -2, -34 + sw, -2, 0xC8283A);
  DT(-14, n + 3, 26 + sw, -4, -26 + sw, -4, 0x8A1A3A);
}

/* ---- the eggs: each species has its own (the wobble tells it will hatch soon) */
static void egg_cracks(float k, float cy) {
  if (k <= .45f) return;
  color_t c = OUT;
  L(-14, cy - 6, -6, cy, c), L(-6, cy, 0, cy - 7, c), L(0, cy - 7, 6, cy + 1, c);
  if (k > .75f) L(6, cy + 1, 13, cy - 5, c), L(-6, cy, -8, cy + 8, c);
}
static void egg(uint32_t t) {
  float k = (float)P.egg_ms / (float)EGG_MS, wob = sinf((float)t / (k > .6f ? 70.f : 160.f)) * (1 + 3 * k);
  const pal_t *c = &pals[P.species][P.color % N_COLORS];
  PX += wob;
  MAT = MAT_PLAIN;
  ell(PX, PY + 1, 24, 4, RGB(0, 0, 0), REAL ? 80 : 120);
  switch (P.species) {
    case SP_AXOLOTL: { /* round, in a clear jelly; the little one curled inside, gills moving; bubbles */
      ell(X(0), Y(-26), 31, 30, C(lighter(c->belly, 60)), 110);
      BODY = lighter(c->body, 70);
      E(0, -25, 22, 24, lighter(c->body, 70));
      float g = sinf((float)t / 300.f);
      ell(X(-2), Y(-24), 13, 10, C(c->body), 150);
      ell(X(9), Y(-20), 7, 4, C(c->body), 150);
      for (int s = -1; s <= 1; s += 2) ell(X((float)s * 11), Y(-31 + g), 4, 2.4f, C(c->acc), 170);
      D(-7, -37, 3, 3, c->dark), D(11, -32, 2.2f, 2.2f, c->dark), D(-12, -16, 2.4f, 2.4f, c->dark);
      D(-9, -40, 5, 3, 0xFFFFFF);
      for (int i = 0; i < 3; i++) {
        float up = (float)((t / 30 + (uint32_t)i * 37) % 70);
        gfx_circle((int)X(18 + (float)i * 6), (int)Y(-20 - up), 2 + i % 2, C(0xCFF4FF), 200 - (int)up * 2);
      }
      egg_cracks(k, -28);
      break;
    }
    case SP_DRAGON: { /* tall, scaled, spikes on its top */
      BODY = c->body;
      MAT = MAT_HORN;
      T(-8, -54, -2, -54, -6, -62, c->extra), T(-3, -57, 3, -57, 0, -67, c->extra), T(2, -54, 8, -54, 6, -62, c->extra);
      MAT = REAL ? MAT_SCALE : MAT_PLAIN;
      E(0, -30, 20, 30, c->body);
      if (!REAL)
        for (int row = 0; row < 6; row++)
          for (int i = -2; i <= 2; i++) {
            float y = -50 + (float)row * 7, x = (float)i * 7 + ((row & 1) ? 3.5f : 0);
            if (x * x / 324.f + (y + 30) * (y + 30) / 784.f > .8f) continue;
            D(x, y, 3, 1.6f, gfx_lerp888(c->body, 0x000000, 50));
            D(x, y - .8f, 2.4f, 1, lighter(c->body, 60));
          }
      MAT = MAT_PLAIN;
      D(0, -24, 13, 4, c->belly); /* a band */
      ell(X(-8), Y(-44), 3 * S, 5 * S, C(0xFFFFFF), 150);
      egg_cracks(k, -30);
      break;
    }
    default: { /* fox: a soft cream egg with the fox's colours, two ear tips and a paw print */
      BODY = c->belly;
      T(-17, -46, -5, -54, -16, -64, c->body), T(17, -46, 5, -54, 16, -64, c->body);
      DT(-14, -52, -9, -55, -15, -61, c->dark), DT(14, -52, 9, -55, 15, -61, c->dark);
      E(0, -28, 22, 28, c->belly);
      D(0, -42, 19, 13, c->body);
      D(-9, -36, 9, 8, c->belly), D(9, -36, 9, 8, c->belly);
      for (int i = 0; i < 3; i++) /* fur strokes */
        L(-14 + (float)i * 4, -52 + (float)i, -12 + (float)i * 4, -48 + (float)i, C(gfx_lerp888(c->body, 0, 60)));
      D(6, -14, 4.5f, 3.8f, c->dark);
      D(1, -20, 1.8f, 1.8f, c->dark), D(6, -22, 1.8f, 1.8f, c->dark), D(11, -20, 1.8f, 1.8f, c->dark);
      D(-9, -24, 4, 3, 0xFFFFFF);
      egg_cracks(k, -28);
      break;
    }
  }
}

static void ghost(uint32_t t) {
  float fy = sinf((float)t / 400.f) * 4;
  PY -= 18 + fy;
  ell(X(0), Y(-48), 24 * S, 6 * S, C(0xFFE07A), 200);
  ell(X(0), Y(-48), 18 * S, 3 * S, RGB(0, 0, 0), 256);
  ell(X(0), Y(-22), 22 * S, 24 * S, C(0xE8ECFF), 200);
  for (int i = -1; i <= 1; i++) ell(X((float)i * 14), Y(0), 8 * S, 6 * S, C(0xE8ECFF), 200);
  BODY = 0xE8ECFF;
  eye(-8, -26, 3.5f, M_SLEEP, false), eye(8, -26, 3.5f, M_SLEEP, false);
}

static int pet_mood(void) {
  if (P.stage == ST_DEAD) return M_DEAD;
  if (P.asleep) return M_SLEEP;
  if (A.fx == FX_EAT || A.fx == FX_SNACK) return M_EAT;
  if (A.fx == FX_LOVE || A.fx == FX_WASH || A.fx == FX_HATCH || A.fx == FX_EVOLVE) return M_HAPPY;
  if (A.fx == FX_SCOLD || A.fx == FX_NO) return M_ANGRY;
  if (P.sick) return M_SICK;
  if (P.caprice) return M_ANGRY;
  if (P.stat[S_HAPPY] < 25 || P.stat[S_HUNGER] < 20) return M_SAD;
  if (P.stat[S_HAPPY] > 90) return M_HAPPY;
  return M_NORMAL;
}

static float stage_scale(void) { return P.stage == ST_BABY ? .55f : P.stage == ST_CHILD ? .78f : 1.f; }

/* the pet at (x, ground) */
static void draw_pet_in(float x, float ground, int dir) {
  uint32_t t = A.t;
  REAL = P.theme == 1;
  PX = x, PY = ground, DIR = dir;
  S = stage_scale();
  int mood = pet_mood();
  bool blink = (t % 3400) < 140;
  g_mood = mood, g_blink = blink;
  SQ = 1 + sinf((float)t / 420.f) * .025f;
  LOOKF = A.game_look || fabsf(A.x - A.tx) > 2 ? 1.f : 0.f;
  if (P.asleep) SQ = .9f + sinf((float)t / 900.f) * .03f;
  else if (fabsf(A.x - A.tx) > 2 && !P.sick) PY -= fabsf(sinf((float)t / 110.f)) * 4; /* it hops along */
  if (P.stage == ST_EGG) {
    S = 1, SQ = 1;
    egg(t);
    return;
  }
  if (P.stage == ST_DEAD) {
    S = .9f, SQ = 1;
    ghost(t);
    return;
  }
  /* shadow (it shrinks when it jumps) */
  float sh = maxf(.4f, 1 - A.lift / 120.f);
  float gy = ground + A.lift;
  if (REAL) {
    ell(PX, gy + 1, 30 * S * sh, 5, RGB(0, 0, 0), 70);
    ell(PX, gy + 1, 22 * S * sh, 3.5f, RGB(0, 0, 0), 110);
  } else {
    ell(PX, gy + 1, 26 * S * sh, 4, RGB(0, 0, 0), 120);
  }
  bool baby = P.stage == ST_BABY;
  static const fit_t fits[N_SPECIES] = {
      {-80, -58, 13, 4.6f, -33, -47}, {-81, -62, 12, 4.5f, -36, -44}, {-78, -59, 12, 4.4f, -34, -45}};
  fit_t f = fits[P.species];
  if (baby) f.er = P.species == SP_AXOLOTL ? 5.4f : 5.2f;
  if (P.neck == NK_CAPE) cape_back(&f);
  if (P.species == SP_AXOLOTL) axolotl(mood, t, blink, baby);
  else if (P.species == SP_DRAGON) dragon(mood, t, blink, baby);
  else fox(mood, t, blink, baby);
  wear_neck(P.neck, &f);
  wear_face(P.face, &f);
  int h = P.head;
  if (h == HD_NONE && majestic()) h = HD_CROWN; /* a crown for the well-raised adults */
  wear_head(h, &f);
}
static void draw_pet(float x, float ground, int dir) {
  MONO = P.mono;
  draw_pet_in(x, ground, dir);
  MONO = false;
}

/* ---- the environment (Personnaliser > Decor, Meuble) */
enum { DC_ROOM, DC_GARDEN, DC_BEACH, DC_SPACE, DC_CAVE, DC_SNOW, DC_OCEAN, DC_VOLCANO, DC_FOREST, N_DECORS };
static const char *const decor_name[N_DECORS] = {"Chambre", "Jardin", "Plage", "Espace", "Grotte",
                                                 "Neige",   "Ocean",  "Volcan", "Foret"};
enum { FU_NONE, FU_PLANT, FU_LAMP, FU_BALL, FU_BASKET, FU_PLUSH, FU_AQUARIUM, FU_GUITAR, FU_TROPHY, FU_TREE, N_FURN };
static const char *const furn_name[N_FURN] = {"Aucun",   "Plante",   "Lampe",   "Ballon",  "Panier",
                                              "Peluche", "Aquarium", "Guitare", "Trophee", "Sapin"};
static const char *const theme_name[2] = {"Kawaii", "Realiste"};
static float wrapf(float a, float b) { return a - floorf(a / b) * b; }

/* rows y0..y1 of colour c, textured with noise in the realistic theme
 * (sx, sy: size of the grain, amp: 0..64) */
static void ground(int y0, int y1, uint32_t c, int amp, int sx, int sy) {
  int a = NP_MAX(y0, gfx_y0), b = NP_MIN(y1, gfx_y1);
  if (a >= b) return;
  if (!REAL) {
    gfx_fill(0, a, SCREEN_W, b - a, C(c));
    return;
  }
  float f[3];
  split(c, f);
  for (int y = a; y < b; y++) {
    float depth = .75f + .35f * (float)(y - y0) / (float)NP_MAX(y1 - y0, 1);
    for (int x = 0; x < SCREEN_W; x++) {
      uint32_t h = hash2(x / sx, y / sy) ^ hash2(x / (sx * 3 + 1), y / (sy * 2 + 1));
      float k = depth * (1 + (float)((int)(h & 63) - 32) * (float)amp / 2048.f);
      int r = (int)(f[0] * k), g = (int)(f[1] * k), bl = (int)(f[2] * k);
      *pix(x, y) = RGB(r > 255 ? 255 : r, g > 255 ? 255 : g, bl > 255 ? 255 : bl);
    }
  }
}
static void sky(uint32_t top, uint32_t bottom, bool stars) {
  gfx_vgrad(0, ROOM_Y, SCREEN_W, FLOOR_Y - ROOM_Y, top, bottom);
  if (stars)
    for (int y = NP_MAX(ROOM_Y, gfx_y0); y < NP_MIN(FLOOR_Y, gfx_y1); y++)
      for (int x = 3; x < SCREEN_W; x += 7) {
        uint32_t h = hash2(x, y);
        if ((h & 255) < 3) *pix(x + (int)((h >> 8) & 3), y) = RGB(255, 255, 230);
      }
}
/* a lit blob or a flat one, in screen coordinates */
static void blob(float cx, float cy, float rx, float ry, uint32_t rgb) {
  if (REAL) {
    ell(cx, cy, rx + 1, ry + 1, C(darker(rgb)), 256);
    ell_real(cx, cy, rx, ry, rgb, MAT_PLAIN);
  } else {
    ell(cx, cy, rx + 1.5f, ry + 1.5f, OUT, 256);
    ell(cx, cy, rx, ry, C(rgb), 256);
  }
}
static void wedge(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgb) {
  tri_any(x0, y0, x1, y1, x2, y2, C(rgb), 256, REAL, rgb, MAT_PLAIN);
}

/* small living things of the decors */
static void butterfly(float x, float y, uint32_t c, uint32_t t) {
  float w = 2 + fabsf(sinf((float)t / 90.f)) * 4;
  ell(x - w, y, w, 3, C(c), 240), ell(x + w, y, w, 3, C(c), 240);
  ell(x - w * .7f, y + 3, w * .7f, 2, C(lighter(c, 80)), 240), ell(x + w * .7f, y + 3, w * .7f, 2, C(lighter(c, 80)), 240);
  gfx_fill((int)x, (int)y - 2, 1, 6, RGB(40, 30, 40));
}
static void bird(float x, float y, uint32_t t, color_t c) {
  float f = sinf((float)t / 120.f) * 3;
  v2_line((int)x - 6, (int)(y - f), (int)x, (int)y, 1, c);
  v2_line((int)x, (int)y, (int)x + 6, (int)(y - f), 1, c);
}
static void sun(int x, int y, int r, uint32_t t) {
  for (int k = 0; k < 8; k++) { /* turning rays */
    float a = (float)k * .785f + (float)t / 3000.f;
    v2_line(x + (int)(cosf(a) * (float)(r + 3)), y + (int)(sinf(a) * (float)(r + 3)), x + (int)(cosf(a) * (float)(r + 8)),
            y + (int)(sinf(a) * (float)(r + 8)), 2, C(0xFFE07A));
  }
  gfx_circle(x, y, r + 3, C(0xFFE9A0), 120);
  gfx_circle(x, y, r, C(0xFFD23A), 256);
}
static void cloud(float x, float y, float s) {
  blob(x, y, 16 * s, 7 * s, 0xFFFFFF), blob(x + 12 * s, y - 4 * s, 10 * s, 8 * s, 0xFFFFFF);
  blob(x - 10 * s, y - 2 * s, 9 * s, 6 * s, 0xFFFFFF);
}
static float drift(float speed, float phase, float span) { /* a position that loops across the screen */
  float v = (float)A.t * speed + phase;
  return v - floorf(v / span) * span - 40;
}

static void decor(bool night, const sti_palette_t *p) {
  int d = P.decor % N_DECORS;
  uint32_t t = A.t;
  (void)p;
  if (gfx_y1 <= ROOM_Y || gfx_y0 >= ROOM_B) return;
  switch (d) {
    case DC_ROOM: {
      /* a cosy room: pastel wall with dots, a garland, a frame, a wooden floor, a rug */
      gfx_vgrad(0, ROOM_Y, SCREEN_W, FLOOR_Y - ROOM_Y, REAL ? 0xF6E3CF : 0xD9C8FF, REAL ? 0xE8CDB2 : 0xF0E6FF);
      for (int y = ROOM_Y + 10; y < FLOOR_Y - 6; y += 18)
        for (int x = ((y / 18) & 1) * 12 + 6; x < SCREEN_W; x += 24)
          gfx_circle(x, y, 2, C(REAL ? 0xE6C8A8 : 0xFFFFFF), REAL ? 150 : 200);
      for (int i = 0; i < 12; i++) { /* the garland, it blinks */
        int x = 14 + i * 26, y = ROOM_Y + 30 + (i % 2) * 3;
        static const uint32_t gc[4] = {0xFF5C93, 0xFFD23A, 0x4CC8E0, 0x7BD36A};
        bool on = ((t / 400 + (uint32_t)i) % 3) != 0;
        if (on) gfx_circle(x, y, 5, C(gc[i % 4]), 70);
        gfx_circle(x, y, 2, C(on ? gc[i % 4] : 0x8A7A90), 256);
      }
      gfx_fill(0, ROOM_Y + 31, SCREEN_W, 1, C(0x6A5A70));
      /* a frame with a heart */
      gfx_rrect(24, ROOM_Y + 50, 34, 28, 3, C(0xC08A50), 256);
      gfx_rrect(28, ROOM_Y + 54, 26, 20, 2, C(0xFFF4E8), 256);
      heart(41, ROOM_Y + 61, 5, C(0xFF5C93));
      /* the floor */
      ground(FLOOR_Y, ROOM_B, REAL ? 0xC8915A : 0xF0C79A, 20, 9, 2);
      for (int y = FLOOR_Y + 8; y < ROOM_B; y += 9) gfx_fill(0, y, SCREEN_W, 1, C(REAL ? 0x9A6A40 : 0xD8A878));
      for (int y = FLOOR_Y; y < ROOM_B; y += 9)
        for (int x = ((y / 9) & 1) * 40; x < SCREEN_W; x += 80) gfx_fill(x, y, 1, 9, C(REAL ? 0x9A6A40 : 0xD8A878));
      gfx_fill(0, FLOOR_Y - 4, SCREEN_W, 4, C(REAL ? 0xFFFFFF : 0xB8A0E0));
      ell(160, GROUND + 1, 110, 9, C(0xFF8FB8), 230); /* the rug */
      ell(160, GROUND + 1, 96, 6, C(0xFFB8D0), 230);
      /* the window, a sunbeam by day */
      int wx = 236, wy = ROOM_Y + 48;
      gfx_fill(wx - 3, wy - 3, 62, 46, C(REAL ? 0xFFFFFF : 0x8A6AC8));
      gfx_vgrad(wx, wy, 56, 40, night ? 0x0A1030 : 0x6EC6FF, night ? 0x1A2450 : 0xD6F2FF);
      if (night) {
        gfx_circle(wx + 14, wy + 11, 5, C(0xFFF1C0), 256);
        gfx_circle(wx + 16, wy + 10, 4, C(0x0E1436), 256);
        for (int k = 0; k < 4; k++)
          if ((t / 300 + (uint32_t)k) % 4) gfx_fill(wx + 30 + k * 6, wy + 6 + (k * 13) % 28, 1, 1, C(0xFFFFFF));
      } else {
        gfx_circle(wx + 42, wy + 12, 6, C(0xFFD23A), 256);
        ell(wx + 14 + (float)((t / 80) % 40), wy + 26, 8, 3, C(0xFFFFFF), 230);
        tri((float)wx, (float)wy + 40, (float)wx + 56, (float)wy + 40, (float)wx - 30, (float)ROOM_B, C(0xFFF4C0), 40);
      }
      gfx_fill(wx + 27, wy, 3, 40, C(REAL ? 0xFFFFFF : 0x8A6AC8));
      gfx_fill(wx, wy + 19, 56, 3, C(REAL ? 0xFFFFFF : 0x8A6AC8));
      break;
    }
    case DC_GARDEN:
      if (night) sky(0x0B1240, 0x3A3A7A, true);
      else sky(0x4FB4FF, 0xC8F0FF, false);
      if (night) gfx_circle(60, ROOM_Y + 22, 9, C(0xFFF1C0), 256);
      else sun(60, ROOM_Y + 24, 11, t);
      if (!night) {
        cloud(drift(.012f, 60, 400), ROOM_Y + 18, 1);
        cloud(drift(.008f, 260, 400), ROOM_Y + 36, .7f);
        bird(drift(.03f, 0, 420), ROOM_Y + 30 + sinf((float)t / 700.f) * 6, t, RGB(40, 40, 70));
        bird(drift(.03f, 20, 420), ROOM_Y + 38 + sinf((float)t / 650.f) * 6, t + 200, RGB(40, 40, 70));
      }
      blob(70, FLOOR_Y + 4, 100, 24, night ? 0x2A5A4A : 0x6CD45A);
      blob(260, FLOOR_Y + 6, 120, 28, night ? 0x234C3E : 0x52C048);
      ground(FLOOR_Y, ROOM_B, night ? 0x2C6A3C : 0x5CC84A, 18, 2, 4);
      for (int i = 0; i < 16; i++) { /* tufts and flowers that sway */
        int x = (int)(hash2(i, 7) % 300) + 10, y = FLOOR_Y + 6 + (int)(hash2(i, 9) % 26);
        int sw = (int)(sinf((float)t / 500.f + (float)i) * 2);
        v2_line(x, y, x - 2 + sw, y - 6, 1, C(night ? 0x1E4026 : 0x2E9A30));
        v2_line(x, y, x + 2 + sw, y - 6, 1, C(night ? 0x1E4026 : 0x2E9A30));
        if (i % 2 == 0) {
          static const uint32_t fc[4] = {0xFF5C93, 0xFFE45A, 0xFFFFFF, 0xB070FF};
          for (int k = 0; k < 4; k++)
            gfx_circle(x + 4 + sw + (k % 2 ? 2 : -2) * (k < 2), y - 7 + (k % 2 ? 0 : 2) * (k >= 2) - 1, 2, C(fc[i % 4]), 256);
          gfx_circle(x + 4 + sw, y - 7, 1, C(0xFFB000), 256);
        }
      }
      if (night) { /* fireflies */
        for (int i = 0; i < 7; i++) {
          float fx = 30 + (float)((i * 47) % 260) + sinf((float)t / 900.f + (float)i) * 14;
          float fy = (float)ROOM_Y + 50 + (float)((i * 29) % 60) + cosf((float)t / 700.f + (float)i) * 8;
          if ((t / 250 + (uint32_t)i) % 5) gfx_circle((int)fx, (int)fy, 3, C(0xE8FF7A), 120), gfx_fill((int)fx, (int)fy, 2, 2, C(0xF8FFC0));
        }
      } else {
        butterfly(80 + sinf((float)t / 1300.f) * 50, ROOM_Y + 70 + sinf((float)t / 400.f) * 10, 0xFF8FC0, t);
        butterfly(240 + cosf((float)t / 1100.f) * 40, ROOM_Y + 56 + cosf((float)t / 500.f) * 12, 0xFFD23A, t + 300);
      }
      break;
    case DC_BEACH:
      if (night) sky(0x0B1240, 0x40407A, true);
      else sky(0x3FA8FF, 0xFFE8C8, false);
      if (night) gfx_circle(250, ROOM_Y + 20, 9, C(0xFFF1C0), 256);
      else sun(250, ROOM_Y + 26, 13, t);
      if (!night) {
        cloud(drift(.01f, 120, 400), ROOM_Y + 16, .8f);
        bird(drift(.035f, 100, 420), ROOM_Y + 22 + sinf((float)t / 600.f) * 5, t, RGB(255, 255, 255));
      }
      gfx_vgrad(0, FLOOR_Y - 26, SCREEN_W, 26, night ? 0x183A7A : 0x1890E0, night ? 0x2A5A9A : 0x3FD8E8);
      for (int i = 0; i < 9; i++) { /* waves and sparkles */
        int wx = (int)((t / 50 + (uint32_t)i * 57) % 360) - 20, wy = FLOOR_Y - 22 + (i % 5) * 4;
        gfx_fill(wx, wy, 16, 1, C(0xE8F8FF));
        if (!night && (t / 200 + (uint32_t)i) % 3 == 0) gfx_fill(wx + 22, wy + 2, 2, 2, C(0xFFFFFF));
      }
      { /* the foam on the sand, coming and going */
        int fy = FLOOR_Y + (int)(sinf((float)t / 900.f) * 3);
        ell(160, (float)fy, 200, 4, C(0xFFFFFF), 200);
      }
      ground(FLOOR_Y + 2, ROOM_B, night ? 0xA8946A : 0xFFE0A0, 12, 2, 2);
      /* a palm tree */
      for (int k = 0; k < 11; k++) blob(22 + (float)k * 1.5f, ROOM_B - 8 - (float)k * 13, 5, 8, 0xA87040);
      for (int k = 0; k < 5; k++) {
        float a = -2.6f + (float)k * .55f + sinf((float)t / 800.f) * .05f;
        wedge(38, ROOM_Y + 34, 38 + cosf(a) * 34, ROOM_Y + 34 + sinf(a) * 14 + 16, 38 + cosf(a) * 30 + 4,
              ROOM_Y + 34 + sinf(a) * 14 + 22, k % 2 ? 0x3EA84A : 0x5CC864);
      }
      blob(40, ROOM_Y + 38, 4, 4, 0x7A4A20);
      blob(120, FLOOR_Y + 24, 5, 3, 0xFFB4A0), blob(205, FLOOR_Y + 28, 4, 3, 0xFFF0E0);
      break;
    case DC_SPACE:
      sky(0x0A0420, 0x2A1050, false);
      ell(90, ROOM_Y + 40, 70, 26, C(0xB050E0), 40); /* nebulas */
      ell(230, ROOM_Y + 60, 80, 22, C(0x3AA0F0), 35);
      for (int y = NP_MAX(ROOM_Y, gfx_y0); y < NP_MIN(FLOOR_Y, gfx_y1); y++) /* stars that twinkle */
        for (int x = 3; x < SCREEN_W; x += 7) {
          uint32_t h = hash2(x, y);
          if ((h & 255) < 4 && ((t / 300 + (h >> 10)) % 6)) *pix(x + (int)((h >> 8) & 3), y) = RGB(255, 255, 230);
        }
      { /* a shooting star, every few seconds */
        uint32_t ph = t % 5000;
        if (ph < 700) {
          float k = (float)ph / 700.f, sx = 40 + k * 200, sy = ROOM_Y + 10 + k * 40;
          v2_line((int)sx, (int)sy, (int)(sx - 24), (int)(sy - 5), 1, C(0xFFFFFF));
          gfx_circle((int)sx, (int)sy, 2, C(0xFFFFFF), 256);
        }
      }
      blob(70, ROOM_Y + 34, 18, 18, 0xE07AE8);
      ell(70, ROOM_Y + 34, 30, 4, C(0xFFD27A), 220);
      ell(70, ROOM_Y + 34, 24, 2, C(0x1A0A36), 256);
      blob(270, ROOM_Y + 28, 9, 9, 0x4A9AF0), ell(268, ROOM_Y + 26, 4, 3, C(0x6AD86A), 230);
      ground(FLOOR_Y, ROOM_B, 0xB8B0D8, 12, 4, 3);
      blob(40, FLOOR_Y + 16, 14, 4, 0x9088B8), blob(180, FLOOR_Y + 26, 18, 5, 0x9088B8);
      blob(290, FLOOR_Y + 12, 10, 3, 0x9088B8);
      break;
    case DC_CAVE: {
      gfx_vgrad(0, ROOM_Y, SCREEN_W, FLOOR_Y - ROOM_Y, 0x4A3048, 0x6A4A3A);
      if (REAL)
        for (int y = NP_MAX(ROOM_Y, gfx_y0); y < NP_MIN(FLOOR_Y, gfx_y1); y++)
          for (int x = 0; x < SCREEN_W; x++) {
            uint32_t h = hash2(x / 6, y / 5);
            if ((h & 7) == 0) gfx_fill_alpha(x, y, 1, 1, RGB(0, 0, 0), 40);
          }
      for (int i = 0; i < 9; i++) { /* stalactites */
        float x = 12 + (float)i * 37, h = 10 + (float)(hash2(i, 3) % 22);
        wedge(x - 8, ROOM_Y, x + 8, ROOM_Y, x, ROOM_Y + h, 0x8A6A5A);
      }
      /* two torches that flicker */
      for (int k = 0; k < 2; k++) {
        int tx = k ? 220 : 110, ty = ROOM_Y + 40;
        float fl = 1 + sinf((float)t / 70.f + (float)k * 2) * .15f;
        ell((float)tx, (float)ty, 40 * fl, 30 * fl, C(0xFFA040), 50);
        gfx_fill(tx - 2, ty, 4, 16, C(0x5A3A20));
        ell((float)tx, (float)ty - 4, 4 * fl, 7 * fl, C(0xFF8A2A), 256);
        ell((float)tx, (float)ty - 3, 2, 4 * fl, C(0xFFE07A), 256);
      }
      for (int i = 0; i < 3; i++) { /* crystals that glow, pulsing */
        float x = 26 + (float)i * 12, h = 22 + (float)i * 6, pulse = .6f + .4f * sinf((float)t / 500.f + (float)i);
        uint32_t c = i == 1 ? 0x6AE8F0 : 0xC070FF;
        ell(x, FLOOR_Y - h / 2, 16, h * .8f, C(c), (int)(80 * pulse));
        wedge(x - 5, FLOOR_Y, x + 5, FLOOR_Y, x, FLOOR_Y - h, c);
      }
      ground(FLOOR_Y, ROOM_B, 0x8A6A52, 16, 4, 3);
      for (int i = 0; i < 7; i++) blob(150 + (float)(i % 4) * 6, FLOOR_Y + 2 - (float)(i / 4) * 4, 4, 2.2f, 0xFFD23A);
      if ((t / 150) % 8 == 0) gfx_fill(158, FLOOR_Y - 6, 2, 2, C(0xFFFFFF)); /* a glint on the gold */
      break;
    }
    case DC_SNOW: { /* snowy mountains, pines, a snowman, snow falling */
      if (night) sky(0x0E1A44, 0x3A4A86, true);
      else sky(0x8EC8FF, 0xE8F4FF, false);
      if (night) gfx_circle(250, ROOM_Y + 22, 9, C(0xFFF1C0), 256);
      wedge(-20, FLOOR_Y, 70, ROOM_Y + 30, 160, FLOOR_Y, night ? 0x5A6A9A : 0xB8C8E8);
      wedge(110, FLOOR_Y, 210, ROOM_Y + 18, 320, FLOOR_Y, night ? 0x4A5A8A : 0xA8BCE0);
      wedge(48, ROOM_Y + 52, 70, ROOM_Y + 30, 92, ROOM_Y + 52, 0xFFFFFF);
      wedge(182, ROOM_Y + 46, 210, ROOM_Y + 18, 238, ROOM_Y + 46, 0xFFFFFF);
      ground(FLOOR_Y, ROOM_B, night ? 0xC8D0E8 : 0xF4F8FF, 10, 3, 2);
      for (int i = 0; i < 3; i++) { /* pines with snow on them */
        float x = (float)(i == 0 ? 120 : i == 1 ? 232 : 300), b = FLOOR_Y + 6 + (float)(i % 2) * 4;
        gfx_fill((int)x - 2, (int)b - 8, 5, 10, C(0x6A4A30));
        for (int k = 0; k < 3; k++) {
          float y = b - 8 - (float)k * 13, w = 18 - (float)k * 4;
          wedge(x - w, y, x + w, y, x, y - 20, night ? 0x1E5A44 : 0x2E8A5A);
          wedge(x - w * .5f, y - 10, x + w * .5f, y - 10, x, y - 20, 0xFFFFFF);
        }
      }
      /* the snowman */
      blob(44, FLOOR_Y + 14, 17, 15, 0xFFFFFF), blob(44, FLOOR_Y - 9, 12, 11, 0xFFFFFF);
      gfx_fill(39, FLOOR_Y - 13, 2, 2, C(0x202020)), gfx_fill(48, FLOOR_Y - 13, 2, 2, C(0x202020));
      tri(44, FLOOR_Y - 9, 44, FLOOR_Y - 6, 54, FLOOR_Y - 8, C(0xFF8A2A), 256);
      gfx_fill(32, FLOOR_Y - 21, 24, 3, C(0x202020)), gfx_fill(36, FLOOR_Y - 32, 16, 11, C(0x202020));
      gfx_fill(36, FLOOR_Y - 24, 16, 2, C(0xE0303A));
      ell(44, FLOOR_Y + 1, 13, 3, C(0xE0303A), 256);
      for (int i = 0; i < 40; i++) { /* snowflakes */
        float sx = (float)(hash2(i, 1) % 340) + sinf((float)t / 700.f + (float)i) * 8 - 10;
        float sp = .015f + (float)(hash2(i, 2) % 20) / 1000.f;
        float sy = (float)ROOM_Y + wrapf((float)t * sp + (float)(hash2(i, 3) % 180), (float)(ROOM_B - ROOM_Y));
        gfx_circle((int)sx, (int)sy, i % 3 ? 1 : 2, C(0xFFFFFF), 230);
      }
      break;
    }
    case DC_OCEAN: { /* under the sea: light from above, seaweed, fish, bubbles, coral */
      gfx_vgrad(0, ROOM_Y, SCREEN_W, ROOM_B - ROOM_Y, night ? 0x061840 : 0x2AB4E8, night ? 0x0A2A50 : 0x0A4A9A);
      for (int i = 0; i < 4; i++) { /* rays */
        float x = 40 + (float)i * 80 + sinf((float)t / 1500.f + (float)i) * 10;
        tri(x - 10, ROOM_Y, x + 14, ROOM_Y, x + 40, FLOOR_Y + 20, C(0xCFF4FF), night ? 14 : 34);
      }
      for (int i = 0; i < 3; i++) { /* fish */
        float sp = .02f + (float)i * .008f, fx = drift(i % 2 ? -sp : sp, (float)i * 130, 400);
        float fy = (float)ROOM_Y + 40 + (float)i * 28 + sinf((float)t / 600.f + (float)i) * 6;
        int d = i % 2 ? -1 : 1;
        static const uint32_t fc[3] = {0xFF8A2A, 0xFFD23A, 0xFF6AB0};
        tri(fx - (float)d * 10, fy, fx - (float)d * 18, fy - 6, fx - (float)d * 18, fy + 6, C(fc[i]), 256);
        ell(fx, fy, 11, 6.5f, C(fc[i]), 256);
        gfx_fill((int)fx - 2, (int)fy - 6, 3, 12, C(0xFFFFFF));
        gfx_circle((int)(fx + (float)d * 6), (int)fy - 1, 1, C(0x101010), 256);
      }
      ground(FLOOR_Y + 4, ROOM_B, night ? 0x8A7A5A : 0xF0D8A0, 14, 2, 2);
      for (int i = 0; i < 6; i++) { /* seaweed that sways */
        float x = 18 + (float)i * 58 + (float)(hash2(i, 5) % 14);
        for (int k = 0; k < 7; k++) {
          float sw = sinf((float)t / 600.f + (float)k * .5f + (float)i) * (float)k * 1.3f;
          ell(x + sw, FLOOR_Y + 8 - (float)k * 9, 4, 6, C(k % 2 ? 0x2EA85A : 0x3EC86A), 256);
        }
      }
      for (int i = 0; i < 2; i++) { /* coral */
        float x = i ? 262 : 96;
        uint32_t cc = i ? 0xFF6A8A : 0xFF9A5A;
        blob(x, FLOOR_Y + 8, 9, 5, cc);
        for (int k = -1; k <= 1; k++) blob(x + (float)k * 7, FLOOR_Y - 2 - (float)(k ? 0 : 6), 3, 9, cc);
      }
      blob(180, FLOOR_Y + 22, 6, 4, 0xFFB4C0), blob(40, FLOOR_Y + 26, 5, 3, 0xFFF0E0); /* shells */
      for (int i = 0; i < 9; i++) { /* bubbles going up */
        float bx = 20 + (float)((i * 71) % 290) + sinf((float)t / 300.f + (float)i) * 3;
        float by = (float)ROOM_B - wrapf((float)t * .03f + (float)(i * 40), (float)(ROOM_B - ROOM_Y));
        gfx_circle((int)bx, (int)by, 2 + i % 3, C(0xCFF4FF), 120);
        gfx_fill((int)bx - 1, (int)by - 1, 1, 1, C(0xFFFFFF));
      }
      break;
    }
    case DC_VOLCANO: { /* a volcano, lava flowing, smoke and embers */
      sky(night ? 0x200820 : 0xFF8A4A, night ? 0x5A1A2A : 0xFFD08A, night);
      float pulse = .7f + .3f * sinf((float)t / 300.f);
      ell(180, ROOM_Y + 40, 60, 30, C(0xFF6A2A), (int)(60 * pulse));
      wedge(70, FLOOR_Y, 160, ROOM_Y + 44, 290, FLOOR_Y, 0x5A3A3A);
      wedge(160, ROOM_Y + 44, 200, ROOM_Y + 44, 290, FLOOR_Y, 0x4A2E30);
      ell(180, ROOM_Y + 45, 21, 5, C(0xFF8A2A), 256);
      ell(180, ROOM_Y + 45, 13, 3, C(0xFFE07A), 256);
      for (int k = 0; k < 2; k++) { /* lava streams */
        float x0 = 172 + (float)k * 16;
        for (int j = 0; j < 12; j++) {
          float y = ROOM_Y + 48 + (float)j * 7, x = x0 + sinf((float)j * .7f + (float)k) * 5 + (float)j * (k ? 2.5f : -1.5f);
          ell(x, y, 3.5f, 4, C((j + (int)(t / 120)) % 3 ? 0xFF6A1A : 0xFFB03A), 256);
        }
      }
      for (int i = 0; i < 5; i++) { /* smoke */
        float k = wrapf((float)t / 2400.f + (float)i * .2f, 1.f);
        ell(180 + sinf(k * 6 + (float)i) * 10 + k * 30, ROOM_Y + 36 - k * 40, 8 + k * 14, 6 + k * 10, C(0x6A5A5A),
            (int)(150 * (1 - k)));
      }
      ground(FLOOR_Y, ROOM_B, 0x3A2A2E, 22, 3, 2);
      for (int i = 0; i < 5; i++) { /* glowing cracks */
        int x = 20 + i * 64, y = FLOOR_Y + 10 + (i % 3) * 9;
        v2_line(x, y, x + 12, y + 3, 1, C(0xFF8A2A)), v2_line(x + 12, y + 3, x + 20, y - 1, 1, C(0xFF8A2A));
      }
      for (int i = 0; i < 12; i++) { /* embers */
        float ex = 20 + (float)((i * 53) % 290) + sinf((float)t / 500.f + (float)i) * 6;
        float ey = (float)ROOM_B - wrapf((float)t * .025f + (float)(i * 31), (float)(ROOM_B - ROOM_Y));
        gfx_fill((int)ex, (int)ey, 2, 2, C(i % 2 ? 0xFFE07A : 0xFF8A2A));
      }
      break;
    }
    case DC_FOREST: { /* big trees, light through the leaves, mushrooms, leaves falling */
      sky(night ? 0x0A1A2A : 0x9AE0C8, night ? 0x1A3A3A : 0xE8FFE0, night);
      for (int i = 0; i < 6; i++) blob(20 + (float)i * 58, FLOOR_Y - 30, 34, 28, night ? 0x1A3A2E : 0x4AA86A);
      for (int k = 0; k < 3; k++) { /* trunks and their crowns */
        int x = k == 0 ? 30 : k == 1 ? 140 : 300;
        gfx_fill(x - 9, ROOM_Y + 40, 18, FLOOR_Y - ROOM_Y - 30, C(night ? 0x3A2A20 : 0x7A5030));
        gfx_fill(x - 4, ROOM_Y + 50, 3, FLOOR_Y - ROOM_Y - 46, C(night ? 0x2A1E16 : 0x5A3A20));
        blob((float)x, ROOM_Y + 26, 44, 26, night ? 0x1E4A34 : 0x3E9A4E);
        blob((float)x + 18, ROOM_Y + 14, 26, 16, night ? 0x245A3E : 0x5CC064);
      }
      if (!night)
        for (int i = 0; i < 3; i++) {
          float x = 70 + (float)i * 90;
          tri(x, ROOM_Y + 30, x + 20, ROOM_Y + 30, x + 50, FLOOR_Y + 20, C(0xFFF4B0), 40);
        }
      ground(FLOOR_Y, ROOM_B, night ? 0x2A5A34 : 0x5CB84A, 18, 2, 4);
      for (int i = 0; i < 3; i++) { /* mushrooms */
        float x = i == 0 ? 72 : i == 1 ? 210 : 246, b = FLOOR_Y + 10 + (float)(i % 2) * 8;
        gfx_fill((int)x - 2, (int)b - 9, 5, 9, C(0xFFF4E0));
        blob(x, b - 10, 9, 6, 0xE0303A);
        gfx_circle((int)x - 3, (int)b - 12, 1, C(0xFFFFFF), 256), gfx_circle((int)x + 3, (int)b - 11, 1, C(0xFFFFFF), 256);
      }
      if (night) {
        for (int i = 0; i < 8; i++) {
          float fx = 30 + (float)((i * 41) % 260) + sinf((float)t / 900.f + (float)i) * 14;
          float fy = (float)ROOM_Y + 60 + (float)((i * 23) % 80) + cosf((float)t / 700.f + (float)i) * 8;
          if ((t / 250 + (uint32_t)i) % 5) gfx_circle((int)fx, (int)fy, 3, C(0xE8FF7A), 120), gfx_fill((int)fx, (int)fy, 2, 2, C(0xF8FFC0));
        }
        gfx_circle(132, ROOM_Y + 62, 2, C(0xFFE07A), 256), gfx_circle(140, ROOM_Y + 62, 2, C(0xFFE07A), 256); /* an owl */
      } else {
        for (int i = 0; i < 6; i++) { /* leaves */
          float lx = 20 + (float)((i * 67) % 290) + sinf((float)t / 400.f + (float)i) * 12;
          float ly = (float)ROOM_Y + wrapf((float)t * .02f + (float)(i * 37), (float)(ROOM_B - ROOM_Y));
          ell(lx, ly, 3, 1.6f, C(i % 2 ? 0xF0A030 : 0x8AD050), 256);
        }
      }
      break;
    }
  }
}

static void furniture(bool night) {
  int f = P.furn % N_FURN;
  float x = 284, g = GROUND;
  switch (f) {
    case FU_PLANT:
      for (int k = -2; k <= 2; k++) /* leaves */
        wedge(x, g - 22, x + (float)k * 9 - 4, g - 40 - (float)(4 - (k < 0 ? -k : k)) * 8, x + (float)k * 9 + 4,
              g - 38 - (float)(4 - (k < 0 ? -k : k)) * 8, k % 2 ? 0x3E9A4A : 0x5CC064);
      wedge(x - 12, g - 22, x + 12, g - 22, x + 8, g, 0xC8643A);
      wedge(x - 12, g - 22, x + 8, g, x - 8, g, 0xC8643A);
      blob(x, g - 22, 13, 3, 0xD8784A);
      break;
    case FU_LAMP:
      if (night) ell(x, g - 46, 34, 30, C(0xFFE07A), 60);
      blob(x, g - 2, 12, 3, 0x6A5A50);
      gfx_fill((int)x - 1, (int)g - 44, 3, 42, C(0x6A5A50));
      wedge(x - 9, g - 58, x + 9, g - 58, x + 15, g - 40, 0xFFE8B0);
      wedge(x - 9, g - 58, x + 15, g - 40, x - 15, g - 40, 0xFFE8B0);
      break;
    case FU_BALL:
      blob(x, g - 11, 11, 11, 0xE8433A);
      ell(x, g - 11, 11, 3, C(0xFFFFFF), 230);
      gfx_circle((int)x - 4, (int)g - 16, 2, C(0xFFFFFF), 200);
      break;
    case FU_BASKET:
      blob(x - 6, g - 7, 26, 8, 0xB07A45);
      blob(x - 6, g - 11, 20, 4, 0xFF9AB8);
      for (int k = -3; k <= 3; k++) gfx_fill((int)x - 6 + k * 6, (int)g - 6, 1, 6, C(0x7A5030));
      break;
    case FU_PLUSH: /* a teddy bear */
      blob(x, g - 9, 11, 10, 0xC08A5A);
      blob(x, g - 26, 10, 9, 0xC08A5A);
      blob(x - 8, g - 33, 4, 4, 0xC08A5A), blob(x + 8, g - 33, 4, 4, 0xC08A5A);
      blob(x, g - 23, 4, 3, 0xF0D0A8);
      gfx_fill((int)x - 4, (int)g - 29, 2, 2, C(0x202020)), gfx_fill((int)x + 3, (int)g - 29, 2, 2, C(0x202020));
      gfx_fill((int)x - 1, (int)g - 25, 2, 2, C(0x202020));
      blob(x - 9, g - 4, 4, 3, 0xC08A5A), blob(x + 9, g - 4, 4, 3, 0xC08A5A);
      ell(x, g - 18, 6, 2, C(0xE0303A), 256);
      break;
    case FU_AQUARIUM: {
      float y0 = g - 50;
      gfx_fill((int)x - 22, (int)g - 14, 44, 14, C(0x7A5030));
      gfx_rrect((int)x - 24, (int)y0 - 2, 48, 40, 4, C(0x2A2A3A), 256);
      gfx_vgrad((int)x - 21, (int)y0 + 4, 42, 32, 0x7AD8F8, 0x2A8AD0);
      for (int i = 0; i < 2; i++) {
        float fx = x - 12 + (float)((A.t / 40 + (uint32_t)i * 13) % 24), fy = y0 + 14 + (float)i * 10;
        ell(fx, fy, 4, 2.5f, C(i ? 0xFFD23A : 0xFF8A2A), 256);
      }
      for (int k = 0; k < 3; k++) ell(x - 14 + (float)k * 3, g - 18 - (float)k * 5, 1.5f, 5, C(0x3EC86A), 256);
      gfx_fill((int)x - 21, (int)g - 18, 42, 2, C(0xF0D8A0));
      gfx_fill((int)x - 18, (int)y0 + 6, 2, 14, C(0xFFFFFF));
      break;
    }
    case FU_GUITAR:
      gfx_fill((int)x - 2, (int)g - 62, 4, 34, C(0x5A3A20));
      gfx_fill((int)x - 3, (int)g - 66, 6, 6, C(0x3A2A1A));
      blob(x, g - 26, 10, 8, 0xD8843A), blob(x, g - 12, 13, 11, 0xD8843A);
      gfx_circle((int)x, (int)g - 19, 3, C(0x3A2A1A), 256);
      gfx_fill((int)x - 1, (int)g - 60, 1, 50, C(0xFFF0D0)), gfx_fill((int)x + 1, (int)g - 60, 1, 50, C(0xFFF0D0));
      gfx_fill((int)x - 6, (int)g - 8, 12, 2, C(0x3A2A1A));
      break;
    case FU_TROPHY:
      gfx_fill((int)x - 12, (int)g - 8, 24, 8, C(0x5A3A2A));
      gfx_fill((int)x - 3, (int)g - 20, 6, 12, C(0xE8B030));
      wedge(x - 14, g - 44, x + 14, g - 44, x, g - 20, 0xFFD23A);
      blob(x, g - 34, 12, 11, 0xFFD23A);
      gfx_rrect_outline((int)x - 20, (int)g - 42, 9, 12, 4, 2, C(0xE8B030), 256);
      gfx_rrect_outline((int)x + 11, (int)g - 42, 9, 12, 4, 2, C(0xE8B030), 256);
      if ((A.t / 200) % 6 == 0) sparkle(x - 5, g - 38, 3, 0xFFFFFF);
      break;
    case FU_TREE: { /* a decorated tree, its lights blink */
      gfx_fill((int)x - 3, (int)g - 10, 7, 10, C(0x6A4A30));
      for (int k = 0; k < 3; k++) {
        float y = g - 8 - (float)k * 15, w = 20 - (float)k * 5;
        wedge(x - w, y, x + w, y, x, y - 24, 0x2E9A5A);
      }
      static const uint32_t bc[4] = {0xFF4F5A, 0xFFD23A, 0x4CC8E0, 0xFF8FD0};
      for (int i = 0; i < 7; i++) {
        float bx = x - 12 + (float)((i * 7) % 24), by = g - 14 - (float)((i * 7) % 40);
        bool on = (A.t / 300 + (uint32_t)i) % 3 != 0;
        gfx_circle((int)bx, (int)by, 2, C(on ? bc[i % 4] : 0x6A6A6A), 256);
      }
      sparkle(x, g - 58, 4, 0xFFE07A);
      break;
    }
    default: break;
  }
}

/* droppings, food and effects */
static void poop(int x) {
  color_t c = C(0x8B5A2B), hi = C(0xB07A45);
  ell((float)x, GROUND - 4, 10, 5, c, 256);
  ell((float)x, GROUND - 10, 7, 4, c, 256);
  ell((float)x, GROUND - 15, 4, 3, c, 256);
  ell((float)x - 3, GROUND - 11, 2, 1, hi, 256);
  int w = (int)(A.t / 200) % 3;
  for (int i = -1; i <= 1; i += 2) v2_line(x + i * 6, GROUND - 22 - w, x + i * 8, GROUND - 30 - w, 1, C(0x9ACD6A));
}

static void food(float x, float y, bool snack, int bites) {
  if (bites >= 3) return;
  float k = 1 - (float)bites * .3f;
  if (!snack) { /* an apple */
    ell(x, y, 9 * k, 8 * k, C(0xE8433A), 256);
    ell(x - 3 * k, y - 3 * k, 2.5f * k, 2 * k, C(0xFF9A8A), 256);
    v2_line((int)x, (int)(y - 8 * k), (int)(x + 2), (int)(y - 12 * k), 2, C(0x6B4226));
    ell(x + 5, y - 11 * k, 4 * k, 2 * k, C(0x5BC85B), 256);
  } else { /* a cake */
    gfx_fill((int)(x - 9 * k), (int)(y - 4 * k), (int)(18 * k), (int)(10 * k), C(0xF6D7A7));
    gfx_fill((int)(x - 9 * k), (int)(y - 7 * k), (int)(18 * k), (int)(4 * k), C(0xFFFFFF));
    gfx_fill((int)(x - 9 * k), (int)(y + 1), (int)(18 * k), 2, C(0xFF8FB1));
    ell(x, y - 10 * k, 3 * k, 3 * k, C(0xE8433A), 256);
  }
}

static void bubble_text(int cx, int y, const char *s, const sti_palette_t *p) {
  int w = gfx_text_width(&np_font_small, s) + 16;
  if (w > SCREEN_W - 8) w = SCREEN_W - 8;
  int x = NP_CLAMP(cx - w / 2, 4, SCREEN_W - 4 - w);
  gfx_rrect(x, y, w, 18, 9, RGB(0, 0, 0), 215);
  gfx_rrect_outline(x, y, w, 18, 9, 1, p->line, 256);
  gfx_text_center(&np_font_small, x + w / 2, y + 13, s, p->text, 256);
}

/* ------------------------------------------------------------------ icons */
enum { IC_FOOD, IC_PLAY, IC_WASH, IC_MOON, IC_SUN, IC_HEAL, IC_SCOLD, IC_STATE, IC_SHOP, IC_GEAR, IC_HEART, IC_BOLT };
static void arrow(float cx, float cy, int dir, float r, color_t c) { /* dir: 0 up, 1 right, 2 down, 3 left */
  static const float dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
  float ux = dx[dir], uy = dy[dir], vx = -uy, vy = ux;
  tri(cx + ux * r, cy + uy * r, cx + vx * r * .8f, cy + vy * r * .8f, cx - vx * r * .8f, cy - vy * r * .8f, c, 256);
  float sx = cx - ux * r * .9f, sy = cy - uy * r * .9f, w = r * .32f;
  tri(sx + vx * w, sy + vy * w, sx - vx * w, sy - vy * w, cx + vx * w, cy + vy * w, c, 256);
  tri(sx - vx * w, sy - vy * w, cx - vx * w, cy - vy * w, cx + vx * w, cy + vy * w, c, 256);
}
static void icon(int id, float cx, float cy, float r, color_t c, color_t bg) {
  int x = (int)cx, y = (int)cy;
  switch (id) {
    case IC_FOOD:
      ell(cx, cy + r * .15f, r * .82f, r * .76f, c, 256);
      gfx_fill(x, (int)(cy - r * .95f), 2, (int)(r * .45f) + 1, c);
      ell(cx + r * .4f, cy - r * .78f, r * .32f, r * .16f, c, 256);
      break;
    case IC_PLAY:
      gfx_rrect((int)(cx - r), (int)(cy - r * .55f), (int)(2 * r), (int)(r * 1.15f), (int)(r * .5f), c, 256);
      gfx_fill((int)(cx - r * .7f), y - 1, (int)(r * .62f), 2, bg);
      gfx_fill((int)(cx - r * .4f), (int)(cy - r * .3f), 2, (int)(r * .62f), bg);
      gfx_circle((int)(cx + r * .38f), (int)(cy - r * .12f), (int)(r * .14f) + 1, bg, 256);
      gfx_circle((int)(cx + r * .66f), (int)(cy + r * .16f), (int)(r * .14f) + 1, bg, 256);
      break;
    case IC_WASH:
      ell(cx, cy + r * .3f, r * .62f, r * .62f, c, 256);
      tri(cx - r * .6f, cy + r * .18f, cx + r * .6f, cy + r * .18f, cx, cy - r, c, 256);
      ell(cx - r * .22f, cy + r * .3f, r * .14f, r * .22f, bg, 200);
      break;
    case IC_MOON:
      ell(cx, cy, r * .82f, r * .82f, c, 256);
      ell(cx + r * .42f, cy - r * .3f, r * .7f, r * .7f, bg, 256);
      break;
    case IC_SUN:
      ell(cx, cy, r * .45f, r * .45f, c, 256);
      for (int k = 0; k < 8; k++) {
        float a = (float)k * .785f;
        v2_line((int)(cx + cosf(a) * r * .65f), (int)(cy + sinf(a) * r * .65f), (int)(cx + cosf(a) * r * .95f),
                (int)(cy + sinf(a) * r * .95f), 1, c);
      }
      break;
    case IC_HEAL:
      gfx_rrect((int)(cx - r * .27f), (int)(cy - r * .85f), (int)(r * .54f) + 1, (int)(r * 1.7f), 1, c, 256);
      gfx_rrect((int)(cx - r * .85f), (int)(cy - r * .27f), (int)(r * 1.7f), (int)(r * .54f) + 1, 1, c, 256);
      break;
    case IC_SCOLD:
      gfx_rrect((int)(cx - r * .2f), (int)(cy - r * .95f), (int)(r * .4f) + 1, (int)(r * 1.2f), 1, c, 256);
      gfx_circle(x, (int)(cy + r * .68f), (int)(r * .22f) + 1, c, 256);
      break;
    case IC_STATE:
      for (int k = 0; k < 3; k++) {
        int h = (int)(r * (.7f + .45f * (float)((k * 2 + 1) % 3)));
        gfx_fill((int)(cx - r * .85f + (float)k * r * .62f), (int)(cy + r * .85f) - h, (int)(r * .42f) + 1, h, c);
      }
      gfx_fill((int)(cx - r), (int)(cy + r * .85f), (int)(2 * r), 1, c);
      break;
    case IC_SHOP: /* a trolley */
      v2_line((int)(cx - r), (int)(cy - r * .8f), (int)(cx - r * .62f), (int)(cy - r * .8f), 2, c);
      tri(cx - r * .7f, cy - r * .5f, cx + r, cy - r * .5f, cx + r * .7f, cy + r * .35f, c, 256);
      tri(cx - r * .7f, cy - r * .5f, cx + r * .7f, cy + r * .35f, cx - r * .45f, cy + r * .35f, c, 256);
      v2_line((int)(cx - r * .62f), (int)(cy - r * .8f), (int)(cx - r * .4f), (int)(cy + r * .45f), 2, c);
      gfx_circle((int)(cx - r * .3f), (int)(cy + r * .8f), (int)(r * .17f) + 1, c, 256);
      gfx_circle((int)(cx + r * .55f), (int)(cy + r * .8f), (int)(r * .17f) + 1, c, 256);
      break;
    case IC_GEAR:
      for (int k = 0; k < 8; k++) {
        float a = (float)k * .785f;
        ell(cx + cosf(a) * r * .72f, cy + sinf(a) * r * .72f, r * .2f + .5f, r * .2f + .5f, c, 256);
      }
      ell(cx, cy, r * .62f, r * .62f, c, 256);
      ell(cx, cy, r * .26f, r * .26f, bg, 256);
      break;
    case IC_HEART: heart(x, (int)(cy - r * .35f), (int)(r * .75f), c); break;
    case IC_BOLT:
      tri(cx + r * .3f, cy - r, cx - r * .55f, cy + r * .15f, cx + r * .05f, cy + r * .15f, c, 256);
      tri(cx - r * .3f, cy + r, cx + r * .55f, cy - r * .15f, cx - r * .05f, cy - r * .15f, c, 256);
      break;
    default: break;
  }
}

/* ------------------------------------------------------------------ main scene */
enum { B_EAT, B_PLAY, B_WASH, B_SLEEP, B_HEAL, B_SCOLD, B_STATE, B_SHOP, B_OPTIONS, N_BUTTONS };
static const char *button_name(int b) {
  static const char *const n[N_BUTTONS] = {"Manger", "Jouer", "Laver",    "Dormir", "Soigner",
                                           "Gronder", "Etat", "Boutique", "Options"};
  if (b == B_SLEEP && P.asleep) return "Reveiller";
  return n[b];
}
static int button_icon(int b) {
  static const uint8_t ic[N_BUTTONS] = {IC_FOOD, IC_PLAY, IC_WASH, IC_MOON, IC_HEAL, IC_SCOLD, IC_STATE, IC_SHOP, IC_GEAR};
  return b == B_SLEEP && P.asleep ? IC_SUN : ic[b];
}
/* a red dot on what it needs */
static bool button_needed(int b) {
  if (P.stage == ST_EGG || P.stage == ST_DEAD) return false;
  switch (b) {
    case B_EAT: return P.stat[S_HUNGER] < 25;
    case B_PLAY: return P.stat[S_HAPPY] < 25 && !P.asleep && !P.sick;
    case B_WASH: return P.poops >= 2 || P.stat[S_HYGIENE] < 25;
    case B_SLEEP: return P.stat[S_ENERGY] < 15 && !P.asleep;
    case B_HEAL: return P.sick;
    case B_SCOLD: return P.caprice;
    default: return false;
  }
}

static const uint8_t stat_icon[N_STATS] = {IC_FOOD, IC_HEART, IC_BOLT, IC_WASH, IC_HEAL};
static const uint32_t stat_color[N_STATS] = {0xFFA04A, 0xFF6AA0, 0xFFD83A, 0x5AD0FF, 0x6AE07A};

typedef struct {
  const char *title;
  const char *const *items;
  int n, sel;
} popup_t;
static popup_t *g_popup;
static const char *g_hint;      /* the keys, in place of the buttons (games, Boutique...) */
static void (*g_overlay)(void); /* a game's drawing, over the room */

/* ---- the Boutique: what the coins buy (the theme and the colours are free) */
enum { IT_HEAD, IT_FACE, IT_NECK, IT_DECOR, IT_FURN, N_KINDS };
static const char *const kind_name[N_KINDS] = {"Chapeaux", "Visage", "Cou", "Decors", "Meubles"};
/* (the first 14 are in the order of the first Boutique: the saves keep their bits) */
static const struct {
  uint8_t kind, value;
  uint16_t price;
} shop[] = {
    {IT_HEAD, HD_BOW, 10},       {IT_HEAD, HD_FLOWER, 15},   {IT_NECK, NK_SCARF, 25},     {IT_FACE, FC_GLASSES, 40},
    {IT_HEAD, HD_HAT, 60},       {IT_HEAD, HD_CROWN, 120},   {IT_FURN, FU_BALL, 10},      {IT_FURN, FU_PLANT, 15},
    {IT_FURN, FU_BASKET, 30},    {IT_FURN, FU_LAMP, 40},     {IT_DECOR, DC_GARDEN, 30},   {IT_DECOR, DC_BEACH, 50},
    {IT_DECOR, DC_CAVE, 70},     {IT_DECOR, DC_SPACE, 100},  {IT_HEAD, HD_CAP, 20},       {IT_HEAD, HD_BEANIE, 30},
    {IT_HEAD, HD_BAND, 35},      {IT_HEAD, HD_PIRATE, 70},   {IT_HEAD, HD_WIZARD, 80},    {IT_HEAD, HD_HALO, 150},
    {IT_FACE, FC_MUSTACHE, 30},  {IT_FACE, FC_SUN, 45},      {IT_FACE, FC_MASK, 50},      {IT_FACE, FC_MONOCLE, 55},
    {IT_FACE, FC_HEARTS, 60},    {IT_NECK, NK_BOWTIE, 20},   {IT_NECK, NK_BANDANA, 25},   {IT_NECK, NK_PEARLS, 60},
    {IT_NECK, NK_MEDAL, 75},     {IT_NECK, NK_CAPE, 90},     {IT_DECOR, DC_FOREST, 40},   {IT_DECOR, DC_SNOW, 60},
    {IT_DECOR, DC_OCEAN, 80},    {IT_DECOR, DC_VOLCANO, 110}, {IT_FURN, FU_PLUSH, 25},    {IT_FURN, FU_GUITAR, 50},
    {IT_FURN, FU_TREE, 60},      {IT_FURN, FU_AQUARIUM, 70}, {IT_FURN, FU_TROPHY, 100},
};
#define N_SHOP ((int)(sizeof shop / sizeof shop[0]))
static int shop_index(int kind, int value) {
  for (int i = 0; i < N_SHOP; i++)
    if (shop[i].kind == kind && shop[i].value == value) return i;
  return -1;
}
/* "Aucun" and the Chambre are always there */
static bool owns(int kind, int value) {
  int i = shop_index(kind, value);
  return i < 0 || (P.owned >> i) & 1;
}
static uint8_t *worn(int kind) {
  switch (kind) {
    case IT_HEAD: return &P.head;
    case IT_FACE: return &P.face;
    case IT_NECK: return &P.neck;
    case IT_DECOR: return &P.decor;
    default: return &P.furn;
  }
}
static int kind_count(int kind) {
  static const uint8_t n[N_KINDS] = {N_HEAD, N_FACE, N_NECK, N_DECORS, N_FURN};
  return n[kind];
}
static const char *value_name(int kind, int v) {
  switch (kind) {
    case IT_HEAD: return head_name[v % N_HEAD];
    case IT_FACE: return face_name[v % N_FACE];
    case IT_NECK: return neck_name[v % N_NECK];
    case IT_DECOR: return decor_name[v % N_DECORS];
    default: return furn_name[v % N_FURN];
  }
}
static const char *item_name(int i) { return value_name(shop[i].kind, shop[i].value); }
/* one item on sale each day (40 % off) */
static int deal_item(void) {
  int32_t w = wall_minutes();
  uint32_t day = w >= 0 ? (uint32_t)w / 1440u : (uint32_t)P.generation * 7u + P.age / 1440u;
  return (int)((day * 17u + 5u) % (uint32_t)N_SHOP);
}
static int price_of(int i) { return i == deal_item() ? shop[i].price * 6 / 10 : shop[i].price; }

typedef struct {
  int kind, sel, top, n;
  int list[16];
} shop_t;
static shop_t *g_shop;
static void shop_fill(shop_t *sh) {
  sh->n = 0;
  for (int i = 0; i < N_SHOP; i++)
    if (shop[i].kind == sh->kind && sh->n < 16) sh->list[sh->n++] = i;
  sh->sel = NP_CLAMP(sh->sel, 0, sh->n - 1);
}

static void coin(int x, int y, int r) {
  gfx_circle(x, y, r, C(0xC8901A), 256);
  gfx_circle(x, y, r - 1, C(0xFFD23A), 256);
  gfx_circle(x, y, r - 3 > 1 ? r - 3 : 1, C(0xF0B428), 256);
  gfx_fill(x - r / 3, y - r / 2, 2, 2, C(0xFFF4C0));
}

/* Personnaliser */
enum { CU_THEME, CU_COLOR, CU_MONO, CU_STYLE, CU_HEAD, CU_FACE, CU_NECK, CU_DECOR, CU_FURN, N_CUSTOM };
typedef struct {
  int row;
  int rows[N_CUSTOM], n;
} custom_t;
static custom_t *g_custom;
static void custom_rows(custom_t *c) {
  c->n = 0;
  for (int r = 0; r < N_CUSTOM; r++)
    if (r != CU_STYLE || (P.species == SP_DRAGON && P.stage != ST_EGG)) c->rows[c->n++] = r;
}
static const char *custom_label(int r) {
  static const char *const l[N_CUSTOM] = {"Theme", "Couleur", "Noir et blanc", "Style", "Tete",
                                          "Visage", "Cou",     "Decor",         "Meuble"};
  return l[r];
}
static const char *custom_value(int r) {
  switch (r) {
    case CU_THEME: return theme_name[P.theme & 1];
    case CU_COLOR: return pal()->name;
    case CU_MONO: return P.mono ? "Oui" : "Non";
    case CU_STYLE: return dstyle_name[P.style % N_DSTYLES];
    case CU_HEAD: return head_name[P.head % N_HEAD];
    case CU_FACE: return face_name[P.face % N_FACE];
    case CU_NECK: return neck_name[P.neck % N_NECK];
    case CU_DECOR: return decor_name[P.decor % N_DECORS];
    default: return furn_name[P.furn % N_FURN];
  }
}

/* the games' menu */
static const char *const game_name[N_GAMES] = {"Gauche/droite", "Attrape-fruits", "Saut",     "Memoire",
                                               "Gobelets",      "Chifoumi",       "Reflexe", "Plus ou moins"};
typedef struct {
  int sel;
} games_t;
static games_t *g_games;
static void cup(float x, float y, float s, color_t c);
static void hand(int kind, float cx, float cy, float r);
static void game_icon(int g, float cx, float cy, float r, color_t c, color_t bg) {
  switch (g) {
    case G_SIDE: arrow(cx - r * .5f, cy, 3, r * .5f, c), arrow(cx + r * .5f, cy, 1, r * .5f, c); break;
    case G_CATCH: icon(IC_FOOD, cx, cy, r, c, bg); break;
    case G_JUMP:
      arrow(cx, cy - r * .3f, 0, r * .6f, c);
      tri(cx - r, cy + r, cx + r, cy + r, cx, cy + r * .45f, c, 256);
      break;
    case G_SIMON:
      gfx_circle((int)cx, (int)(cy - r * .6f), (int)(r * .32f) + 1, C(0x5CD45A), 256);
      gfx_circle((int)(cx + r * .6f), (int)cy, (int)(r * .32f) + 1, C(0xF0504A), 256);
      gfx_circle((int)cx, (int)(cy + r * .6f), (int)(r * .32f) + 1, C(0x3A8AF0), 256);
      gfx_circle((int)(cx - r * .6f), (int)cy, (int)(r * .32f) + 1, C(0xFFD23A), 256);
      break;
    case G_CUPS: cup(cx, cy + r * .8f, r / 14.f, c); break;
    case G_RPS: hand(2, cx, cy, r); break;
    case G_REFLEX: icon(IC_BOLT, cx, cy, r, c, bg); break;
    default: gfx_text_center(&np_font_body, (int)cx, (int)cy + 6, "?", c, 256); break;
  }
}

/* the gauges, small, over the room; the coins */
static void hud(const sti_palette_t *p, bool stats) {
  int y = ROOM_Y + 4;
  if (gfx_y0 >= y + 18 || gfx_y1 <= y) return;
  if (stats) {
    gfx_rrect(5, y, 5 * 44 + 6, 18, 9, RGB(0, 0, 0), 150);
    for (int i = 0; i < N_STATS; i++) {
      int x0 = 10 + i * 44;
      float v = P.stat[i];
      bool low = v < 25 && P.stage != ST_EGG && P.stage != ST_DEAD;
      color_t c = low && (A.t / 400) % 2 ? RGB(255, 80, 70) : C(stat_color[i]);
      icon(stat_icon[i], (float)x0 + 6, (float)y + 9, 5.5f, c, RGB(0, 0, 0));
      gfx_rrect(x0 + 14, y + 6, 26, 6, 3, RGB(255, 255, 255), 50);
      int f = (int)(24.f * v / 100.f + .5f);
      if (f > 0) gfx_rrect(x0 + 15, y + 7, f, 4, 2, c, 256);
    }
  }
  char n[8];
  v2_put_uint(n, (uint32_t)P.coins);
  int w = gfx_text_width(&np_font_small, n) + 26, x = SCREEN_W - 6 - w;
  gfx_rrect(x, y, w, 18, 9, RGB(0, 0, 0), 170);
  coin(x + 9, y + 9, 6);
  gfx_text(&np_font_small, x + 18, y + 14, n, C(0xFFD23A), 256);
}

/* the row of buttons (or the keys of what is open) */
static void toolbar(const sti_palette_t *p) {
  if (gfx_y1 <= ROOM_B) return;
  gfx_fill(0, ROOM_B, SCREEN_W, 1, p->line);
  if (g_hint || g_shop || g_custom || g_games) {
    const char *h = g_hint ? g_hint
                    : g_shop ? "< > rayon    OK acheter / porter    Back retour"
                    : g_custom ? "Haut/Bas choisir    < > changer    OK retour"
                               : "Fleches choisir    OK jouer    Back retour";
    gfx_text_center(&np_font_small, SCREEN_W / 2, ROOM_B + 20, h, p->dim, 256);
    return;
  }
  for (int b = 0; b < N_BUTTONS; b++) {
    int x = 4 + b * 35, y = ROOM_B + 4, w = 32, h = 28;
    bool sel = b == A.sel;
    color_t bg = sel ? p->acc : p->panel;
    gfx_rrect(x, y, w, h, 9, bg, 256);
    if (sel) gfx_rrect_outline(x - 1, y - 1, w + 2, h + 2, 10, 1, p->text, 256);
    icon(button_icon(b), (float)x + 16, (float)y + 14, 9, sel ? p->dark : p->text, bg);
    if (button_needed(b) && (A.t / 400) % 2) gfx_circle(x + w - 4, y + 4, 3, RGB(255, 70, 60), 256);
  }
}

static void room_scene(void *ctx) {
  (void)ctx;
  const sti_palette_t *p = sti_palette();
  bool night = P.asleep && P.stage != ST_DEAD;
  v2_background();
  REAL = P.theme == 1;
  decor(night, p);
  furniture(night);
  for (int i = 0; i < P.poops && P.stage != ST_DEAD; i++) poop(30 + i * 26);
  int look = A.game_look ? A.game_look : A.dir;
  draw_pet(A.x, GROUND - A.lift, look);
  /* the night: everything dimmed, the pet included */
  if (night) gfx_fill_alpha(0, ROOM_Y, SCREEN_W, ROOM_B - ROOM_Y, RGB(0, 0, 20), 120);
  uint32_t fa = fx_age();
  float hx = A.x, hy = (float)GROUND - A.lift - 70 * stage_scale();
  if (A.fx == FX_EAT || A.fx == FX_SNACK) food(A.x + (float)A.dir * 30, GROUND - 22, A.fx == FX_SNACK, (int)(fa / 600));
  if (A.fx == FX_LOVE || A.fx == FX_HATCH || A.fx == FX_EVOLVE)
    for (int i = 0; i < 3; i++) {
      int up = (int)(fa / 25) % 40;
      heart((int)hx - 30 + i * 30, (int)hy - 10 - up - i * 6, 5, RGB(255, 90, 140));
    }
  if (A.fx == FX_EVOLVE || A.fx == FX_HATCH)
    for (int i = 0; i < 10; i++) {
      float a = (float)i * .628f + (float)fa / 300.f, r = 20 + (float)fa / 30.f;
      gfx_circle((int)(hx + cosf(a) * r), (int)(hy + 30 + sinf(a) * r * .6f), 2, C(0xFFE07A), 230);
    }
  if (A.fx == FX_WASH)
    for (int i = 0; i < 9; i++) {
      int bx = (int)hx - 40 + (i * 37) % 80, by = (int)hy + 60 - (int)((fa / 12 + (uint32_t)i * 23) % 80);
      gfx_rrect_outline(bx, by, 9, 9, 4, 1, C(0x9FE4FF), 256);
    }
  if (A.fx == FX_HEAL) {
    gfx_rrect((int)hx + 24, (int)hy - 6, 22, 22, 6, C(0xFFFFFF), 256);
    gfx_fill((int)hx + 33, (int)hy - 2, 4, 14, RGB(230, 60, 60));
    gfx_fill((int)hx + 28, (int)hy + 3, 14, 4, RGB(230, 60, 60));
  }
  if (A.fx == FX_SCOLD || A.fx == FX_NO) {
    int s = (int)(fa / 120) % 2;
    gfx_text(&np_font_title, (int)hx + 26 + s, (int)hy + 4, A.fx == FX_SCOLD ? "!!" : "?", RGB(240, 80, 70), 256);
  }
  if (P.asleep && P.stage != ST_DEAD)
    for (int i = 0; i < 3; i++) {
      int k = (int)((A.t / 30 + (uint32_t)i * 33) % 100);
      gfx_text(&np_font_body, (int)hx + 26 + k / 4 + i * 4, (int)hy + 20 - k / 2, "z", p->text, 256 - k * 2);
    }
  if (P.sick && !P.asleep && A.fx != FX_HEAL && P.stage != ST_DEAD) { /* the green of nausea */
    gfx_circle((int)hx + 30, (int)hy, 7, C(0x8BD46A), 200);
    gfx_text_center(&np_font_small, (int)hx + 30, (int)hy + 5, "+", RGB(0, 0, 0), 256);
  }
  if (P.caprice && !P.asleep && A.fx == FX_NONE && (A.t / 400) % 2)
    gfx_text(&np_font_title, (int)hx + 24, (int)hy, "!", RGB(255, 200, 60), 256);
  if (g_overlay) g_overlay();

  /* header, gauges, coins */
  char right[24];
  v2_put(right, P.stage == ST_EGG ? "Oeuf" : P.name);
  v2_header("Tamagotchi", needs_care() && (A.t / 500) % 2 ? "(!)" : right);
  bool panel = g_shop || g_custom || g_games;
  if (!g_games) hud(p, !panel && !g_overlay);
  /* a message (on the right when a list is open on the left) */
  {
    int my = ROOM_Y + 26, mx = panel ? 252 : SCREEN_W / 2;
    if (A.msg[0] && (int32_t)(A.msg_until - A.t) > 0 && gfx_y1 > my && gfx_y0 < my + 20 && !panel)
      bubble_text(mx, my, A.msg, p);
  }
  if (A.coin_gain && A.t - A.coin_t0 < 1600 && P.stage != ST_DEAD) {
    int k = (int)(A.t - A.coin_t0) / 40, cx = (int)hx + 28, cy = (int)hy - 6 - k;
    char n[8] = "+";
    v2_put_uint(n + 1, (uint32_t)A.coin_gain);
    coin(cx, cy, 6);
    gfx_text(&np_font_body, cx + 9, cy + 5, n, C(0xFFD23A), 256 - k * 5);
  }
  /* the Boutique: a department, its items, the one selected tried on */
  if (g_shop) {
    shop_t *sh = g_shop;
    int x = 5, y = ROOM_Y + 4, w = 180, h = ROOM_B - ROOM_Y - 8;
    if (gfx_y0 < y + h && gfx_y1 > y) {
      gfx_rrect(x, y, w, h, 10, RGB(0, 0, 0), 215);
      gfx_rrect_outline(x, y, w, h, 10, 1, p->line, 256);
      gfx_text_center(&np_font_body, x + w / 2, y + 17, kind_name[sh->kind], p->text, 256);
      arrow((float)x + 12, (float)y + 12, 3, 5, p->acc), arrow((float)(x + w) - 12, (float)y + 12, 1, 5, p->acc);
      for (int k = 0; k < N_KINDS; k++) gfx_circle(x + w / 2 - 16 + k * 8, y + 26, 2, k == sh->kind ? p->acc : p->line, 256);
      int deal = deal_item();
      for (int i = 0; i < 6 && sh->top + i < sh->n; i++) {
        int it = sh->list[sh->top + i], ry = y + 33 + i * 19;
        bool sel = sh->top + i == sh->sel, have = (P.owned >> it) & 1;
        if (sel) gfx_rrect(x + 4, ry, w - 8, 18, 7, p->acc, 256);
        color_t fg = sel ? p->dark : p->text;
        gfx_text(&np_font_small, x + 10, ry + 13, item_name(it), fg, 256);
        if (have) {
          bool on = *worn(shop[it].kind) == shop[it].value && !sel;
          gfx_text_right(&np_font_small, x + w - 10, ry + 13, on ? "Porte" : "A toi", fg, 200);
        } else {
          char pr[8];
          v2_put_uint(pr, (uint32_t)price_of(it));
          color_t pc = it == deal ? C(0xFFD23A) : P.coins >= price_of(it) ? fg : RGB(240, 80, 70);
          if (it == deal && sel) pc = p->dark;
          gfx_text_right(&np_font_small, x + w - 20, ry + 13, pr, pc, 256);
          coin(x + w - 12, ry + 9, 5);
          if (it == deal) gfx_text_right(&np_font_small, x + w - 26 - gfx_text_width(&np_font_small, pr), ry + 13, "-40%", pc, 256);
        }
      }
      if (sh->top > 0) arrow((float)(x + w / 2), (float)y + 31, 0, 3, p->dim);
      if (sh->top + 6 < sh->n) arrow((float)(x + w / 2), (float)y + 148, 2, 3, p->dim);
      if (sh->n) {
        int it = sh->list[sh->sel];
        bool have = (P.owned >> it) & 1;
        const char *l = have ? "OK : porter ou retirer" : it == deal ? "Promo du jour !" : "OK : acheter";
        bool msg = A.msg[0] && (int32_t)(A.msg_until - A.t) > 0;
        if (msg) l = A.msg;
        gfx_text_center(&np_font_small, x + w / 2, y + h - 8, l, msg || (it == deal && !have) ? C(0xFFD23A) : p->dim, 256);
      }
    }
  }
  /* Personnaliser: the settings on the left of the room */
  if (g_custom) {
    custom_t *c = g_custom;
    int x = 5, y = ROOM_Y + 4, w = 196, h = ROOM_B - ROOM_Y - 8;
    if (gfx_y0 < y + h && gfx_y1 > y) {
      gfx_rrect(x, y, w, h, 10, RGB(0, 0, 0), 215);
      gfx_rrect_outline(x, y, w, h, 10, 1, p->line, 256);
      int rh = NP_MIN(19, (h - 6) / c->n);
      for (int i = 0; i < c->n; i++) {
        int r = c->rows[i], ry = y + 3 + i * rh;
        bool sel = i == c->row;
        if (sel) gfx_rrect(x + 3, ry, w - 6, rh - 1, 7, p->acc, 256);
        color_t fg = sel ? p->dark : p->text;
        gfx_text(&np_font_small, x + 9, ry + 13, custom_label(r), sel ? fg : p->dim, 256);
        int vx = x + w - 9;
        if (sel) arrow((float)vx - 2, (float)ry + 9, 1, 4, fg), vx -= 9;
        gfx_text_right(&np_font_small, vx, ry + 13, custom_value(r), fg, 256);
        if (sel) arrow((float)(vx - gfx_text_width(&np_font_small, custom_value(r))) - 7, (float)ry + 9, 3, 4, fg);
      }
    }
  }
  /* the games: two columns of cards */
  if (g_games) {
    if (gfx_y0 < ROOM_B && gfx_y1 > ROOM_Y) gfx_fill_alpha(0, ROOM_Y, SCREEN_W, ROOM_B - ROOM_Y, RGB(0, 0, 0), 150);
    for (int g = 0; g < N_GAMES; g++) {
      int x = 6 + (g % 2) * 156, y = ROOM_Y + 5 + (g / 2) * 43, w = 152, h = 40;
      if (y >= gfx_y1 || y + h <= gfx_y0) continue;
      bool sel = g == g_games->sel;
      gfx_rrect(x, y, w, h, 10, sel ? p->acc : RGB(0, 0, 0), sel ? 256 : 225);
      if (!sel) gfx_rrect_outline(x, y, w, h, 10, 1, p->line, 256);
      color_t fg = sel ? p->dark : p->text, cbg = sel ? p->dark : p->panel;
      gfx_circle(x + 20, y + 20, 15, cbg, 256);
      game_icon(g, (float)x + 20, (float)y + 20, 9, sel ? p->acc : p->text, cbg);
      gfx_text(&np_font_small, x + 41, y + 17, game_name[g], fg, 256);
      char l[24];
      v2_put_uint(v2_put(l, "Record : "), (uint32_t)P.best[g]);
      gfx_text(&np_font_small, x + 41, y + 32, l, sel ? p->dark : p->dim, 220);
    }
  }
  /* the name of the selected button, above it */
  if (!panel && !g_hint && !g_popup && gfx_y0 < ROOM_B && gfx_y1 > ROOM_B - 20) {
    const char *n = button_name(A.sel);
    int w = gfx_text_width(&np_font_small, n) + 16, cx = 4 + A.sel * 35 + 16;
    int x = NP_CLAMP(cx - w / 2, 4, SCREEN_W - 4 - w);
    gfx_rrect(x, ROOM_B - 19, w, 16, 8, p->acc, 240);
    gfx_text_center(&np_font_small, x + w / 2, ROOM_B - 7, n, p->dark, 256);
    tri((float)cx - 4, ROOM_B - 4, (float)cx + 4, ROOM_B - 4, (float)cx, ROOM_B, p->acc, 240);
  }
  toolbar(p);
  /* a popup menu */
  if (g_popup) {
    popup_t *m = g_popup;
    int h = 30 + m->n * 24, w = 200, x = (SCREEN_W - w) / 2, y = ROOM_Y + (ROOM_B - ROOM_Y - h) / 2;
    if (y < gfx_y1 && y + h > gfx_y0) {
      gfx_rrect(x, y, w, h, 12, RGB(0, 0, 0), 240);
      gfx_rrect_outline(x, y, w, h, 12, 1, p->acc, 256);
      gfx_text_center(&np_font_small, SCREEN_W / 2, y + 17, m->title, p->dim, 256);
      for (int i = 0; i < m->n; i++) {
        int iy = y + 24 + i * 24;
        bool sel = i == m->sel;
        if (sel) gfx_rrect(x + 8, iy, w - 16, 20, 8, p->acc, 256);
        gfx_text_center(&np_font_body, SCREEN_W / 2, iy + 15, m->items[i], sel ? p->dark : p->text, 256);
      }
    }
  }
}

/* ------------------------------------------------------------------ the clock of the app */
static uint32_t g_last;
static int g_save_min;

/* advances the animations and the pet's life to now */
static void tick(void) {
  uint32_t now = np_millis(), dt = now - g_last;
  if (dt > 500) dt = 500;
  g_last = now;
  A.t += dt;
  if (P.stage == ST_EGG) {
    P.egg_ms += dt;
    if (P.egg_ms >= EGG_MS) {
      P.stage = ST_BABY;
      P.age = 0;
      strcpy(P.name, default_name[P.species]);
      P.last_ms = now;
      effect(FX_HATCH);
      earn(10);
      char l[44];
      v2_put(v2_put(l, "C'est un "), P.species == SP_AXOLOTL ? "axolotl !" : P.species == SP_DRAGON ? "dragon !" : "renard !");
      say(l, 4000);
      save();
    }
  }
  while (now - P.last_ms >= 60000u) {
    P.last_ms += 60000u;
    live_minute(true);
    if (++g_save_min >= 5) g_save_min = 0, save();
    if (P.stage == ST_DEAD) save();
  }
  if (A.fx != FX_NONE && fx_age() > (A.fx == FX_EAT || A.fx == FX_SNACK ? 1900u : 1600u)) A.fx = FX_NONE;
  /* it walks around when nothing happens */
  if (P.stage != ST_EGG && P.stage != ST_DEAD && !P.asleep && A.fx == FX_NONE && !A.game_look && !A.freeze) {
    float sp = (P.sick ? .02f : .05f) * (float)dt;
    if (fabsf(A.tx - A.x) <= sp) {
      A.x = A.tx;
      if (rnd_n(1000) < (int)dt) A.tx = (float)(70 + rnd_n(180));
    } else {
      A.dir = A.tx > A.x ? 1 : -1;
      A.x += (float)A.dir * sp;
    }
  }
}

static void frame(void) { ui_frame(room_scene, 0); }

/* waits a few frames (the effects play) */
static void play_for(uint32_t ms) {
  uint32_t end = np_millis() + ms;
  while ((int32_t)(end - np_millis()) > 0) {
    tick();
    frame();
    np_sleep(10);
  }
}
/* an animation of ms: g_k goes from 0 to 1, body runs each frame */
static float g_k;
#define ANIM(ms, body)                                       \
  do {                                                       \
    uint32_t t0_ = A.t, ms_ = (ms);                          \
    for (;;) {                                               \
      tick();                                                \
      g_k = minf(1.f, (float)(A.t - t0_) / (float)ms_);      \
      body;                                                  \
      frame();                                               \
      np_sleep(10);                                          \
      if (g_k >= 1) break;                                   \
    }                                                        \
  } while (0)

static int popup(const char *title, const char *const *items, int n) {
  popup_t m = {title, items, n, 0};
  g_popup = &m;
  v2_keys_t k;
  v2_keys_init(&k);
  int r = -1;
  for (;;) {
    uint64_t p = v2_poll(&k);
    if (v2_is_home(p)) { r = -2; break; }
    if (v2_is_back(p)) break;
    if (p & V2_KB(eadk_key_up)) m.sel = (m.sel + n - 1) % n;
    if (p & V2_KB(eadk_key_down)) m.sel = (m.sel + 1) % n;
    if (v2_is_ok(p)) { r = m.sel; break; }
    tick();
    frame();
    np_sleep(10);
  }
  g_popup = 0;
  return r;
}

/* ------------------------------------------------------------------ games */
/* one step of a game: the keys pressed, the time gone by; *quit: -1 Back, -2 Home */
static uint64_t game_poll(v2_keys_t *k, int *quit, float *dt) {
  uint64_t p = v2_poll(k);
  if (v2_is_home(p)) *quit = -2;
  else if (v2_is_back(p)) *quit = -1;
  uint32_t before = A.t;
  tick();
  *dt = (float)(A.t - before);
  return p;
}
static void game_show(void) {
  frame();
  np_sleep(10);
}
static int arrow_of(uint64_t p) {
  if (p & V2_KB(eadk_key_up)) return 0;
  if (p & V2_KB(eadk_key_right)) return 1;
  if (p & V2_KB(eadk_key_down)) return 2;
  if (p & V2_KB(eadk_key_left)) return 3;
  return -1;
}
static void game_begin(float x, int dir, const char *hint) {
  A.x = A.tx = x;
  A.dir = dir;
  A.freeze = true;
  A.lift = 0;
  A.msg[0] = 0;
  g_hint = hint;
}
static int game_end(int r) {
  A.freeze = false;
  A.lift = 0;
  A.game_look = 0;
  g_overlay = 0;
  g_hint = 0;
  return r;
}
static void score_bubble(const char *label, int v, const char *suffix) {
  if (gfx_y0 >= ROOM_Y + 24 || gfx_y1 <= ROOM_Y + 4) return;
  char l[32], *o = v2_put(l, label);
  o = v2_put_uint(o, (uint32_t)v);
  if (suffix) v2_put(o, suffix);
  bubble_text(SCREEN_W / 2, ROOM_Y + 4, l, sti_palette());
}

/* Gauche ou droite: five rounds, it turns its head; guess the side first. */
static int game_side(v2_keys_t *k) {
  int wins = 0;
  game_begin(SCREEN_W / 2, 1, "< ou > : ou va-t-il regarder ?");
  for (int round = 0; round < 5; round++) {
    char l[44], *o = v2_put(l, "Manche ");
    o = v2_put_uint(o, (uint32_t)round + 1);
    o = v2_put(o, "/5 : gauche ou droite ?  ");
    v2_put_uint(o, (uint32_t)wins);
    say(l, 60000);
    A.game_look = 0;
    uint64_t p = 0;
    v2_keys_init(k);
    int quit = 0;
    float dt;
    for (;;) {
      p = game_poll(k, &quit, &dt);
      if (quit) return game_end(quit);
      if (p & (V2_KB(eadk_key_left) | V2_KB(eadk_key_right))) break;
      game_show();
    }
    int guess = (p & V2_KB(eadk_key_left)) ? -1 : 1, look = rnd_n(2) ? 1 : -1;
    A.game_look = look;
    const char *side = look < 0 ? "Il regarde a gauche : " : "Il regarde a droite : ";
    if (guess == look) wins++, effect(FX_LOVE), say2(side, "gagne !", 1100);
    else effect(FX_NO), say2(side, "rate...", 1100);
    play_for(1100);
  }
  return game_end(wins);
}

/* Attrape-fruits: 20 s, the fruits fall, the pet catches them (arrows held). */
typedef struct {
  float fx[4], fy[4], fv[4];
  int score;
  uint32_t left;
} catch_t;
static catch_t *g_catch;
static void catch_draw(void) {
  catch_t *c = g_catch;
  for (int i = 0; i < 4; i++)
    if (c->fy[i] > ROOM_Y + 26) food(c->fx[i], c->fy[i], i == 3, 0);
  char l[32], *o = v2_put(l, "Fruits : ");
  o = v2_put_uint(o, (uint32_t)c->score);
  o = v2_put(o, "   Temps : ");
  v2_put_uint(o, c->left / 1000);
  if (gfx_y0 < ROOM_Y + 24 && gfx_y1 > ROOM_Y) bubble_text(SCREEN_W / 2, ROOM_Y + 4, l, sti_palette());
}
static int game_catch(v2_keys_t *k) {
  catch_t c;
  memset(&c, 0, sizeof c);
  for (int i = 0; i < 4; i++)
    c.fx[i] = (float)(30 + rnd_n(260)), c.fy[i] = (float)(ROOM_Y - rnd_n(120)), c.fv[i] = .05f + (float)rnd_n(40) / 1000.f;
  g_catch = &c;
  game_begin(SCREEN_W / 2, 1, "< > (maintenus) : attrape les fruits");
  g_overlay = catch_draw;
  uint32_t end = np_millis() + 20000;
  v2_keys_init(k);
  int quit = 0;
  while ((int32_t)(end - np_millis()) > 0) {
    float dt;
    game_poll(k, &quit, &dt);
    if (quit) break;
    if (k->held & V2_KB(eadk_key_left)) A.x -= .2f * dt, A.dir = -1;
    if (k->held & V2_KB(eadk_key_right)) A.x += .2f * dt, A.dir = 1;
    A.x = NP_CLAMP(A.x, 44.f, (float)SCREEN_W - 50);
    A.tx = A.x;
    float catch_y = (float)GROUND - 60 * stage_scale();
    for (int i = 0; i < 4; i++) {
      c.fy[i] += c.fv[i] * dt;
      if (c.fy[i] > catch_y - 10 && c.fy[i] < catch_y + 12 && fabsf(c.fx[i] - A.x) < 26) {
        c.score++;
        effect(FX_LOVE);
      } else if (c.fy[i] <= GROUND - 4) {
        continue;
      }
      c.fx[i] = (float)(30 + rnd_n(260)), c.fy[i] = (float)(ROOM_Y - rnd_n(60));
      c.fv[i] = .05f + (float)rnd_n(50) / 1000.f + (float)c.score * .003f;
    }
    c.left = end - np_millis();
    game_show();
  }
  g_catch = 0;
  return game_end(quit ? quit : c.score);
}

/* Saut: obstacles come, OK (or Up) jumps; 25 to win. */
typedef struct {
  float ox[3];
  uint8_t kind[3];
  int passed;
} jump_t;
static jump_t *g_jump;
static int obstacle_h(int kind) { return kind == 0 ? 15 : kind == 1 ? 20 : 24; }
static void obstacle(float x, int kind) {
  float g = GROUND;
  switch (kind) {
    case 0: /* a rock */
      blob(x, g - 7, 12, 8, 0x8A8A9A);
      blob(x - 3, g - 10, 4, 3, 0xB8B8C8);
      break;
    case 1: /* a crate */
      gfx_fill((int)x - 11, (int)g - 21, 22, 21, C(0x5A3A20));
      gfx_fill((int)x - 9, (int)g - 19, 18, 17, C(0xC08A50));
      v2_line((int)x - 9, (int)g - 19, (int)x + 8, (int)g - 3, 2, C(0x8A5A30));
      break;
    default: /* a thorny bush */
      for (int i = -1; i <= 1; i++) wedge(x + (float)i * 7 - 6, g, x + (float)i * 7 + 6, g, x + (float)i * 7, g - 24 + (float)(i * i) * 6, 0x3EA85A);
      gfx_circle((int)x - 4, (int)g - 10, 2, C(0xFF4F6A), 256), gfx_circle((int)x + 5, (int)g - 14, 2, C(0xFF4F6A), 256);
      break;
  }
}
static void jump_draw(void) {
  for (int i = 0; i < 3; i++)
    if (g_jump->ox[i] < SCREEN_W + 20) obstacle(g_jump->ox[i], g_jump->kind[i]);
  score_bubble("Sauts : ", g_jump->passed, " / 25");
}
static int game_jump(v2_keys_t *k) {
  jump_t j;
  memset(&j, 0, sizeof j);
  for (int i = 0; i < 3; i++) j.ox[i] = (float)(360 + i * 170 + rnd_n(60)), j.kind[i] = (uint8_t)rnd_n(3);
  g_jump = &j;
  game_begin(70, 1, "OK ou Haut : sauter");
  g_overlay = jump_draw;
  v2_keys_init(k);
  float vy = 0, w = 10 + 16 * stage_scale();
  int quit = 0;
  bool hit = false;
  while (j.passed < 25 && !hit) {
    float dt;
    uint64_t p = game_poll(k, &quit, &dt);
    if (quit) break;
    if ((v2_is_ok(p) || (p & V2_KB(eadk_key_up))) && A.lift <= 0) vy = .45f;
    A.lift += vy * dt;
    vy -= .0019f * dt;
    if (A.lift <= 0) A.lift = 0, vy = 0;
    float speed = minf(.13f + (float)j.passed * .006f, .3f);
    for (int i = 0; i < 3; i++) {
      j.ox[i] -= speed * dt;
      if (fabsf(j.ox[i] - A.x) < w && A.lift < (float)obstacle_h(j.kind[i]) - 3) hit = true;
      if (j.ox[i] < -24) {
        float far = 0;
        for (int q = 0; q < 3; q++) far = maxf(far, j.ox[q]);
        j.ox[i] = maxf(far + 120 + (float)rnd_n(150), SCREEN_W + 30);
        j.kind[i] = (uint8_t)rnd_n(3);
        j.passed++;
        if (j.passed % 5 == 0) effect(FX_LOVE);
      }
    }
    game_show();
  }
  if (hit) {
    effect(FX_NO), say("Aie ! Il s'est cogne", 1200);
    A.lift = 0;
    play_for(1000);
  }
  g_jump = 0;
  return game_end(quit ? quit : j.passed);
}

/* Memoire: the pads light up in order, repeat them with the arrows; one more each round. */
typedef struct {
  uint8_t seq[16];
  int lit;
  uint32_t lit_until;
} simon_t;
static simon_t *g_simon;
static const uint32_t simon_col[4] = {0x5CD45A, 0xF0504A, 0x3A8AF0, 0xFFD23A};
static void simon_draw(void) {
  static const float ox[4] = {0, 1, 0, -1}, oy[4] = {-1, 0, 1, 0};
  float cx = 96, cy = 116;
  if (gfx_y0 > (int)cy + 60 || gfx_y1 < (int)cy - 60) return;
  gfx_circle((int)cx, (int)cy, 56, RGB(0, 0, 0), 120);
  for (int d = 0; d < 4; d++) {
    bool on = g_simon->lit == d;
    float x = cx + ox[d] * 33, y = cy + oy[d] * 33;
    if (on) gfx_circle((int)x, (int)y, 23, C(lighter(simon_col[d], 120)), 100);
    gfx_circle((int)x, (int)y, 17, C(on ? lighter(simon_col[d], 70) : gfx_lerp888(simon_col[d], 0, 110)), 256);
    arrow(x, y, d, 7, on ? RGB(255, 255, 255) : C(gfx_lerp888(simon_col[d], 0, 190)));
  }
}
static int game_simon(v2_keys_t *k) {
  simon_t s;
  memset(&s, 0, sizeof s);
  s.lit = -1;
  g_simon = &s;
  game_begin(236, -1, "Fleches : repete la suite");
  g_overlay = simon_draw;
  int len = 1, quit = 0;
  s.seq[0] = (uint8_t)rnd_n(4);
  for (;;) {
    char l[32];
    v2_put_uint(v2_put(l, "Regarde bien... "), (uint32_t)len);
    say(l, 60000);
    play_for(600);
    uint32_t on = (uint32_t)NP_MAX(260, 560 - len * 25);
    for (int i = 0; i < len; i++) {
      s.lit = s.seq[i];
      play_for(on);
      s.lit = -1;
      play_for(170);
    }
    say("A toi !", 60000);
    v2_keys_init(k);
    int idx = 0;
    bool fail = false;
    while (idx < len && !fail) {
      float dt;
      uint64_t p = game_poll(k, &quit, &dt);
      if (quit) break;
      int d = arrow_of(p);
      if (d >= 0) {
        s.lit = d, s.lit_until = A.t + 230;
        if (d == s.seq[idx]) idx++;
        else fail = true;
      }
      if (s.lit >= 0 && (int32_t)(A.t - s.lit_until) > 0) s.lit = -1;
      game_show();
    }
    if (quit) break;
    if (fail) {
      effect(FX_NO), say("Rate ! Ce n'etait pas la bonne", 1500);
      play_for(1300);
      break;
    }
    effect(FX_LOVE), say("Bravo !", 900);
    play_for(700);
    s.lit = -1;
    if (len == 16) {
      len++;
      break;
    }
    s.seq[len++] = (uint8_t)rnd_n(4);
  }
  g_simon = 0;
  return game_end(quit ? quit : len - 1);
}

/* Gobelets: a sweet under a cup, the cups mix; find it. Five rounds, faster each time. */
typedef struct {
  float x[3], y[3], lift[3];
  int ball, cursor;
  bool show, choosing;
} cups_t;
static cups_t *g_cups;
static const float cup_slot[3] = {64, 130, 196};
static void cup(float x, float y, float s, color_t c) { /* y: its bottom */
  tri(x - 15 * s, y, x + 15 * s, y, x + 10 * s, y - 30 * s, c, 256);
  tri(x - 15 * s, y, x + 10 * s, y - 30 * s, x - 10 * s, y - 30 * s, c, 256);
  gfx_fill_alpha((int)(x - 13 * s), (int)(y - 20 * s), (int)(26 * s), (int)(4 * s) + 1, RGB(255, 255, 255), 200);
  ell(x, y - 30 * s, 10 * s, 3 * s, RGB(0, 0, 0), 90);
}
static void candy(float x, float y) {
  tri(x - 6, y, x - 12, y - 5, x - 12, y + 5, C(0xFF8FC0), 256);
  tri(x + 6, y, x + 12, y - 5, x + 12, y + 5, C(0xFF8FC0), 256);
  ell(x, y, 7, 6, C(0xFF4F8A), 256);
  ell(x - 2, y - 2, 2, 1.5f, C(0xFFFFFF), 256);
}
static void cups_draw(void) {
  cups_t *c = g_cups;
  if (c->show) candy(c->x[c->ball], GROUND - 7);
  for (int i = 0; i < 3; i++) {
    ell(c->x[i], GROUND + 1, 16, 3, RGB(0, 0, 0), 90);
    cup(c->x[i], GROUND - c->lift[i] + c->y[i], 1.15f, C(0xE0453A));
  }
  if (c->choosing) {
    float bob = sinf((float)A.t / 160.f) * 3;
    arrow(cup_slot[c->cursor], GROUND - 50 + bob, 2, 8, sti_palette()->text);
  }
}
static int game_cups(v2_keys_t *k) {
  cups_t c;
  memset(&c, 0, sizeof c);
  g_cups = &c;
  game_begin(270, -1, "< > : choisir le gobelet    OK : soulever");
  g_overlay = cups_draw;
  int slot[3], wins = 0, quit = 0;
  for (int round = 0; round < 5 && !quit; round++) {
    for (int i = 0; i < 3; i++) slot[i] = i, c.x[i] = cup_slot[i], c.y[i] = 0, c.lift[i] = 0;
    c.ball = rnd_n(3), c.show = true, c.choosing = false;
    char l[32];
    v2_put(v2_put_uint(v2_put(l, "Manche "), (uint32_t)round + 1), "/5 : regarde bien");
    say(l, 60000);
    play_for(400);
    ANIM(350, c.lift[c.ball] = 28 * g_k);
    play_for(600);
    ANIM(350, c.lift[c.ball] = 28 * (1 - g_k));
    c.show = false;
    say("Ca bouge !", 60000);
    int swaps = 4 + round * 2;
    uint32_t dur = (uint32_t)(520 - round * 75);
    for (int s = 0; s < swaps; s++) {
      int a = rnd_n(3), b = (a + 1 + rnd_n(2)) % 3;
      float xa = c.x[a], xb = c.x[b];
      ANIM(dur, (c.x[a] = xa + (xb - xa) * g_k, c.x[b] = xb + (xa - xb) * g_k, c.y[a] = -sinf(g_k * 3.1416f) * 12,
                 c.y[b] = sinf(g_k * 3.1416f) * 3));
      c.x[a] = xb, c.x[b] = xa, c.y[a] = c.y[b] = 0;
      int t = slot[a];
      slot[a] = slot[b], slot[b] = t;
    }
    say("Ou est le bonbon ?", 60000);
    c.cursor = 1, c.choosing = true;
    v2_keys_init(k);
    for (;;) {
      float dt;
      uint64_t p = game_poll(k, &quit, &dt);
      if (quit) break;
      if (p & V2_KB(eadk_key_left)) c.cursor = (c.cursor + 2) % 3;
      if (p & V2_KB(eadk_key_right)) c.cursor = (c.cursor + 1) % 3;
      A.game_look = c.cursor == 2 ? 0 : -1;
      if (v2_is_ok(p)) break;
      game_show();
    }
    c.choosing = false;
    A.game_look = 0;
    if (quit) break;
    int picked = 0;
    for (int i = 0; i < 3; i++)
      if (slot[i] == c.cursor) picked = i;
    c.show = true;
    ANIM(300, (c.lift[picked] = 28 * g_k, c.lift[c.ball] = 28 * g_k));
    if (picked == c.ball) wins++, effect(FX_LOVE), say("Trouve !", 1000);
    else effect(FX_NO), say("Rate, il etait la", 1000);
    play_for(1000);
  }
  g_cups = 0;
  return game_end(quit ? quit : wins);
}

/* Chifoumi: pierre, feuille, ciseaux against it, five rounds. */
typedef struct {
  int sel, mine, its, phase;
} rps_t;
static rps_t *g_rps;
static const char *const rps_name[3] = {"Pierre", "Feuille", "Ciseaux"};
static void hand(int kind, float cx, float cy, float r) {
  switch (kind) {
    case 0:
      ell(cx, cy, r, r * .85f, C(0x5A5A66), 256);
      ell(cx, cy, r * .9f, r * .75f, C(0x9A9AA8), 256);
      ell(cx - r * .3f, cy - r * .3f, r * .25f, r * .18f, C(0xC8C8D4), 256);
      break;
    case 1:
      gfx_rrect((int)(cx - r * .75f), (int)(cy - r), (int)(r * 1.5f), (int)(r * 2), 2, C(0x5A5A66), 256);
      gfx_rrect((int)(cx - r * .75f) + 1, (int)(cy - r) + 1, (int)(r * 1.5f) - 2, (int)(r * 2) - 2, 2, C(0xFFFFFF), 256);
      for (int i = 0; i < 4; i++) gfx_fill((int)(cx - r * .5f), (int)(cy - r * .6f + (float)i * r * .4f), (int)r, 1, C(0x9AB8E0));
      break;
    default:
      tri(cx - r * .25f, cy + r * .2f, cx + r * .05f, cy + r * .2f, cx - r * .55f, cy - r, C(0xB8C0D0), 256);
      tri(cx + r * .25f, cy + r * .2f, cx - r * .05f, cy + r * .2f, cx + r * .55f, cy - r, C(0xD8DEE8), 256);
      gfx_circle((int)(cx - r * .35f), (int)(cy + r * .55f), (int)(r * .3f) + 1, C(0xE0453A), 256);
      gfx_circle((int)(cx + r * .35f), (int)(cy + r * .55f), (int)(r * .3f) + 1, C(0xE0453A), 256);
      gfx_circle((int)(cx - r * .35f), (int)(cy + r * .55f), (int)(r * .14f) + 1, C(0xFFFFFF), 256);
      gfx_circle((int)(cx + r * .35f), (int)(cy + r * .55f), (int)(r * .14f) + 1, C(0xFFFFFF), 256);
      break;
  }
}
static void rps_draw(void) {
  rps_t *g = g_rps;
  const sti_palette_t *p = sti_palette();
  if (g->phase == 0) {
    for (int i = 0; i < 3; i++) {
      int x = 60 + i * 54, y = ROOM_B - 40;
      bool sel = i == g->sel;
      gfx_circle(x, y, 22, sel ? p->acc : RGB(0, 0, 0), sel ? 256 : 180);
      hand(i, (float)x, (float)y, 13);
      if (sel) gfx_text_center(&np_font_small, x, ROOM_B - 6, rps_name[i], p->text, 256);
    }
  } else {
    gfx_circle(80, 112, 30, RGB(0, 0, 0), 150);
    hand(g->mine, 80, 112, 20);
    gfx_text_center(&np_font_small, 80, 160, "Toi", p->text, 256);
    gfx_circle((int)A.x, ROOM_Y + 52, 24, RGB(255, 255, 255), 230);
    hand(g->its, A.x, ROOM_Y + 52, 15);
  }
}
static int game_rps(v2_keys_t *k) {
  rps_t g;
  memset(&g, 0, sizeof g);
  g.sel = 1;
  g_rps = &g;
  game_begin(236, -1, "< > : choisir    OK : jouer");
  g_overlay = rps_draw;
  int wins = 0, lost = 0, quit = 0;
  for (int round = 0; round < 5 && !quit; round++) {
    char l[40], *o = v2_put_uint(v2_put(l, "Manche "), (uint32_t)round + 1);
    o = v2_put(o, "/5   ");
    o = v2_put_uint(o, (uint32_t)wins);
    o = v2_put(o, " - ");
    v2_put_uint(o, (uint32_t)lost);
    say(l, 60000);
    g.phase = 0;
    v2_keys_init(k);
    for (;;) {
      float dt;
      uint64_t p = game_poll(k, &quit, &dt);
      if (quit) break;
      if (p & V2_KB(eadk_key_left)) g.sel = (g.sel + 2) % 3;
      if (p & V2_KB(eadk_key_right)) g.sel = (g.sel + 1) % 3;
      if (v2_is_ok(p)) break;
      game_show();
    }
    if (quit) break;
    g.mine = g.sel, g.its = rnd_n(3), g.phase = 1;
    int d = (g.mine - g.its + 3) % 3;
    if (d == 1) wins++, effect(FX_NO), say("Gagne !", 1300);
    else if (d == 2) lost++, effect(FX_LOVE), say("Perdu : il est ravi", 1300);
    else say("Egalite", 1300);
    play_for(1400);
  }
  g_rps = 0;
  return game_end(quit ? quit : wins);
}

/* Reflexe: when it shows an arrow, press it, fast. Ten rounds, less and less time. */
typedef struct {
  int dir, round, ok;
  bool show;
} reflex_t;
static reflex_t *g_reflex;
static void reflex_draw(void) {
  reflex_t *r = g_reflex;
  const sti_palette_t *p = sti_palette();
  int x = SCREEN_W / 2, y = ROOM_Y + 56;
  gfx_rrect(x - 26, y - 26, 52, 52, 12, RGB(255, 255, 255), 235);
  gfx_rrect_outline(x - 26, y - 26, 52, 52, 12, 2, p->acc, 256);
  if (r->show) arrow((float)x, (float)y, r->dir, 18, C(simon_col[r->dir]));
  else gfx_text_center(&np_font_title, x, y + 8, "...", RGB(120, 120, 140), 256);
  for (int i = 0; i < 10; i++) gfx_circle(SCREEN_W / 2 - 45 + i * 10, ROOM_B - 10, 3, i < r->round ? p->acc : p->line, 256);
  score_bubble("Reussis : ", r->ok, " / 10");
}
static int game_reflex(v2_keys_t *k) {
  reflex_t r;
  memset(&r, 0, sizeof r);
  g_reflex = &r;
  game_begin(SCREEN_W / 2, 1, "Appuie sur la fleche qu'il montre");
  g_overlay = reflex_draw;
  int quit = 0;
  for (r.round = 0; r.round < 10 && !quit; r.round++) {
    r.show = false;
    v2_keys_init(k);
    uint32_t t0 = A.t, wait = (uint32_t)(700 + rnd_n(1500));
    bool early = false;
    while (A.t - t0 < wait) {
      float dt;
      uint64_t p = game_poll(k, &quit, &dt);
      if (quit) break;
      if (arrow_of(p) >= 0) {
        early = true;
        break;
      }
      game_show();
    }
    if (quit) break;
    if (early) {
      effect(FX_NO), say("Trop tot !", 900);
      play_for(800);
      continue;
    }
    r.dir = rnd_n(4), r.show = true;
    t0 = A.t;
    uint32_t window = (uint32_t)(1300 - r.round * 70);
    int got = -1;
    while (A.t - t0 < window) {
      float dt;
      uint64_t p = game_poll(k, &quit, &dt);
      if (quit) break;
      if ((got = arrow_of(p)) >= 0) break;
      game_show();
    }
    if (quit) break;
    if (got == r.dir) r.ok++, effect(FX_LOVE), say("Bien !", 700);
    else if (got >= 0) effect(FX_NO), say("Mauvaise fleche", 900);
    else effect(FX_NO), say("Trop lent !", 900);
    r.show = false;
    play_for(700);
  }
  g_reflex = 0;
  return game_end(quit ? quit : r.ok);
}

/* Plus ou moins: it thinks of a number from 1 to 50; seven tries. */
typedef struct {
  int guess, lo, hi, tries;
} guess_t;
static guess_t *g_guess;
static void guess_draw(void) {
  guess_t *g = g_guess;
  const sti_palette_t *p = sti_palette();
  int x = 16, y = ROOM_Y + 50, w = 150, h = 120;
  if (gfx_y0 >= y + h || gfx_y1 <= y) return;
  gfx_rrect(x, y, w, h, 12, RGB(0, 0, 0), 210);
  gfx_rrect_outline(x, y, w, h, 12, 1, p->line, 256);
  gfx_text_center(&np_font_small, x + w / 2, y + 16, "Il pense a un nombre", p->dim, 256);
  char n[8];
  v2_put_uint(n, (uint32_t)g->guess);
  gfx_text_scaled(&np_font_title, x + w / 2 - gfx_text_width(&np_font_title, n), y + 70, n, p->text, 2);
  arrow((float)(x + w / 2), (float)y + 28, 0, 5, p->acc), arrow((float)(x + w / 2), (float)y + 84, 2, 5, p->acc);
  char l[24], *o = v2_put_uint(l, (uint32_t)g->lo);
  o = v2_put(o, " a ");
  v2_put_uint(o, (uint32_t)g->hi);
  gfx_text_center(&np_font_small, x + w / 2, y + 102, l, p->dim, 256);
  for (int i = 0; i < 7; i++) gfx_circle(x + w / 2 - 30 + i * 10, y + 112, 3, i < 7 - g->tries ? p->acc : p->line, 256);
}
static int game_guess(v2_keys_t *k) {
  guess_t g = {25, 1, 50, 0};
  g_guess = &g;
  game_begin(240, -1, "Haut/Bas +1 -1   < > -5 +5   OK : proposer");
  g_overlay = guess_draw;
  int secret = 1 + rnd_n(50), quit = 0, score = 0;
  say("Devine mon nombre !", 2000);
  v2_keys_init(k);
  for (;;) {
    float dt;
    uint64_t p = game_poll(k, &quit, &dt);
    if (quit) break;
    if (p & V2_KB(eadk_key_up)) g.guess++;
    if (p & V2_KB(eadk_key_down)) g.guess--;
    if (p & V2_KB(eadk_key_right)) g.guess += 5;
    if (p & V2_KB(eadk_key_left)) g.guess -= 5;
    g.guess = NP_CLAMP(g.guess, g.lo, g.hi);
    if (v2_is_ok(p)) {
      g.tries++;
      if (g.guess == secret) {
        score = 8 - g.tries;
        effect(FX_LOVE), say("Trouve !", 1500);
        play_for(1300);
        break;
      }
      if (g.guess < secret) g.lo = g.guess + 1, say("Plus grand !", 1500);
      else g.hi = g.guess - 1, say("Plus petit !", 1500);
      effect(FX_NO);
      g.guess = NP_CLAMP(g.guess, g.lo, g.hi);
      if (g.tries >= 7) {
        char l[32];
        v2_put_uint(v2_put(l, "Perdu, c'etait "), (uint32_t)secret);
        say(l, 2000);
        play_for(1800);
        break;
      }
    }
    game_show();
  }
  g_guess = 0;
  return game_end(quit ? quit : score);
}

/* ------------------------------------------------------------------ pages */
static int g_last_game;
static int page_games(void) {
  games_t g = {g_last_game};
  g_games = &g;
  v2_keys_t k;
  v2_keys_init(&k);
  int r = -1;
  for (;;) {
    uint64_t p = v2_poll(&k);
    if (v2_is_home(p)) { r = -2; break; }
    if (v2_is_back(p)) break;
    if (p & (V2_KB(eadk_key_left) | V2_KB(eadk_key_right))) g.sel ^= 1;
    if (p & V2_KB(eadk_key_up)) g.sel = (g.sel + N_GAMES - 2) % N_GAMES;
    if (p & V2_KB(eadk_key_down)) g.sel = (g.sel + 2) % N_GAMES;
    if (v2_is_ok(p)) { r = g_last_game = g.sel; break; }
    tick();
    frame();
    np_sleep(10);
  }
  g_games = 0;
  return r;
}

typedef struct {
  char lines[11][44];
  int n;
} state_t;
static void state_scene(void *ctx) {
  state_t *s = ctx;
  const sti_palette_t *p = sti_palette();
  v2_background();
  v2_header("Etat", P.stage == ST_EGG ? "?" : species_name[P.species]);
  for (int i = 0; i < s->n; i++) {
    int y = 46 + i * 14;
    if (y - 12 >= gfx_y1 || y + 4 <= gfx_y0) continue;
    gfx_text(&np_font_small, 14, y, s->lines[i], i == 0 ? p->text : p->dim, 256);
  }
  for (int i = 0; i < N_STATS; i++) {
    int x = 14 + (i % 3) * 100, y = 200 + (i / 3) * 20;
    if (y - 8 >= gfx_y1 || y + 10 <= gfx_y0) continue;
    icon(stat_icon[i], (float)x + 6, (float)y, 6, C(stat_color[i]), p->bg);
    gfx_text(&np_font_small, x + 16, y + 4, stat_name[i], p->dim, 256);
    gfx_rrect(x + 62, y - 3, 30, 6, 3, p->panel, 256);
    int f = (int)(28.f * P.stat[i] / 100.f + .5f);
    if (f > 0) gfx_rrect(x + 63, y - 2, f, 4, 2, C(stat_color[i]), 256);
  }
}
static int page_state(void) {
  state_t s;
  memset(&s, 0, sizeof s);
  char *o;
  o = v2_put(s.lines[s.n++], P.stage == ST_EGG ? "Un oeuf mysterieux" : P.name);
  if (P.stage != ST_EGG) {
    o = v2_put(v2_put(s.lines[s.n++], "Espece : "), species_name[P.species]);
    if (P.species == SP_DRAGON) v2_put(v2_put(o, " "), dstyle_name[P.style % N_DSTYLES]);
  }
  o = v2_put(v2_put(s.lines[s.n++], "Stade : "), stage_name[P.stage]);
  if (majestic()) v2_put(o, " (majestueux)");
  o = v2_put(s.lines[s.n++], "Age : ");
  o = v2_put_uint(o, P.age / 1440);
  o = v2_put(o, " j ");
  o = v2_put_uint(o, P.age / 60 % 24);
  o = v2_put(o, " h ");
  o = v2_put_uint(o, P.age % 60);
  v2_put(o, " min");
  v2_put(v2_put_uint(v2_put(s.lines[s.n++], "Poids : "), (uint32_t)P.weight), " g");
  v2_put(v2_put_uint(v2_put(s.lines[s.n++], "Discipline : "), (uint32_t)(P.discipline + .5f)), " %");
  v2_put_uint(v2_put(s.lines[s.n++], "Generation : "), (uint32_t)P.generation);
  v2_put_uint(v2_put(s.lines[s.n++], "Soins oublies : "), (uint32_t)P.mistakes);
  v2_put_uint(v2_put(s.lines[s.n++], "Pieces : "), (uint32_t)P.coins);
  {
    int owned = 0;
    for (int i = 0; i < N_SHOP; i++) owned += (int)((P.owned >> i) & 1);
    o = v2_put_uint(v2_put(s.lines[s.n++], "Objets : "), (uint32_t)owned);
    v2_put_uint(v2_put(o, " / "), (uint32_t)N_SHOP);
  }
  v2_put(v2_put(s.lines[s.n++], "Sante : "),
         P.sick ? "malade" : P.stage == ST_DEAD ? "-" : P.stat[S_HEALTH] > 60 ? "en forme" : "fragile");
  v2_keys_t k;
  v2_keys_init(&k);
  ui_frame(state_scene, &s);
  for (;;) {
    uint64_t p = v2_wait_press(&k);
    if (v2_is_home(p)) return -2;
    if (v2_is_back(p) || v2_is_ok(p)) return -1;
  }
}

typedef struct {
  v2_edit_t ed;
} rename_t;
static void rename_scene(void *ctx) {
  rename_t *r = ctx;
  const sti_palette_t *p = sti_palette();
  v2_background();
  v2_header("Renommer", species_name[P.species]);
  if (gfx_y0 < 80 && gfx_y1 > 50) gfx_text(&np_font_small, 14, 64, "Nouveau nom (OK pour valider) :", p->dim, 256);
  if (gfx_y0 < 102 && gfx_y1 > 74) v2_edit_draw(&r->ed, 14, 76, SCREEN_W - 28, true);
}
static int page_rename(void) {
  rename_t r;
  v2_edit_init(&r.ed, 12, true);
  strcpy(r.ed.text, P.name);
  r.ed.len = (int)strlen(P.name);
  v2_keys_t k;
  v2_keys_init(&k);
  bool dirty = true;
  for (;;) {
    if (dirty) ui_frame(rename_scene, &r), dirty = false;
    uint64_t p = v2_wait_press(&k);
    if (v2_is_home(p)) return -2;
    if (v2_is_back(p)) return -1;
    if (v2_is_ok(p)) {
      if (r.ed.len > 0) {
        strncpy(P.name, r.ed.text, 12);
        P.name[12] = 0;
        save();
      }
      return -1;
    }
    if (v2_edit_feed(&r.ed, p, k.held)) dirty = true;
  }
}

/* the next value of a kind that is owned */
static uint8_t next_owned(int kind, int v, int d) {
  int n = kind_count(kind);
  do v = (v + d + n) % n;
  while (!owns(kind, v));
  return (uint8_t)v;
}

/* Personnaliser: theme, colour, black and white, style, what it wears, decor, furniture; the room behind */
static int page_custom(void) {
  custom_t c;
  memset(&c, 0, sizeof c);
  custom_rows(&c);
  g_custom = &c;
  A.freeze = true;
  float x0 = A.x;
  A.x = A.tx = 256;
  A.dir = -1;
  v2_keys_t k;
  v2_keys_init(&k);
  int r = -1;
  for (;;) {
    uint64_t p = v2_poll(&k);
    if (v2_is_home(p)) { r = -2; break; }
    if (v2_is_back(p) || v2_is_ok(p)) break;
    if (p & V2_KB(eadk_key_up)) c.row = (c.row + c.n - 1) % c.n;
    if (p & V2_KB(eadk_key_down)) c.row = (c.row + 1) % c.n;
    int d = (p & V2_KB(eadk_key_left)) ? -1 : (p & V2_KB(eadk_key_right)) ? 1 : 0;
    if (d) {
      switch (c.rows[c.row]) {
        case CU_THEME: P.theme ^= 1; break;
        case CU_COLOR: P.color = (uint8_t)((P.color + d + N_COLORS) % N_COLORS); break;
        case CU_MONO: P.mono ^= 1; break;
        case CU_STYLE: P.style = (uint8_t)((P.style + d + N_DSTYLES) % N_DSTYLES); break;
        /* only what was bought in the Boutique */
        case CU_HEAD: P.head = next_owned(IT_HEAD, P.head, d); break;
        case CU_FACE: P.face = next_owned(IT_FACE, P.face, d); break;
        case CU_NECK: P.neck = next_owned(IT_NECK, P.neck, d); break;
        case CU_DECOR: P.decor = next_owned(IT_DECOR, P.decor, d); break;
        default: P.furn = next_owned(IT_FURN, P.furn, d); break;
      }
    }
    tick();
    frame();
    np_sleep(10);
  }
  g_custom = 0;
  A.freeze = false;
  A.x = A.tx = x0;
  save();
  return r;
}

/* the Boutique: a department at a time (< >), OK buys or wears; the selected item is tried on */
static int page_shop(void) {
  shop_t sh;
  memset(&sh, 0, sizeof sh);
  shop_fill(&sh);
  g_shop = &sh;
  A.freeze = true;
  float x0 = A.x;
  A.x = A.tx = 252;
  A.dir = -1;
  uint8_t keep[N_KINDS];
  for (int i = 0; i < N_KINDS; i++) keep[i] = *worn(i);
  v2_keys_t k;
  v2_keys_init(&k);
  int r = -1;
  say("Gagne des pieces en le soignant", 2500);
  for (;;) {
    uint64_t p = v2_poll(&k);
    if (v2_is_home(p)) { r = -2; break; }
    if (v2_is_back(p)) break;
    int d = (p & V2_KB(eadk_key_left)) ? -1 : (p & V2_KB(eadk_key_right)) ? 1 : 0;
    if (d) {
      sh.kind = (sh.kind + d + N_KINDS) % N_KINDS, sh.sel = sh.top = 0;
      shop_fill(&sh);
    }
    if (p & V2_KB(eadk_key_up)) sh.sel = (sh.sel + sh.n - 1) % sh.n;
    if (p & V2_KB(eadk_key_down)) sh.sel = (sh.sel + 1) % sh.n;
    if (sh.sel < sh.top) sh.top = sh.sel;
    if (sh.sel >= sh.top + 6) sh.top = sh.sel - 5;
    int it = sh.list[sh.sel], kd = shop[it].kind;
    if (v2_is_ok(p)) {
      int pr = price_of(it);
      if ((P.owned >> it) & 1) {
        keep[kd] = keep[kd] == shop[it].value ? 0 : shop[it].value; /* wear it, or take it off */
        say(keep[kd] ? "Equipe !" : "Retire", 1200);
      } else if (P.coins >= pr) {
        P.coins -= pr;
        P.owned |= (uint64_t)1 << it;
        keep[kd] = shop[it].value;
        effect(FX_LOVE);
        say2(item_name(it), " : achete !", 2000);
        save();
      } else {
        char l[44], *o = v2_put(l, "Il manque ");
        o = v2_put_uint(o, (uint32_t)(pr - P.coins));
        v2_put(o, " pieces");
        effect(FX_NO), say(l, 1800);
      }
    }
    /* what it wears, with the selected item tried on */
    for (int i = 0; i < N_KINDS; i++) *worn(i) = keep[i];
    *worn(kd) = shop[it].value;
    tick();
    frame();
    np_sleep(10);
  }
  for (int i = 0; i < N_KINDS; i++) *worn(i) = keep[i];
  g_shop = 0;
  A.freeze = false;
  A.x = A.tx = x0;
  save();
  return r;
}

/* ------------------------------------------------------------------ actions */
static bool can_act(int b) {
  if (b == B_STATE || b == B_OPTIONS || b == B_SHOP) return true;
  if (P.stage == ST_EGG) {
    say("Patience, l'oeuf va eclore...", 2000);
    return false;
  }
  if (P.asleep && b != B_SLEEP) {
    say2(P.name, " dort... Zzz", 1800);
    return false;
  }
  return true;
}

/* a game played: coins, joy, a record */
static void game_reward(int g, int score) {
  static const uint8_t mult[N_GAMES] = {3, 1, 1, 2, 3, 3, 2, 2}, goal[N_GAMES] = {5, 10, 15, 6, 5, 4, 8, 5};
  int coins = score * mult[g] + (score >= goal[g] ? 5 : 0);
  P.stat[S_HAPPY] += 8 + (float)NP_MIN(score * 4, 30);
  if (g == G_CATCH) P.stat[S_HUNGER] += (float)score;
  P.stat[S_ENERGY] -= 8;
  if (P.weight > 1) P.weight -= 1;
  char l[44], *o = v2_put(l, "Score : ");
  o = v2_put_uint(o, (uint32_t)score);
  if (score > P.best[g]) {
    P.best[g] = score;
    coins += 5;
    v2_put(o, "  Nouveau record !");
  } else {
    o = v2_put_uint(v2_put(o, "  (record "), (uint32_t)P.best[g]);
    v2_put(o, ")");
  }
  earn(coins);
  effect(FX_LOVE);
  A.coin_t0 = A.t; /* (the coins float after the game) */
  say(l, 2800);
}

/* -2: Home pressed */
static int act(int b, v2_keys_t *k) {
  if (P.stage == ST_DEAD) {
    if (b == B_STATE) return page_state();
    new_egg(P.generation + 1);
    A.x = A.tx = SCREEN_W / 2;
    say("Un nouvel oeuf !", 2500);
    save();
    return -1;
  }
  if (!can_act(b)) return -1;
  switch (b) {
    case B_EAT: {
      static const char *const items[] = {"Repas", "Friandise"};
      int c = popup("Manger", items, 2);
      if (c < 0) return c;
      if (P.stat[S_HUNGER] >= 98 && c == 0) {
        effect(FX_NO), say("Il n'a plus faim", 1600);
        break;
      }
      A.tx = A.x;
      if (c == 0) P.stat[S_HUNGER] += 35, P.weight += 1, effect(FX_EAT), earn(P.stat[S_HUNGER] < 70 ? 2 : 1);
      else P.stat[S_HUNGER] += 8, P.stat[S_HAPPY] += 15, P.weight += 2, P.snacks++, effect(FX_SNACK), earn(P.snacks <= 2);
      if (P.weight > 99) P.weight = 99;
      if (c == 1 && P.snacks >= 4) say("Trop de friandises...", 1800);
      break;
    }
    case B_PLAY: {
      if (P.sick) {
        effect(FX_NO), say("Il est malade, soigne-le", 1800);
        break;
      }
      if (P.stat[S_ENERGY] < 10) {
        effect(FX_NO), say("Trop fatigue pour jouer", 1800);
        break;
      }
      int g = page_games();
      if (g < 0) return g;
      float x0 = A.x;
      int score;
      switch (g) {
        case G_SIDE: score = game_side(k); break;
        case G_CATCH: score = game_catch(k); break;
        case G_JUMP: score = game_jump(k); break;
        case G_SIMON: score = game_simon(k); break;
        case G_CUPS: score = game_cups(k); break;
        case G_RPS: score = game_rps(k); break;
        case G_REFLEX: score = game_reflex(k); break;
        default: score = game_guess(k); break;
      }
      A.x = A.tx = NP_CLAMP(x0, 70.f, 250.f);
      if (score == -2) return -2;
      if (score < 0) {
        say("Partie abandonnee", 1500);
        break;
      }
      game_reward(g, score);
      break;
    }
    case B_WASH:
      earn(P.poops || P.stat[S_HYGIENE] < 70 ? 3 + P.poops : 0);
      P.poops = 0, P.stat[S_HYGIENE] = 100, P.stat[S_HAPPY] += 3;
      effect(FX_WASH), say("Tout propre !", 1500);
      break;
    case B_SLEEP:
      if (P.asleep) {
        P.asleep = 0, P.stat[S_HAPPY] -= 5;
        say("Debout ! (il grogne un peu)", 1800);
      } else if (P.stat[S_ENERGY] > 85) {
        effect(FX_NO), say("Il n'a pas sommeil", 1600);
      } else {
        earn(P.stat[S_ENERGY] < 40 ? 2 : 1);
        P.asleep = 1, P.caprice = 0;
        say("Bonne nuit...", 1600);
      }
      break;
    case B_HEAL:
      if (!P.sick) {
        effect(FX_NO), say("Il n'est pas malade", 1600);
        break;
      }
      effect(FX_HEAL);
      if (P.medicine > 1) {
        P.medicine--;
        say("Encore une dose...", 1600);
      } else {
        P.sick = 0, P.medicine = 0, P.stat[S_HEALTH] += 15;
        earn(5);
        say("Gueri !", 1600);
      }
      break;
    case B_SCOLD:
      effect(FX_SCOLD);
      if (P.caprice) {
        P.caprice = 0, P.discipline += 25;
        earn(3);
        say("Il a compris la lecon", 1800);
      } else {
        P.stat[S_HAPPY] -= 10;
        say("Il ne meritait pas ca...", 1800);
      }
      break;
    case B_STATE:
      return page_state();
    case B_SHOP:
      return page_shop();
    case B_OPTIONS: {
      static const char *const items[] = {"Personnaliser", "Renommer", "Nouvel oeuf"};
      int c = popup("Options", items, 3);
      if (c < 0) return c;
      if (c == 0) return page_custom();
      if (c == 1) {
        if (P.stage == ST_EGG) say("Il faut qu'il eclose d'abord", 1800);
        else return page_rename();
      } else if (v2_confirm("Nouvel oeuf", "Ton compagnon partira pour de bon.", "OK pour confirmer, Back pour annuler")) {
        new_egg(P.generation + 1);
        A.x = A.tx = SCREEN_W / 2;
        say("Un nouvel oeuf !", 2500);
      }
      break;
    }
    default:
      break;
  }
  for (int i = 0; i < N_STATS; i++) P.stat[i] = clampf(P.stat[i]);
  P.discipline = clampf(P.discipline);
  save();
  return -1;
}

/* ------------------------------------------------------------------ app */
int sti_v2_tama(void) {
  v2_wallpaper_invalidate();
  A.seed = np_millis() * 2654435761u | 1u;
  if (!load()) {
    new_egg(1);
    save();
  }
  catch_up();
  save();
  A.x = A.tx = SCREEN_W / 2;
  A.dir = 1;
  A.fx = FX_NONE;
  A.msg[0] = 0;
  A.game_look = 0;
  A.lift = 0;
  A.freeze = false;
  A.sel = 0;
  g_hint = 0, g_overlay = 0, g_last_game = 0;
  g_last = np_millis();
  if (P.stage == ST_DEAD) say2(P.name, " veille sur toi. OK : nouvel oeuf", 600000);
  else if (needs_care()) say2(P.name, " a besoin de toi !", 2500);
  v2_keys_t k;
  v2_keys_init(&k);
  uint32_t next = 0;
  for (;;) {
    uint64_t p = v2_poll(&k);
    if (v2_is_home(p)) {
      save();
      return STI_V2_QUIT;
    }
    if (v2_is_back(p)) {
      save();
      return STI_V2_BACK;
    }
    if (p & V2_KB(eadk_key_left)) A.sel = (A.sel + N_BUTTONS - 1) % N_BUTTONS;
    if (p & V2_KB(eadk_key_right)) A.sel = (A.sel + 1) % N_BUTTONS;
    if (p & V2_KB(eadk_key_up)) A.sel = 0;
    if (p & V2_KB(eadk_key_down)) A.sel = N_BUTTONS - 1;
    if (v2_is_ok(p)) {
      int was_dead = P.stage == ST_DEAD;
      if (act(was_dead ? (A.sel == B_STATE ? B_STATE : -1) : A.sel, &k) == -2) {
        save();
        return STI_V2_QUIT;
      }
      v2_keys_init(&k);
    }
    uint32_t now = np_millis();
    if ((int32_t)(now - next) >= 0 || p) {
      tick();
      if (P.stage == ST_DEAD && (int32_t)(A.msg_until - A.t) <= 0) say2(P.name, " veille sur toi. OK : nouvel oeuf", 600000);
      frame();
      next = now + 33;
    } else {
      np_sleep(6);
    }
  }
}
