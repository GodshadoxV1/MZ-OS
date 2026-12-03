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
 *   Options   rename it, or a new egg
 *
 * Time goes on while the calculator is on, the app open or not (the clock of the
 * Control Center counts the time switched off when the date was set). While it
 * was not watched, the pet cannot die: its health stops at 5.
 * Everything is kept in mztama.py. Arrows choose, OK acts, Back leaves. */
#include <math.h>
#include <string.h>
#include "sti_v2_ui.h"

#define SAVE_NAME "mztama.py"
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
  memset(&P, 0, sizeof P);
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
  char buf[400], *o = v2_put(buf, "# MZ Tamagotchi (ne pas modifier)\n");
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
  o = v2_put(o, "N=\"");
  o = v2_put(o, P.name);
  o = v2_put(o, "\"\n");
  np_file_write(SAVE_NAME, buf, (uint32_t)(o - buf));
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
  } else if (P.stage == ST_CHILD && P.age >= ADULT_AGE) {
    P.stage = ST_ADULT;
    if (live) effect(FX_EVOLVE), say(majestic() ? "Adulte majestueux !" : "Il est devenu adulte !", 3500);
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
#define OUT RGB(24, 16, 22)
static float S;      /* scale of the pet */
static float PX, PY; /* its ground point */
static int DIR;
static float SQ = 1; /* vertical squash (breathing, sleeping) */

static float LOOKF;  /* 1: the pupils look where it faces, 0: at you */
#define RND(v) ((long)floorf((v) + .5f))

static color_t C(uint32_t rgb) { return gfx_rgb(rgb); }
static float X(float v) { return PX + v * S * (float)DIR; }
static float Y(float v) { return PY + v * S * SQ; }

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

static void tri(float x0, float y0, float x1, float y1, float x2, float y2, color_t c, int a) {
  float lo = minf(y0, minf(y1, y2)), hi = maxf(y0, maxf(y1, y2));
  int ya = NP_MAX((int)floorf(lo), gfx_y0), yb = NP_MIN((int)ceilf(hi), gfx_y1 - 1);
  const float xs[3] = {x0, x1, x2}, ys[3] = {y0, y1, y2};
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
    if (a >= 256) gfx_fill(l, y, r - l, 1, c);
    else gfx_fill_alpha(l, y, r - l, 1, c, a);
  }
}

/* a part with its outline (E, T) or a detail without (D, DT), in pet units */
static void E(float x, float y, float rx, float ry, uint32_t rgb) {
  float o = 1.6f + .6f * S;
  ell(X(x), Y(y), rx * S + o, ry * S * SQ + o, OUT, 256);
  ell(X(x), Y(y), rx * S, ry * S * SQ, C(rgb), 256);
}
static void D(float x, float y, float rx, float ry, uint32_t rgb) { ell(X(x), Y(y), rx * S, ry * S * SQ, C(rgb), 256); }
static void T(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgb) {
  float cx = (x0 + x1 + x2) / 3, cy = (y0 + y1 + y2) / 3, g = (1.6f + .6f * S) / S;
  float v[6] = {x0, y0, x1, y1, x2, y2};
  for (int i = 0; i < 3; i++) {
    float dx = v[2 * i] - cx, dy = v[2 * i + 1] - cy, l = sqrtf(dx * dx + dy * dy);
    if (l > 0) v[2 * i] += dx / l * g * 1.7f, v[2 * i + 1] += dy / l * g * 1.7f;
  }
  tri(X(v[0]), Y(v[1]), X(v[2]), Y(v[3]), X(v[4]), Y(v[5]), OUT, 256);
  tri(X(x0), Y(y0), X(x1), Y(y1), X(x2), Y(y2), C(rgb), 256);
}
static void DT(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgb) {
  tri(X(x0), Y(y0), X(x1), Y(y1), X(x2), Y(y2), C(rgb), 256);
}
static void L(float x0, float y0, float x1, float y1, color_t c) {
  v2_line((int)X(x0), (int)Y(y0), (int)X(x1), (int)Y(y1), S > .7f ? 2 : 1, c);
}

