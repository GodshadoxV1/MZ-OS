/* MZ V2 — Tamagotchi: a virtual pet, in place of "Mes apps" on the home screen.
 *
 * An egg hatches into one of three pets, drawn at random: an axolotl, a dragon
 * or a fox. It grows (Bebe, Enfant, Adulte), gets hungry, bored, tired and
 * dirty, leaves droppings, falls ill, throws tantrums, and dies if it is left
 * without care: then a new egg comes (the next generation).
 *
 *   Manger    Repas (+faim, +poids) or Friandise (+joie, too many make it ill)
 *   Jouer     two games: Gauche ou droite (guess where it looks), Attrape-fruits
 *   Laver     cleans the droppings and the pet
 *   Dormir    lights off: it sleeps and gets its energy back (Reveiller)
 *   Soigner   medicine when it is ill (one or two doses)
 *   Gronder   during a tantrum (a "!" without a need): discipline; else it is sad
 *   Etat      age, weight, discipline, generation, forgotten care, all the gauges
 *   Options   Personnaliser (theme Kawaii or Realiste, colour of the pet, accessory,
 *             decor, furniture), rename it, or a new egg
 *
 * Time goes on while the calculator is on, the app open or not (the clock of the
 * Control Center counts the time switched off when the date was set). While it
 * was not watched, the pet cannot die: its health stops at 5.
 * Everything is kept in mztama.py. Arrows choose, OK acts, Back leaves. */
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

static const char *const species_name[N_SPECIES] = {"Axolotl", "Dragon", "Renard"};
static const char *const default_name[N_SPECIES] = {"Axolo", "Draco", "Roukie"};
static const char *const stage_name[] = {"Oeuf", "Bebe", "Enfant", "Adulte", "Etoile"};
static const char *const stat_name[N_STATS] = {"Faim", "Joie", "Energie", "Hygiene", "Sante"};

#define EGG_MS 20000u      /* time watched before the egg hatches */
#define CHILD_AGE 60u      /* minutes */
#define ADULT_AGE 360u
#define CATCHUP_MAX 1440u  /* minutes counted while the app was closed, at most */
#define GROUND 176
#define ROOM_Y 54