/* eyes and mouth, by mood */
enum { M_NORMAL, M_HAPPY, M_SAD, M_SLEEP, M_EAT, M_SICK, M_ANGRY, M_DEAD };
static void eye(float x, float y, float r, int mood, bool blink) {
  color_t ink = OUT;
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
    D(x + lx, y, r, r * 1.2f, 0x1A1018);
    D(x + lx - r * .35f, y - r * .4f, r * .38f, r * .38f, 0xFFFFFF);
    D(x + lx + r * .3f, y + r * .35f, r * .18f, r * .18f, 0xFFFFFF);
    if (mood == M_SAD || mood == M_SICK) L(x - r, y - r * 1.9f, x + r, y - r * 1.4f, ink);
    if (mood == M_ANGRY) L(x - r, y - r * 1.4f, x + r, y - r * 1.9f, ink);
  }
}
static void mouth(float x, float y, float w, int mood, uint32_t t) {
  color_t ink = OUT;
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
}

static void axolotl(int mood, uint32_t t, bool blink, bool baby) {
  const uint32_t body = 0xFFA6C9, belly = 0xFFD9E8, gill = 0xE24F8A, cheek = 0xFF6FA0;
  float wig = sinf((float)t / 260.f) * 3;
  E(25, -15 + wig * .5f, 19, 7, body);           /* tail */
  D(29, -18 + wig * .5f, 14, 2.4f, belly);        /* its fin */
  E(-14, -5, 6, 5, body), E(14, -5, 6, 5, body);  /* legs */
  E(0, -22, 21, 17, body);
  D(0, -18, 12, 10, belly);
  for (int side = -1; side <= 1; side += 2)       /* three fronds of gills a side */
    for (int k = 0; k < 3; k++) {
      float a = (-38.f + 38.f * (float)k) * 3.14159f / 180.f + sinf((float)t / 300.f + (float)k) * .12f;
      float dx = cosf(a) * (float)side, dy = -sinf(a);
      for (int j = 0; j < 4; j++) {
        float r = 6.2f - (float)j * 1.2f;
        E((float)side * 29 + dx * (6 + (float)j * 6.5f), -60 + dy * (6 + (float)j * 6.5f), r, r,
          j == 3 ? 0xFF86B6 : gill);
      }
    }
  E(0, -56, 35, 25, body);
  D(0, -72, 20, 5, 0xFFC0D8); /* a light on the head */
  D(-6, -70, 2.2f, 2.2f, 0xE88AB0), D(7, -73, 1.8f, 1.8f, 0xE88AB0), D(15, -67, 1.6f, 1.6f, 0xE88AB0);
  D(-21, -48, 6, 3.4f, cheek), D(21, -48, 6, 3.4f, cheek);
  float er = baby ? 5.4f : 4.6f;
  eye(-13, -58, er, mood, blink), eye(13, -58, er, mood, blink);
  mouth(0, -47, 12, mood, t);
}

static void dragon(int mood, uint32_t t, bool blink, bool baby) {
  const uint32_t body = 0x4FC46A, belly = 0xF4E3A1, wing = 0x9A6BE0, wing2 = 0xC9A8F5, horn = 0xFFF1D0,
                 spike = 0xFF8A3D;
  float flap = sinf((float)t / 180.f) * (baby ? 4 : 8), wag = sinf((float)t / 300.f) * 3;
  for (int side = -1; side <= 1; side += 2) {   /* wings, behind */
    float sd = (float)side;
    T(sd * 8, -40, sd * (baby ? 34 : 50), -72 + flap, sd * 40, -26 + flap * .5f, wing);
    DT(sd * 12, -38, sd * (baby ? 30 : 44), -64 + flap, sd * 34, -30 + flap * .5f, wing2);
  }
  T(8, -12, 10, -30, 44, -8 + wag, body);       /* tail */
  T(40, -8 + wag, 52, -18 + wag, 51, -1 + wag, spike);
  E(-13, -5, 7, 6, body), E(13, -5, 7, 6, body);
  E(0, -24, 21, 20, body);
  D(0, -20, 12, 14, belly);
  for (int i = 0; i < 3; i++) D(0, -28 + (float)i * 6, 9 - (float)i, .9f, 0xD9C27A);
  E(-18, -27, 5, 6, body), E(18, -27, 5, 6, body); /* arms */
  float hl = baby ? 0 : 6;
  T(-15, -74, -6, -78, -21, -92 - hl, horn), T(15, -74, 6, -78, 21, -92 - hl, horn);
  T(-4, -80, 4, -80, 0, -90, spike);
  E(0, -58, 30, 24, body);
  D(0, -72, 16, 4, 0x7BD98F);
  E(0, -47, 17, 10.5f, 0x7FD892);              /* snout */
  D(-5, -49, 1.6f, 1.6f, 0x24602F), D(5, -49, 1.6f, 1.6f, 0x24602F);
  D(-22, -52, 5, 3, 0xFF8FA6), D(22, -52, 5, 3, 0xFF8FA6);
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
  const uint32_t body = 0xF2892E, white = 0xFFF3E3, dark = 0x3B2A22, inner = 0xFFC79E;
  float wag = sinf((float)t / 220.f) * 5;
  E(24, -18, 11, 11, body);                    /* tail */
  E(33 + wag * .4f, -38, 12, 21, body);
  E(36 + wag * .6f, -56, 8, 8, white);
  E(-11, -5, 6, 6, dark), E(11, -5, 6, 6, dark);
  E(0, -23, 19, 18, body);
  D(0, -25, 10, 13, white);
  float ear = mood == M_SAD || mood == M_SICK ? 8 : 0, el = baby ? 6 : 0;
  for (int side = -1; side <= 1; side += 2) {
    float sd = (float)side;
    T(sd * 28, -62, sd * 8, -74, sd * (24 + ear), -100 + el + ear, body);
    DT(sd * 22, -68, sd * 12, -73, sd * (22 + ear), -92 + el + ear, inner);
    DT(sd * (25 + ear * .9f), -92 + el + ear, sd * (19 + ear * .9f), -93 + el + ear, sd * (24 + ear), -100 + el + ear,
       dark);
  }
  E(0, -56, 31, 23, body);
  D(-14, -47, 16, 10, white), D(14, -47, 16, 10, white);
  D(0, -44, 10, 7, white);
  D(0, -50, 4, 3, dark);
  float er = baby ? 5.2f : 4.4f;
  eye(-12, -59, er, mood, blink), eye(12, -59, er, mood, blink);
  mouth(0, -43, 9, mood, t);
}