/* ------------------------------------------------------------------ state */
typedef struct {
  uint8_t species, stage, sick, asleep, poops, caprice, medicine, snacks;
  uint8_t theme, color, acc, decor, furn; /* Personnaliser (kept for the next eggs) */
  int coins;       /* earned by caring for it, spent in the Boutique */
  uint16_t owned;  /* the items bought (bits of shop[]) */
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
  uint8_t keep[5] = {P.theme, P.color, P.acc, P.decor, P.furn};
  int coins = P.coins;
  uint16_t owned = P.owned;
  memset(&P, 0, sizeof P);
  P.theme = keep[0], P.color = keep[1], P.acc = keep[2], P.decor = keep[3], P.furn = keep[4];
  P.coins = coins, P.owned = owned; /* the coins and the things bought stay */
  P.stage = ST_EGG;
  P.species = (uint8_t)rnd_n(N_SPECIES); /* hidden until it hatches */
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
  P.color = (uint8_t)NP_CLAMP(field(s, n, "Y=", 0), 0, 4);
  P.acc = (uint8_t)NP_CLAMP(field(s, n, "U=", 0), 0, 6);
  P.decor = (uint8_t)NP_CLAMP(field(s, n, "O=", 0), 0, 4);
  P.furn = (uint8_t)NP_CLAMP(field(s, n, "F=", 0), 0, 4);
  P.coins = NP_CLAMP(field(s, n, "$=", 0), 0, 99999);
  P.owned = (uint16_t)field(s, n, "I=", -1);
  if (field(s, n, "I=", -1) < 0) P.owned = 0xFFFF; /* a pet from before the Boutique keeps what it wears */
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
  char buf[SAVE_LEN + 32], *o = v2_put(buf, "# MZ Tamagotchi (ne pas modifier)\n");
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
  o = kv(o, "U=", P.acc);
  o = kv(o, "O=", P.decor);
  o = kv(o, "F=", P.furn);
  o = kv(o, "$=", P.coins);
  o = kv(o, "I=", P.owned);
  o = v2_put(o, "N=\"");
  o = v2_put(o, P.name);
  o = v2_put(o, "\"\n");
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

static color_t C(uint32_t rgb) { return gfx_rgb(rgb); }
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
  split(rgb, f);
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
  split(rgb, f);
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

/* ---- colours of each pet (Personnaliser > Couleur) */
typedef struct {
  const char *name;
  uint32_t body, belly, acc, acc2, dark, extra;
} pal_t;
#define N_COLORS 5
static const pal_t pals[N_SPECIES][N_COLORS] = {
    {
        /* axolotl: body, belly, gills, gill tips, spots, cheeks */
        {"Rose", 0xFFA6C9, 0xFFD9E8, 0xE24F8A, 0xFF86B6, 0xE88AB0, 0xFF6FA0},
        {"Dore", 0xFFD27A, 0xFFF0C8, 0xF08A3A, 0xFFB46A, 0xE0A850, 0xFF9A6A},
        {"Sauvage", 0x7D8A58, 0xB4BE8C, 0x8E4A62, 0xB06A80, 0x4E5A34, 0xC08070},
        {"Bleu", 0x86A8EC, 0xCADBFF, 0x4A5FD0, 0x7A8CFF, 0x5E7AC8, 0xB08CF0},
        {"Albinos", 0xFFF2EC, 0xFFFFFF, 0xFF5A7A, 0xFF8CA0, 0xF0D0D0, 0xFFA0B0},
    },
    {
        /* dragon: body, belly, wings, inside of the wings, nostrils, spikes */
        {"Vert", 0x4FC46A, 0xF4E3A1, 0x9A6BE0, 0xC9A8F5, 0x24602F, 0xFF8A3D},
        {"Rouge", 0xD8453A, 0xFFD9A0, 0xF0A040, 0xFFD27A, 0x6A1A14, 0xFFE07A},
        {"Bleu", 0x3E7BE0, 0xCFE6FF, 0x2FB8C8, 0x9AEAF0, 0x16306A, 0xFFFFFF},
        {"Nuit", 0x3A3552, 0xB8A8D8, 0x8E2C4A, 0xD05A7A, 0x120E20, 0xC03A5A},
        {"Or", 0xE8B84A, 0xFFF0C0, 0xC8643A, 0xF0A070, 0x6A4A10, 0xFFFFFF},
    },
    {
        /* fox: body, chest and muzzle, inside of the ears, -, paws and tips, - */
        {"Roux", 0xF2892E, 0xFFF3E3, 0xFFC79E, 0, 0x3B2A22, 0},
        {"Arctique", 0xE6EAF2, 0xFFFFFF, 0xFFC9D0, 0, 0x8A90A0, 0},
        {"Argente", 0x5E6270, 0xDCE0E8, 0xC8A8B0, 0, 0x1A1A22, 0},
        {"Fennec", 0xE9C08A, 0xFFF3E3, 0xFFB8A0, 0, 0x8A6A4A, 0},
        {"Bonbon", 0xFF9ACB, 0xFFF0F7, 0xFFD0E6, 0, 0x8A3A6A, 0},
    },
};
static const pal_t *pal(void) { return &pals[P.species][P.color % N_COLORS]; }
static uint32_t lighter(uint32_t c, int t) { return gfx_lerp888(c, 0xFFFFFF, t); }

static void axolotl(int mood, uint32_t t, bool blink, bool baby) {
  const pal_t *c = pal();
  BODY = c->body, IRIS = P.color == 4 ? 0xE85A78 : 0x8A6A9A, PUPIL = 2;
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

static void dragon(int mood, uint32_t t, bool blink, bool baby) {
  const pal_t *c = pal();
  const uint32_t horn = P.color == 3 ? 0xC8C0D8 : 0xFFF1D0;
  BODY = c->body, IRIS = P.color == 2 ? 0x7AD8F0 : 0xF0B040, PUPIL = 0;
  float flap = sinf((float)t / 180.f) * (baby ? 4 : 8), wag = sinf((float)t / 300.f) * 3;
  MAT = MAT_MEMBRANE;
  for (int side = -1; side <= 1; side += 2) { /* wings, behind */
    float sd = (float)side, tipx = sd * (baby ? 34 : 50), tipy = -72 + flap;
    T(sd * 8, -40, tipx, tipy, sd * 40, -26 + flap * .5f, c->acc);
    DT(sd * 12, -38, sd * (baby ? 30 : 44), -64 + flap, sd * 34, -30 + flap * .5f, c->acc2);
    if (REAL) /* the bones of the wing */
      for (int k = 0; k < 3; k++) {
        float tx = sd * (20 + (float)k * 8) , ty = -60 + (float)k * 10 + flap * (.8f - (float)k * .2f);
        L(sd * 9, -40, tx, ty, C(gfx_lerp888(c->acc, 0x100808, 120)));
      }
  }
  MAT = MAT_SCALE;
  T(8, -12, 10, -30, 44, -8 + wag, c->body); /* tail */
  MAT = MAT_HORN;
  T(40, -8 + wag, 52, -18 + wag, 51, -1 + wag, c->extra);
  MAT = MAT_SCALE;
  E(-13, -5, 7, 6, c->body), E(13, -5, 7, 6, c->body);
  E(0, -24, 21, 20, c->body);
  MAT = MAT_HORN;
  D(0, -20, 12, 14, c->belly);
  if (!REAL)
    for (int i = 0; i < 3; i++) D(0, -28 + (float)i * 6, 9 - (float)i, .9f, gfx_lerp888(c->belly, 0x6A5020, 70));
  MAT = MAT_SCALE;
  E(-18, -27, 5, 6, c->body), E(18, -27, 5, 6, c->body); /* arms */
  float hl = baby ? 0 : 6;
  MAT = MAT_HORN;
  T(-15, -74, -6, -78, -21, -92 - hl, horn), T(15, -74, 6, -78, 21, -92 - hl, horn);
  T(-4, -80, 4, -80, 0, -90, c->extra);
  MAT = MAT_SCALE;
  E(0, -58, 30, 24, c->body);
  if (!REAL) D(0, -72, 16, 4, lighter(c->body, 60));
  E(0, -47, 17, 10.5f, lighter(c->body, 50)); /* snout */
  MAT = MAT_PLAIN;
  D(-5, -49, 1.6f, 1.6f, c->dark), D(5, -49, 1.6f, 1.6f, c->dark);
  if (!REAL) D(-22, -52, 5, 3, 0xFF8FA6), D(22, -52, 5, 3, 0xFF8FA6);
  else ell(X(-22), Y(-52), 5.5f * S, 3.2f * S, C(0xFF8FA6), 120), ell(X(22), Y(-52), 5.5f * S, 3.2f * S, C(0xFF8FA6), 120);
  float er = baby ? 5.2f : 4.5f;
  eye(-12, -62, er, mood, blink), eye(12, -62, er, mood, blink);
  mouth(0, -42, 10, mood, t);
  if (mood == M_HAPPY && !baby && (t / 900) % 3 == 0) { /* a little flame */
    float f = (float)(t % 900) / 900.f;
    ell(X(-24 - f * 20), Y(-44), (6 + f * 8) * S, (4 + f * 4) * S, C(0xFF8A3D), 220);
    ell(X(-22 - f * 18), Y(-44), (3 + f * 4) * S, (2 + f * 2) * S, C(0xFFE07A), 230);
  }
}

static void fox(int mood, uint32_t t, bool blink, bool baby) {
  const pal_t *c = pal();
  BODY = c->body, IRIS = P.color == 1 ? 0x6AB0E8 : 0xB8742A, PUPIL = 0;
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
  D(0, -50, 4, 3, c->dark);
  if (REAL) /* whiskers */
    for (int side = -1; side <= 1; side += 2)
      for (int k = 0; k < 2; k++) L((float)side * 9, -45 + (float)k * 2, (float)side * 24, -48 + (float)k * 5, C(0x9A8A8A));
  if (REAL) ell(X(-18), Y(-49), 5 * S, 3 * S, C(0xFF8FA6), 110), ell(X(18), Y(-49), 5 * S, 3 * S, C(0xFF8FA6), 110);
  float er = baby ? 5.2f : 4.4f;
  eye(-12, -59, er, mood, blink), eye(12, -59, er, mood, blink);
  mouth(0, -43, 9, mood, t);
}

/* ---- accessories (Personnaliser > Accessoire) */
enum { AC_NONE, AC_BOW, AC_HAT, AC_GLASSES, AC_SCARF, AC_FLOWER, AC_CROWN, N_ACC };
static const char *const acc_name[N_ACC] = {"Aucun", "Noeud", "Chapeau", "Lunettes", "Echarpe", "Fleur", "Couronne"};

static void crown(float top) {
  float cy = top - 2;
  MAT = MAT_PLAIN;
  T(-10, cy, 10, cy, 0, cy - 2, 0xFFD23A);
  DT(-10, cy, -6, cy - 9, -3, cy, 0xFFD23A), DT(-3, cy, 0, cy - 11, 3, cy, 0xFFD23A), DT(3, cy, 6, cy - 9, 10, cy, 0xFFD23A);
  D(0, cy - 4, 1.5f, 1.5f, 0xE24F8A);
}
static void accessory(int a, float top, float eye_y, float eye_x, float er, float neck) {
  MAT = MAT_PLAIN;
  switch (a) {
    case AC_BOW:
      T(-17, top + 7, -29, top + 1, -29, top + 13, 0xFF4F8A);
      T(-17, top + 7, -5, top + 1, -5, top + 13, 0xFF4F8A);
      E(-17, top + 7, 3.5f, 3.5f, 0xFF7FAA);
      break;
    case AC_HAT:
      R(-10, top - 19, 10, top, 0x22222C, true);
      R(-10, top - 6, 10, top - 2, 0xE24F4A, false);
      E(0, top + 1, 17, 3.2f, 0x22222C);
      break;
    case AC_GLASSES:
      for (int s = -1; s <= 1; s += 2) {
        float ex = X((float)s * eye_x), ey = Y(eye_y), rr = er * S * 1.7f;
        ell(ex, ey, rr + 1.5f, rr * .85f + 1.5f, RGB(20, 20, 24), 256);
        ell(ex, ey, rr, rr * .85f, RGB(30, 34, 52), 235);
        v2_line((int)(ex - rr * .5f), (int)(ey - rr * .3f), (int)(ex - rr * .1f), (int)(ey - rr * .55f), 1,
                RGB(200, 210, 255));
      }
      L(-eye_x + er * 1.7f, eye_y - 1, eye_x - er * 1.7f, eye_y - 1, RGB(20, 20, 24));
      break;
    case AC_SCARF:
      E(0, neck, 22, 5, 0xE0453A);
      for (int i = -2; i <= 2; i++) D((float)i * 8, neck, 1.5f, 4, 0xFFF0E0);
      T(8, neck + 2, 18, neck + 3, 14, neck + 20, 0xE0453A);
      break;
    case AC_FLOWER:
      for (int k = 0; k < 5; k++) {
        float an = (float)k * 1.2566f;
        E(19 + cosf(an) * 5, top + 8 + sinf(an) * 5, 4, 4, 0xFF8FC0);
      }
      E(19, top + 8, 2.6f, 2.6f, 0xFFE45A);
      break;
    case AC_CROWN: crown(top); break;
    default: break;
  }
}

static void egg(uint32_t t) {
  float k = (float)P.egg_ms / (float)EGG_MS, wob = sinf((float)t / (k > .6f ? 70.f : 160.f)) * (1 + 3 * k);
  PX += wob;
  MAT = MAT_PLAIN;
  BODY = 0xFFF6DC;
  E(0, -28, 22, 28, 0xFFF6DC);
  D(-9, -38, 5, 4, 0x9FD8F0), D(10, -22, 6, 5, 0xFFB4C8), D(-6, -14, 4, 3, 0xB9F0A6), D(9, -44, 3, 3, 0xFFD27A);
  if (k > .45f) {
    color_t c = OUT;
    L(-14, -34, -6, -28, c), L(-6, -28, 0, -35, c), L(0, -35, 6, -27, c);
    if (k > .75f) L(6, -27, 13, -33, c), L(-6, -28, -8, -20, c);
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

static void heart(int x, int y, int r, color_t c) {
  gfx_circle(x - r / 2, y, r / 2 + 1, c, 256);
  gfx_circle(x + r / 2, y, r / 2 + 1, c, 256);
  tri((float)(x - r - 1), (float)y + 1, (float)(x + r + 1), (float)y + 1, (float)x, (float)(y + r + 3), c, 256);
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
static void draw_pet(float x, float ground, int dir) {
  uint32_t t = A.t;
  REAL = P.theme == 1;
  PX = x, PY = ground, DIR = dir;
  S = stage_scale();
  int mood = pet_mood();
  bool blink = (t % 3400) < 140;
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
  /* shadow */
  if (REAL) {
    ell(PX, ground + 1, 30 * S, 5, RGB(0, 0, 0), 70);
    ell(PX, ground + 1, 22 * S, 3.5f, RGB(0, 0, 0), 110);
  } else {
    ell(PX, ground + 1, 26 * S, 4, RGB(0, 0, 0), 120);
  }
  bool baby = P.stage == ST_BABY;
  static const float top[N_SPECIES] = {-80, -81, -78}, eye_y[N_SPECIES] = {-58, -62, -59},
                     eye_x[N_SPECIES] = {13, 12, 12}, neck[N_SPECIES] = {-33, -36, -34};
  if (P.species == SP_AXOLOTL) axolotl(mood, t, blink, baby);
  else if (P.species == SP_DRAGON) dragon(mood, t, blink, baby);
  else fox(mood, t, blink, baby);
  float er = P.species == SP_AXOLOTL ? (baby ? 5.4f : 4.6f) : baby ? 5.2f : 4.5f;
  int a = P.acc;
  if (a == AC_NONE && majestic()) a = AC_CROWN; /* a crown for the well-raised adults */
  accessory(a, top[P.species], eye_y[P.species], eye_x[P.species], er, neck[P.species]);
  if (a == AC_GLASSES && majestic()) crown(top[P.species]);
}

/* ---- the environment (Personnaliser > Decor, Meuble) */
enum { DC_ROOM, DC_GARDEN, DC_BEACH, DC_SPACE, DC_CAVE, N_DECORS };
static const char *const decor_name[N_DECORS] = {"Chambre", "Jardin", "Plage", "Espace", "Grotte"};
enum { FU_NONE, FU_PLANT, FU_LAMP, FU_BALL, FU_BASKET, N_FURN };
static const char *const furn_name[N_FURN] = {"Aucun", "Plante", "Lampe", "Ballon", "Panier"};
static const char *const theme_name[2] = {"Kawaii", "Realiste"};
#define FLOOR_Y 150
#define ROOM_B 184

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
        int x = 14 + i * 26, y = ROOM_Y + 6 + (i % 2) * 3;
        static const uint32_t gc[4] = {0xFF5C93, 0xFFD23A, 0x4CC8E0, 0x7BD36A};
        bool on = ((t / 400 + (uint32_t)i) % 3) != 0;
        if (on) gfx_circle(x, y, 5, C(gc[i % 4]), 70);
        gfx_circle(x, y, 2, C(on ? gc[i % 4] : 0x8A7A90), 256);
      }
      gfx_fill(0, ROOM_Y + 7, SCREEN_W, 1, C(0x6A5A70));
      /* a frame with a heart */
      gfx_rrect(24, ROOM_Y + 26, 34, 28, 3, C(0xC08A50), 256);
      gfx_rrect(28, ROOM_Y + 30, 26, 20, 2, C(0xFFF4E8), 256);
      heart(41, ROOM_Y + 37, 5, C(0xFF5C93));
      /* the floor */
      ground(FLOOR_Y, ROOM_B, REAL ? 0xC8915A : 0xF0C79A, 20, 9, 2);
      for (int y = FLOOR_Y + 8; y < ROOM_B; y += 9) gfx_fill(0, y, SCREEN_W, 1, C(REAL ? 0x9A6A40 : 0xD8A878));
      for (int y = FLOOR_Y; y < ROOM_B; y += 9)
        for (int x = ((y / 9) & 1) * 40; x < SCREEN_W; x += 80) gfx_fill(x, y, 1, 9, C(REAL ? 0x9A6A40 : 0xD8A878));
      gfx_fill(0, FLOOR_Y - 4, SCREEN_W, 4, C(REAL ? 0xFFFFFF : 0xB8A0E0));
      ell(160, GROUND + 1, 110, 9, C(0xFF8FB8), 230); /* the rug */
      ell(160, GROUND + 1, 96, 6, C(0xFFB8D0), 230);
      /* the window, a sunbeam by day */
      int wx = 236, wy = ROOM_Y + 16;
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
      for (int k = 0; k < 6; k++) blob(26 + (float)k * 2, ROOM_B - 6 - (float)k * 14, 5, 8, 0xA87040);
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
  gfx_rrect(x, y, w, 18, 7, RGB(0, 0, 0), 230);
  gfx_rrect_outline(x, y, w, 18, 7, 1, p->text, 256);
  gfx_text_center(&np_font_small, x + w / 2, y + 13, s, p->text, 256);
}

/* ------------------------------------------------------------------ main scene */
enum { B_EAT, B_PLAY, B_WASH, B_SLEEP, B_HEAL, B_SCOLD, B_STATE, B_OPTIONS, N_BUTTONS };
static const char *button_name(int b) {
  static const char *const n[N_BUTTONS] = {"Manger", "Jouer", "Laver", "Dormir", "Soigner", "Gronder", "Etat",
                                           "Options"};
  if (b == B_SLEEP && P.asleep) return "Reveiller";
  return n[b];
}

static void gauge(int x, int y, int w, const char *label, float v, const sti_palette_t *p) {
  gfx_text(&np_font_small, x, y + 8, label, p->dim, 256);
  int by = y + 11;
  gfx_rrect(x, by, w, 5, 2, p->panel, 256);
  int f = (int)((float)(w - 2) * v / 100.f);
  color_t c = v < 25 ? RGB(240, 80, 70) : v < 50 ? RGB(255, 190, 60) : p->text;
  if (f > 0) gfx_rrect(x + 1, by + 1, f, 3, 1, c, 256);
}

typedef struct {
  const char *title;
  const char *const *items;
  int n, sel;
} popup_t;
static popup_t *g_popup;

/* ---- the Boutique: what the coins buy (the theme and the colours are free) */
enum { IT_ACC, IT_FURN, IT_DECOR };
static const struct {
  uint8_t kind, value;
  uint16_t price;
} shop[] = {
    {IT_ACC, AC_BOW, 10},      {IT_ACC, AC_FLOWER, 15},    {IT_ACC, AC_SCARF, 25},   {IT_ACC, AC_GLASSES, 40},
    {IT_ACC, AC_HAT, 60},      {IT_ACC, AC_CROWN, 120},    {IT_FURN, FU_BALL, 10},   {IT_FURN, FU_PLANT, 15},
    {IT_FURN, FU_BASKET, 30},  {IT_FURN, FU_LAMP, 40},     {IT_DECOR, DC_GARDEN, 30}, {IT_DECOR, DC_BEACH, 50},
    {IT_DECOR, DC_CAVE, 70},   {IT_DECOR, DC_SPACE, 100},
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
static uint8_t *worn(int kind) { return kind == IT_ACC ? &P.acc : kind == IT_FURN ? &P.furn : &P.decor; }
static const char *item_name(int i) {
  return shop[i].kind == IT_ACC ? acc_name[shop[i].value] : shop[i].kind == IT_FURN ? furn_name[shop[i].value]
                                                                                   : decor_name[shop[i].value];
}
typedef struct {
  int sel, top;
} shop_t;
static shop_t *g_shop;

static void coin(int x, int y, int r) {
  gfx_circle(x, y, r, C(0xC8901A), 256);
  gfx_circle(x, y, r - 1, C(0xFFD23A), 256);
  gfx_circle(x, y, r - 3 > 1 ? r - 3 : 1, C(0xF0B428), 256);
  gfx_fill(x - r / 3, y - r / 2, 2, 2, C(0xFFF4C0));
}

/* Personnaliser */
enum { CU_THEME, CU_COLOR, CU_ACC, CU_DECOR, CU_FURN, N_CUSTOM };
typedef struct {
  int row;
} custom_t;
static custom_t *g_custom;
static const char *custom_label(int r) {
  static const char *const l[N_CUSTOM] = {"Theme", "Couleur", "Accessoire", "Decor", "Meuble"};
  return l[r];
}
static const char *custom_value(int r) {
  switch (r) {
    case CU_THEME: return theme_name[P.theme & 1];
    case CU_COLOR: return P.stage == ST_EGG ? "Surprise" : pal()->name;
    case CU_ACC: return acc_name[P.acc % N_ACC];
    case CU_DECOR: return decor_name[P.decor % N_DECORS];
    default: return furn_name[P.furn % N_FURN];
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
  draw_pet(A.x, GROUND, look);
  /* the night: everything dimmed, the pet included */
  if (night) gfx_fill_alpha(0, ROOM_Y, SCREEN_W, ROOM_B - ROOM_Y, RGB(0, 0, 20), 120);
  uint32_t fa = fx_age();
  float hx = A.x, hy = (float)GROUND - 70 * (P.stage == ST_BABY ? .55f : P.stage == ST_CHILD ? .78f : 1.f);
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

  /* header, gauges */
  char right[24];
  v2_put(right, P.stage == ST_EGG ? "Oeuf" : P.name);
  v2_header("Tamagotchi", needs_care() && (A.t / 500) % 2 ? "(!)" : right);
  if (gfx_y0 < ROOM_Y && gfx_y1 > 30) {
    for (int i = 0; i < N_STATS; i++) gauge(12 + i * 61, 31, 54, stat_name[i], P.stat[i], p);
  }
  /* a message */
  { /* (in the Boutique and Personnaliser, under the room: the list is on the left) */
    int my = g_shop || g_custom ? ROOM_B + 14 : ROOM_Y + 2;
    if (A.msg[0] && (int32_t)(A.msg_until - A.t) > 0 && gfx_y1 > my && gfx_y0 < my + 20)
      bubble_text(SCREEN_W / 2, my, A.msg, p);
  }
  /* the coins, top right of the room; the ones just earned float up */
  if (gfx_y0 < ROOM_Y + 22 && gfx_y1 > ROOM_Y + 2) {
    char n[8];
    v2_put_uint(n, (uint32_t)P.coins);
    int w = gfx_text_width(&np_font_small, n) + 26, x = SCREEN_W - 8 - w;
    gfx_rrect(x, ROOM_Y + 4, w, 17, 8, RGB(0, 0, 0), 200);
    coin(x + 9, ROOM_Y + 12, 6);
    gfx_text(&np_font_small, x + 18, ROOM_Y + 17, n, C(0xFFD23A), 256);
  }
  if (A.coin_gain && A.t - A.coin_t0 < 1600 && P.stage != ST_DEAD) {
    int k = (int)(A.t - A.coin_t0) / 40, cx = (int)hx + 28, cy = (int)hy - 6 - k;
    char n[8] = "+";
    v2_put_uint(n + 1, (uint32_t)A.coin_gain);
    coin(cx, cy, 6);
    gfx_text(&np_font_body, cx + 9, cy + 5, n, C(0xFFD23A), 256 - k * 5);
  }
  /* the Boutique: the list over the left of the room, the item tried on */
  if (g_shop) {
    int x = 8, w = 170;
    for (int i = 0; i < 6; i++) {
      int it = g_shop->top + i, ry = ROOM_Y + 4 + i * 21;
      if (it >= N_SHOP) break;
      if (ry >= gfx_y1 || ry + 19 <= gfx_y0) continue;
      bool sel = it == g_shop->sel, have = (P.owned >> it) & 1;
      gfx_rrect(x, ry, w, 19, 6, sel ? p->acc : RGB(0, 0, 0), sel ? 256 : 210);
      if (!sel) gfx_rrect_outline(x, ry, w, 19, 6, 1, p->line, 256);
      color_t fg = sel ? p->dark : p->text;
      static const char *const kind[3] = {"", "", "Decor "};
      char l[24];
      v2_put(v2_put(l, kind[shop[it].kind]), item_name(it));
      gfx_text(&np_font_small, x + 7, ry + 14, l, fg, 256);
      if (have) {
        gfx_text_right(&np_font_small, x + w - 7, ry + 14, "Achete", fg, 200);
      } else {
        char pr[8];
        v2_put_uint(pr, shop[it].price);
        gfx_text_right(&np_font_small, x + w - 18, ry + 14, pr, P.coins >= shop[it].price ? fg : RGB(240, 80, 70), 256);
        coin(x + w - 10, ry + 9, 5);
      }
    }
  }
  /* Personnaliser: the settings over the left of the room */
  if (g_custom) {
    int x = 8, y = ROOM_Y + 4, w = 160;
    for (int r = 0; r < N_CUSTOM; r++) {
      int ry = y + r * 25;
      if (ry >= gfx_y1 || ry + 22 <= gfx_y0) continue;
      bool sel = r == g_custom->row;
      gfx_rrect(x, ry, w, 22, 6, sel ? p->acc : RGB(0, 0, 0), sel ? 256 : 210);
      if (!sel) gfx_rrect_outline(x, ry, w, 22, 6, 1, p->line, 256);
      color_t fg = sel ? p->dark : p->text;
      gfx_text(&np_font_small, x + 8, ry + 15, custom_label(r), fg, 256);
      gfx_text_right(&np_font_small, x + w - 8, ry + 15, custom_value(r), fg, 256);
    }
  }
  /* the actions: 2 rows of 4 */
  if (gfx_y1 > 184 && !g_custom && !g_shop) {
    for (int b = 0; b < N_BUTTONS; b++) {
      int x = 8 + (b % 4) * 77, y = 186 + (b / 4) * 26, w = 73, hh = 23;
      bool sel = b == A.sel;
      if (y >= gfx_y1 || y + hh <= gfx_y0) continue;
      gfx_rrect(x, y, w, hh, 6, sel ? p->acc : p->panel, sel ? 256 : 220);
      if (sel) v2_corners(x - 2, y - 2, w + 4, hh + 4, 5, p->text);
      gfx_text_center(&np_font_small, x + w / 2, y + 16, button_name(b), sel ? p->dark : p->text, 256);
    }
  }
  /* a popup menu */
  if (g_popup) {
    popup_t *m = g_popup;
    int h = 30 + m->n * 24, y = 70, x = 60, w = 200;
    if (y < gfx_y1 && y + h > gfx_y0) {
      gfx_rrect(x, y, w, h, 8, RGB(0, 0, 0), 245);
      gfx_rrect_outline(x, y, w, h, 8, 1, p->text, 256);
      gfx_text_center(&np_font_small, SCREEN_W / 2, y + 17, m->title, p->dim, 256);
      for (int i = 0; i < m->n; i++) {
        int iy = y + 24 + i * 24;
        bool sel = i == m->sel;
        if (sel) gfx_rrect(x + 8, iy, w - 16, 20, 6, p->acc, 256);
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
/* Gauche ou droite: five rounds, it turns its head; guess the side first. */
static int game_side(v2_keys_t *k) {
  int wins = 0;
  A.x = A.tx = SCREEN_W / 2;
  for (int round = 0; round < 5; round++) {
    char l[44], *o = v2_put(l, "Manche ");
    o = v2_put_uint(o, (uint32_t)round + 1);
    o = v2_put(o, "/5 : gauche ou droite ?  ");
    v2_put_uint(o, (uint32_t)wins);
    say(l, 60000);
    A.game_look = 0;
    uint64_t p = 0;
    v2_keys_init(k);
    for (;;) {
      p = v2_poll(k);
      if (v2_is_home(p)) return -2;
      if (v2_is_back(p)) { A.game_look = 0; return -1; }
      if (p & (V2_KB(eadk_key_left) | V2_KB(eadk_key_right))) break;
      tick();
      frame();
      np_sleep(10);
    }
    int guess = (p & V2_KB(eadk_key_left)) ? -1 : 1, look = rnd_n(2) ? 1 : -1;
    A.game_look = look;
    const char *side = look < 0 ? "Il regarde a gauche : " : "Il regarde a droite : ";
    if (guess == look) wins++, effect(FX_LOVE), say2(side, "gagne !", 1100);
    else effect(FX_NO), say2(side, "rate...", 1100);
    play_for(1100);
  }
  A.game_look = 0;
  return wins;
}

/* Attrape-fruits: 20 s, the fruits fall, the pet catches them (arrows held). */
typedef struct {
  float fx[4], fy[4], fv[4];
  int score;
  uint32_t left;
} catch_t;
static catch_t *g_catch;
static void catch_scene(void *ctx) {
  room_scene(ctx);
  catch_t *c = g_catch;
  for (int i = 0; i < 4; i++)
    if (c->fy[i] > ROOM_Y + 12) food(c->fx[i], c->fy[i], i == 3, 0); /* (not over the gauges) */
  const sti_palette_t *p = sti_palette();
  char l[32], *o = v2_put(l, "Fruits : ");
  o = v2_put_uint(o, (uint32_t)c->score);
  o = v2_put(o, "   Temps : ");
  v2_put_uint(o, c->left / 1000);
  if (gfx_y0 < ROOM_Y + 20 && gfx_y1 > ROOM_Y) bubble_text(SCREEN_W / 2, ROOM_Y + 2, l, p);
}
static int game_catch(v2_keys_t *k) {
  catch_t c;
  memset(&c, 0, sizeof c);
  for (int i = 0; i < 4; i++) c.fx[i] = (float)(30 + rnd_n(260)), c.fy[i] = (float)(ROOM_Y - rnd_n(120)), c.fv[i] = .05f + (float)rnd_n(40) / 1000.f;
  g_catch = &c;
  A.msg[0] = 0;
  uint32_t end = np_millis() + 20000;
  v2_keys_init(k);
  int r = 0;
  while ((int32_t)(end - np_millis()) > 0) {
    uint64_t p = v2_poll(k);
    if (v2_is_home(p)) { r = -2; break; }
    if (v2_is_back(p)) { r = -1; break; }
    uint32_t before = A.t;
    tick();
    float dt = (float)(A.t - before);
    if (k->held & V2_KB(eadk_key_left)) A.x -= .2f * dt, A.dir = -1;
    if (k->held & V2_KB(eadk_key_right)) A.x += .2f * dt, A.dir = 1;
    A.x = NP_CLAMP(A.x, 44.f, (float)SCREEN_W - 50);
    A.tx = A.x;
    float catch_y = (float)GROUND - 60 * (P.stage == ST_BABY ? .55f : P.stage == ST_CHILD ? .78f : 1.f);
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
    ui_frame(catch_scene, 0);
    np_sleep(10);
  }
  g_catch = 0;
  return r < 0 ? r : c.score;
}

/* ------------------------------------------------------------------ pages */
typedef struct {
  char lines[10][44];
  int n;
} state_t;
static void state_scene(void *ctx) {
  state_t *s = ctx;
  const sti_palette_t *p = sti_palette();
  v2_background();
  v2_header("Etat", P.stage == ST_EGG ? "?" : species_name[P.species]);
  for (int i = 0; i < s->n; i++) {
    int y = 46 + i * 15;
    if (y - 12 >= gfx_y1 || y + 4 <= gfx_y0) continue;
    gfx_text(&np_font_small, 14, y, s->lines[i], i == 0 ? p->text : p->dim, 256);
  }
  for (int i = 0; i < N_STATS; i++) gauge(14 + (i % 3) * 100, 196 + (i / 3) * 20, 90, stat_name[i], P.stat[i], p);
}
static int page_state(void) {
  state_t s;
  memset(&s, 0, sizeof s);
  char *o;
  o = v2_put(s.lines[s.n++], P.stage == ST_EGG ? "Un oeuf mysterieux" : P.name);
  if (P.stage != ST_EGG) {
    o = v2_put(v2_put(s.lines[s.n++], "Espece : "), species_name[P.species]);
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

/* Personnaliser: theme, colour, accessory, decor, furniture, with the room behind */
static int page_custom(void) {
  custom_t c = {0};
  g_custom = &c;
  A.freeze = true;
  float x0 = A.x;
  A.x = A.tx = 214;
  A.dir = -1;
  v2_keys_t k;
  v2_keys_init(&k);
  int r = -1;
  for (;;) {
    uint64_t p = v2_poll(&k);
    if (v2_is_home(p)) { r = -2; break; }
    if (v2_is_back(p) || v2_is_ok(p)) break;
    if (p & V2_KB(eadk_key_up)) c.row = (c.row + N_CUSTOM - 1) % N_CUSTOM;
    if (p & V2_KB(eadk_key_down)) c.row = (c.row + 1) % N_CUSTOM;
    int d = (p & V2_KB(eadk_key_left)) ? -1 : (p & V2_KB(eadk_key_right)) ? 1 : 0;
    if (d) {
      if (c.row == CU_THEME) P.theme ^= 1;
      if (c.row == CU_COLOR) P.color = (uint8_t)((P.color + d + N_COLORS) % N_COLORS);
      /* only what was bought in the Boutique */
      if (c.row == CU_ACC)
        do P.acc = (uint8_t)((P.acc + d + N_ACC) % N_ACC); while (!owns(IT_ACC, P.acc));
      if (c.row == CU_DECOR)
        do P.decor = (uint8_t)((P.decor + d + N_DECORS) % N_DECORS); while (!owns(IT_DECOR, P.decor));
      if (c.row == CU_FURN)
        do P.furn = (uint8_t)((P.furn + d + N_FURN) % N_FURN); while (!owns(IT_FURN, P.furn));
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

/* the Boutique: OK buys (or wears what was bought), the item is tried on in the room */
static int page_shop(void) {
  shop_t sh = {0, 0};
  g_shop = &sh;
  A.freeze = true;
  float x0 = A.x;
  A.x = A.tx = 220;
  A.dir = -1;
  uint8_t keep[3] = {P.acc, P.furn, P.decor};
  v2_keys_t k;
  v2_keys_init(&k);
  int r = -1;
  say("Gagne des pieces en t'occupant de lui", 2500);
  for (;;) {
    uint64_t p = v2_poll(&k);
    if (v2_is_home(p)) { r = -2; break; }
    if (v2_is_back(p)) break;
    if (p & V2_KB(eadk_key_up)) sh.sel = (sh.sel + N_SHOP - 1) % N_SHOP;
    if (p & V2_KB(eadk_key_down)) sh.sel = (sh.sel + 1) % N_SHOP;
    if (sh.sel < sh.top) sh.top = sh.sel;
    if (sh.sel >= sh.top + 6) sh.top = sh.sel - 5;
    int kd = shop[sh.sel].kind;
    if (v2_is_ok(p)) {
      if ((P.owned >> sh.sel) & 1) {
        keep[kd] = keep[kd] == shop[sh.sel].value ? 0 : shop[sh.sel].value; /* wear it, or take it off */
        say(keep[kd] ? "Equipe !" : "Retire", 1200);
      } else if (P.coins >= shop[sh.sel].price) {
        P.coins -= shop[sh.sel].price;
        P.owned |= (uint16_t)(1u << sh.sel);
        keep[kd] = shop[sh.sel].value;
        effect(FX_LOVE);
        say2(item_name(sh.sel), " : achete et equipe !", 2000);
        save();
      } else {
        char l[44], *o = v2_put(l, "Il manque ");
        o = v2_put_uint(o, (uint32_t)(shop[sh.sel].price - P.coins));
        v2_put(o, " pieces");
        effect(FX_NO), say(l, 1800);
      }
    }
    /* what it wears, with the selected item tried on */
    P.acc = keep[0], P.furn = keep[1], P.decor = keep[2];
    *worn(kd) = shop[sh.sel].value;
    tick();
    frame();
    np_sleep(10);
  }
  P.acc = keep[0], P.furn = keep[1], P.decor = keep[2];
  g_shop = 0;
  A.freeze = false;
  A.x = A.tx = x0;
  save();
  return r;
}

/* ------------------------------------------------------------------ actions */
static bool can_act(int b) {
  if (b == B_STATE || b == B_OPTIONS) return true;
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
      static const char *const items[] = {"Gauche ou droite", "Attrape-fruits"};
      int c = popup("Jouer", items, 2);
      if (c < 0) return c;
      int score = c == 0 ? game_side(k) : game_catch(k);
      A.game_look = 0;
      if (score == -2) return -2;
      if (score < 0) {
        say("Partie abandonnee", 1500);
        break;
      }
      char l[44], *o;
      if (c == 0) {
        earn(score * 3 + (score == 5 ? 5 : 0));
        P.stat[S_HAPPY] += score >= 3 ? 30 : 10;
        o = v2_put(l, score >= 3 ? "Bravo ! " : "Perdu... ");
      } else {
        earn(score + (score >= 10 ? 5 : 0));
        P.stat[S_HAPPY] += 5 + 3 * score;
        P.stat[S_HUNGER] += score;
        o = v2_put(l, "Fruits attrapes : ");
      }
      o = v2_put_uint(o, (uint32_t)score);
      if (c == 0) v2_put(o, "/5");
      P.stat[S_ENERGY] -= 8;
      if (P.weight > 1) P.weight -= 1;
      effect(FX_LOVE);
      A.coin_t0 = A.t; /* (the coins float after the game) */
      say(l, 2500);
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
    case B_OPTIONS: {
      static const char *const items[] = {"Boutique", "Personnaliser", "Renommer", "Nouvel oeuf"};
      int c = popup("Options", items, 4);
      if (c < 0) return c;
      if (c == 0) return page_shop();
      if (c == 1) return page_custom();
      c -= 2;
      if (c == 0) {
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
  A.sel = 0;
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
    if (p & (V2_KB(eadk_key_up) | V2_KB(eadk_key_down))) A.sel = (A.sel + 4) % N_BUTTONS;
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