static void egg(uint32_t t) {
  float k = (float)P.egg_ms / (float)EGG_MS, wob = sinf((float)t / (k > .6f ? 70.f : 160.f)) * (1 + 3 * k);
  PX += wob;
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

/* the pet at (x, ground) */
static void draw_pet(float x, float ground, int dir) {
  uint32_t t = A.t;
  PX = x, PY = ground, DIR = dir;
  S = P.stage == ST_BABY ? .55f : P.stage == ST_CHILD ? .78f : 1.f;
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
  ell(PX, ground + 1, 26 * S, 4, RGB(0, 0, 0), 120);
  bool baby = P.stage == ST_BABY;
  if (P.species == SP_AXOLOTL) axolotl(mood, t, blink, baby);
  else if (P.species == SP_DRAGON) dragon(mood, t, blink, baby);
  else fox(mood, t, blink, baby);
  if (majestic()) { /* a crown for the well-raised adults */
    float cy = -84 - (P.species == SP_FOX ? 16 : P.species == SP_DRAGON ? 14 : 0);
    T(-10, cy, 10, cy, 0, cy - 2, 0xFFD23A);
    DT(-10, cy, -6, cy - 9, -3, cy, 0xFFD23A), DT(-3, cy, 0, cy - 11, 3, cy, 0xFFD23A), DT(3, cy, 6, cy - 9, 10, cy, 0xFFD23A);
    D(0, cy - 4, 1.5f, 1.5f, 0xE24F8A);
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

static void room_scene(void *ctx) {
  (void)ctx;
  const sti_palette_t *p = sti_palette();
  bool night = P.asleep && P.stage != ST_DEAD;
  v2_background();
  /* the room: a floor, a window, at night the lights are off */
  if (gfx_y1 > ROOM_Y && gfx_y0 < GROUND + 6) {
    int wx = 236, wy = ROOM_Y + 10;
    gfx_rrect_outline(wx, wy, 56, 40, 4, 1, p->line, 256);
    gfx_fill(wx + 28, wy + 1, 1, 38, p->line);
    gfx_fill(wx + 1, wy + 20, 54, 1, p->line);
    if (night) {
      gfx_circle(wx + 14, wy + 11, 5, C(0xFFF1C0), 256);
      gfx_circle(wx + 16, wy + 10, 4, RGB(0, 0, 0), 256);
      gfx_fill(wx + 40, wy + 8, 1, 1, C(0xFFFFFF)), gfx_fill(wx + 46, wy + 28, 1, 1, C(0xFFFFFF));
      gfx_fill(wx + 10, wy + 30, 1, 1, C(0xFFFFFF));
    } else {
      gfx_circle(wx + 42, wy + 12, 5, C(0xFFD23A), 200);
    }
  }
  if (gfx_y1 > GROUND && gfx_y0 < GROUND + 6) {
    gfx_fill(10, GROUND + 1, SCREEN_W - 20, 1, p->line);
    for (int x = 16; x < SCREEN_W - 16; x += 22) gfx_fill(x, GROUND + 4, 10, 1, p->panel);
  }
  for (int i = 0; i < P.poops && P.stage != ST_DEAD; i++) poop(i < 2 ? 30 + i * 26 : SCREEN_W - 40 - (i - 2) * 26);
  int look = A.game_look ? A.game_look : A.dir;
  draw_pet(A.x, GROUND, look);
  /* the night: everything dimmed, the pet included */
  if (night) gfx_fill_alpha(0, ROOM_Y, SCREEN_W, GROUND + 6 - ROOM_Y, RGB(0, 0, 20), 120);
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
  if (A.msg[0] && (int32_t)(A.msg_until - A.t) > 0 && gfx_y1 > ROOM_Y + 2 && gfx_y0 < ROOM_Y + 22)
    bubble_text(SCREEN_W / 2, ROOM_Y + 2, A.msg, p);
  /* the actions: 2 rows of 4 */
  if (gfx_y1 > 184) {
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
  if (P.stage != ST_EGG && P.stage != ST_DEAD && !P.asleep && A.fx == FX_NONE && !A.game_look) {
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
      if (c == 0) P.stat[S_HUNGER] += 35, P.weight += 1, effect(FX_EAT);
      else P.stat[S_HUNGER] += 8, P.stat[S_HAPPY] += 15, P.weight += 2, P.snacks++, effect(FX_SNACK);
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
        P.stat[S_HAPPY] += score >= 3 ? 30 : 10;
        o = v2_put(l, score >= 3 ? "Bravo ! " : "Perdu... ");
      } else {
        P.stat[S_HAPPY] += 5 + 3 * score;
        P.stat[S_HUNGER] += score;
        o = v2_put(l, "Fruits attrapes : ");
      }
      o = v2_put_uint(o, (uint32_t)score);
      if (c == 0) v2_put(o, "/5");
      P.stat[S_ENERGY] -= 8;
      if (P.weight > 1) P.weight -= 1;
      effect(FX_LOVE);
      say(l, 2500);
      break;
    }
    case B_WASH:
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
        say("Gueri !", 1600);
      }
      break;
    case B_SCOLD:
      effect(FX_SCOLD);
      if (P.caprice) {
        P.caprice = 0, P.discipline += 25;
        say("Il a compris la lecon", 1800);
      } else {
        P.stat[S_HAPPY] -= 10;
        say("Il ne meritait pas ca...", 1800);
      }
      break;
    case B_STATE:
      return page_state();
    case B_OPTIONS: {
      static const char *const items[] = {"Renommer", "Nouvel oeuf"};
      int c = popup("Options", items, P.stage == ST_EGG ? 1 + 1 : 2);
      if (c < 0) return c;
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
