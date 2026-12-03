#define _GNU_SOURCE
/* MZ userland — host tests of the shell as the userland runs it.
 *
 * The real launcher and V2 sources, compiled with STI_USERLAND=1 as in
 * userland/epsilon-src/epsilon/apps/mz/Makefile, driven through
 * sti_ul_run() (the entry the Epsilon userland calls) with scripted keys on
 * the mock EADK (mock.c). The host side (apps/mz/host.cpp) is replaced by
 * the sti_host_* functions below: a list of Epsilon apps and installed apps.
 *
 * Build and run: make -C firmware/v2 test-userland */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <eadk.h>
#include "mz.h"
#include "mz_v2.h"
#include "sti_userland.h"
#include "mock.h"

static int passed, failed;
#define CHECK(c)                                                      \
  do {                                                                \
    if (c) passed++;                                                  \
    else {                                                            \
      failed++;                                                       \
      printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);           \
    }                                                                 \
  } while (0)

/* ------------------------------------------------------------------ host */
static const char *const builtin[] = {"Calculs", "Grapheur", "Python", "Statistiques", "Probabilites",
                                      "Inference", "Equations", "Suites", "Regressions", "Elements",
                                      "Finance", "Parametres"};
#define N_BUILTIN 12
static bool exam;
static bool demo_exam_led;
static bool demo_exam_led_was_enabled;
int sti_host_builtin_count(void) { return N_BUILTIN; }
const char *sti_host_builtin_name(int i) { return i >= 0 && i < N_BUILTIN ? builtin[i] : "?"; }
bool sti_host_builtin_allowed(int i) { return i >= 0 && i < N_BUILTIN && !(exam && i == 2); }
void sti_host_demo_exam_led(bool enabled) { demo_exam_led = enabled; if (enabled) demo_exam_led_was_enabled = true; }
int sti_host_builtin_settings(void) { return N_BUILTIN - 1; }
const void *sti_host_userland_header(void) { return 0; }

/* installed apps (the slot's app area) */
static void app_snake(void) {}
static void app_tetris(void) {}
static void app_matrices(void) {}
static void app_aelyx(void) {}
static void app_stmg(void) {}
static void app_personal(void) {}
static int n_apps;
int mock_apps_scan(sti_app_t *out, int max) {
  static const sti_app_t all[] = {{"Snake", app_snake, 20000}, {"Tetris", app_tetris, 30000},
                                  {"Matrices-v4", app_matrices, 90000}, {"Aelyx IA", app_aelyx, 80000},
                                  {"STMG IA", app_stmg, 75000}, {"Mes notes", app_personal, 12000}};
  int n = n_apps < max ? n_apps : max;
  for (int i = 0; i < n; i++) out[i] = all[i];
  return n;
}

/* ------------------------------------------------------------------ shell */
static uint8_t arena[150 * 1024];
static bool g_lock, g_returning;
static sti_ul_request_t req;
static int run_shell(void) {
  sti_ul_run(arena, sizeof arena, g_lock, g_returning, &req);
  return req.kind;
}
/* runs the shell over the script; returns the request, or -1 if the shell was still running */
static int shell(bool lock) {
  g_lock = lock;
  memset(&req, 0, sizeof req);
  int r = -1;
  if (mock_run(run_shell, &r)) return -1;
  return r;
}

static void fresh(void) {
  mock_fs_reset();
  sti_v2_load();
  sti_load();
  g_returning = false;
}

/* opens the Tamagotchi on a save and takes its picture */
static void tama_shot(const char *file, const char *name) {
  fresh();
  np_file_write("mztama2.py", file, (uint32_t)strlen(file));
  script_reset();
  wait_ms(150);
  key(eadk_key_down);
  key(eadk_key_ok);
  wait_ms(1200);
  snap(name);
  key(eadk_key_back);
  wait_ms(200);
  CHECK(shell(false) == -1);
}

int main(int argc, char **argv) {
  if (argc > 1) mock_set_snap_dir(argv[1]);

  printf("userland: home screen is the shell, Back and Home do not leave it\n");
  fresh();
  n_apps = 4;
  script_reset();
  wait_ms(150);
  wait_ms(400);
  snap("ul_home");
  key(eadk_key_back);
  key(eadk_key_home);
  wait_ms(200);
  CHECK(shell(false) == -1);

  printf("userland: Calculatrice opens an Epsilon app\n");
  fresh();
  script_reset();
  wait_ms(150);
  wait_ms(300);
  key(eadk_key_ok); /* Calculatrice is the first cell */
  wait_ms(200);
  snap("ul_maths");
  key(eadk_key_down);
  key(eadk_key_ok);
  CHECK(shell(false) == STI_UL_BUILTIN);
  CHECK(req.index == 1);

  printf("userland: digits in Calculatrice (no Epsilon grid any more), exam mode\n");
  script_reset();
  wait_ms(150);
  key(eadk_key_ok);
  wait_ms(150);
  key(eadk_key_three);
  CHECK(shell(false) == STI_UL_BUILTIN && req.index == 2);
  script_reset();
  wait_ms(150);
  key(eadk_key_ok);
  wait_ms(150);
  key(eadk_key_up); /* wraps to the last row: Parametres, not a grid */
  key(eadk_key_ok);
  CHECK(shell(false) == STI_UL_BUILTIN && req.index == N_BUILTIN - 1);
  exam = true;
  script_reset();
  wait_ms(150);
  key(eadk_key_ok);
  wait_ms(150);
  key(eadk_key_three); /* Python is disabled by the test exam mode. */
  wait_ms(200);
  snap("ul_exam_refused");
  CHECK(shell(false) == -1);
  exam = false;

  printf("userland: Jeux opens MZ Play's terminal (the installed games, not the AI apps)\n");
  fresh();
  script_reset();
  wait_ms(150);
  wait_ms(200);
  key(eadk_key_right); /* Jeux */
  key(eadk_key_ok);
  wait_ms(1400); /* (the code rain) */
  snap("ul_games");
  key(eadk_key_down); /* Tetris */
  key(eadk_key_ok);   /* sudo ./tetris.exe */
  wait_ms(1900);
  CHECK(shell(false) == STI_UL_EXTERNAL && req.entry == app_tetris);
  CHECK(sti_v2_env() == STI_ENV_OS); /* leaving the game: MZ's main menu */

  printf("userland: favourites of installed games, saved\n");
  fresh();
  script_reset();
  wait_ms(150);
  key(eadk_key_right); /* Jeux: the terminal */
  key(eadk_key_ok);
  wait_ms(1400);
  key(eadk_key_shift); /* Snake */
  key(eadk_key_back);  /* MZ's home */
  wait_ms(300);
  snap("ul_back_from_games"); /* the cursor is still on Jeux */
  key(eadk_key_right); /* Favoris */
  key(eadk_key_ok);
  wait_ms(200);
  snap("ul_favorites");
  key(eadk_key_ok);
  CHECK(shell(false) == STI_UL_EXTERNAL && req.entry == app_snake);
  {
    uint32_t n = 0;
    const uint8_t *d = np_file_read("mzosplay.py", &n);
    CHECK(d && memmem(d, n, "A=\"", 3));
  }
  sti_load(); /* the favourite comes back from the file */
  CHECK(sti_count_games(true) == 1);
  CHECK(sti_count_games(false) == 2);
  /* leaving the game: back on MZ's home screen */
  g_returning = true;
  script_reset();
  wait_ms(400);
  snap("ul_after_fav_game");
  CHECK(shell(false) == -1);
  CHECK(sti_v2_env() == STI_ENV_OS);
  g_returning = false;

  printf("userland: Tamagotchi in place of My Apps: the egg hatches, care, games, three pets\n");
  fresh();
  script_reset();
  wait_ms(150);
  key(eadk_key_down); /* Tamagotchi, directly below the first cell */
  wait_ms(200);
  snap("ul_home_tama");
  key(eadk_key_ok);
  wait_ms(1500);
  snap("ul_tama_egg");
  key(eadk_key_ok); /* Manger: not before it hatches */
  wait_ms(17000);
  snap("ul_tama_egg_cracks");
  wait_ms(2500);
  snap("ul_tama_hatch");
  wait_ms(3000);
  key(eadk_key_ok); /* Manger */
  wait_ms(200);
  snap("ul_tama_eat_menu");
  key(eadk_key_down);
  key(eadk_key_ok); /* Friandise */
  wait_ms(700);
  snap("ul_tama_eating");
  wait_ms(1500);
  key(eadk_key_right); /* Jouer: the games */
  key(eadk_key_ok);
  wait_ms(200);
  snap("ul_tama_games");
  key(eadk_key_ok); /* Gauche ou droite */
  wait_ms(300);
  snap("ul_tama_game_side");
  for (int i = 0; i < 5; i++) {
    key(eadk_key_left);
    wait_ms(1300);
  }
  wait_ms(500);
  snap("ul_tama_after_game");
  key(eadk_key_ok);
  key(eadk_key_right);
  key(eadk_key_ok); /* Attrape-fruits */
  key_hold(eadk_key_right, 1200);
  wait_ms(2000);
  snap("ul_tama_game_catch");
  wait_ms(18000);
  key(eadk_key_right); /* Laver */
  key(eadk_key_ok);
  wait_ms(500);
  snap("ul_tama_wash");
  key_n(eadk_key_right, 4); /* Etat */
  key(eadk_key_ok);
  wait_ms(200);
  snap("ul_tama_state");
  key(eadk_key_back);
  key(eadk_key_back); /* MZ's home: saved */
  wait_ms(300);
  CHECK(shell(false) == -1);
  {
    uint32_t n = 0;
    const char *c = (const char *)np_file_read("mztama2.py", &n);
    CHECK(c && n == 480 && strstr(c, "V=1") && strstr(c, "\nG=1") && strstr(c, "J=1") && strstr(c, "G0=") && strstr(c, "G1="));
  }

  /* the three pets at each stage, a sick one at night, a majestic adult, and a lost one */
  {
    static const char *const files[] = {
        "V=1\nS=0\nG=1\nA=10\nN=\"Axolo\"\n",          "V=1\nS=1\nG=1\nA=10\n",
        "V=1\nS=2\nG=1\nA=10\n",                         "V=1\nS=0\nG=2\nA=100\nP=2\n",
        "V=1\nS=1\nG=2\nA=100\nK=1\nQ=2\n",              "V=1\nS=2\nG=2\nA=100\n1=100\n",
        "V=1\nS=0\nG=3\nA=500\nM=0\n1=1000\n",          "V=1\nS=1\nG=3\nA=500\nM=5\n1=1000\n",
        "V=1\nS=2\nG=3\nA=500\nM=0\nZ=1\n2=300\n",     "V=1\nS=2\nG=4\nN=\"Roukie\"\n",
    };
    static const char *const names[] = {"ul_tama_axolotl_baby", "ul_tama_dragon_baby",  "ul_tama_fox_baby",
                                        "ul_tama_axolotl_child", "ul_tama_dragon_child_sick", "ul_tama_fox_child",
                                        "ul_tama_axolotl_adult", "ul_tama_dragon_adult", "ul_tama_fox_adult_sleep",
                                        "ul_tama_lost"};
    for (int i = 0; i < 10; i++) {
      fresh();
      np_file_write("mztama2.py", files[i], (uint32_t)strlen(files[i]));
      script_reset();
      wait_ms(150);
      key(eadk_key_down);
      key(eadk_key_ok);
      wait_ms(1200);
      snap(names[i]);
      if (i == 9) { /* OK: a new egg, the next generation */
        key(eadk_key_ok);
        wait_ms(300);
        snap("ul_tama_new_egg");
      }
      key(eadk_key_back);
      wait_ms(200);
      CHECK(shell(false) == -1);
    }
    uint32_t n = 0;
    const char *c = (const char *)np_file_read("mztama2.py", &n);
    CHECK(c && strstr(c, "\nG=0") && strstr(c, "R=2"));
  }

  printf("userland: Tamagotchi, an egg for each species, the dragon's styles, black and white, cosmetics\n");
  {
    static const char *const looks[][2] = {
        {"V=1\nS=0\nG=0\nE=5000\n", "ul_tama_egg_axolotl"},
        {"V=1\nS=1\nG=0\nE=12000\n", "ul_tama_egg_dragon"},
        {"V=1\nS=2\nG=0\nE=17000\n", "ul_tama_egg_fox"},
        {"V=1\nS=1\nG=0\nE=5000\nX=1\nY=3\n", "ul_tama_egg_dragon_real"},
        {"V=1\nS=1\nG=3\nA=500\nM=5\nDS=1\n", "ul_tama_dragon_spiky"},
        {"V=1\nS=1\nG=3\nA=500\nM=5\nDS=2\n", "ul_tama_dragon_oriental"},
        {"V=1\nS=1\nG=3\nA=500\nM=5\nDS=3\nY=2\n", "ul_tama_dragon_crystal"},
        {"V=1\nS=1\nG=3\nA=500\nM=5\nDS=1\nX=1\nY=1\n", "ul_tama_dragon_spiky_real"},
        {"V=1\nS=1\nG=3\nA=500\nM=5\nDS=2\nX=1\nY=4\n", "ul_tama_dragon_oriental_real"},
        {"V=1\nS=1\nG=2\nA=100\nDS=3\nX=1\n", "ul_tama_dragon_crystal_real"},
        {"V=1\nS=0\nG=3\nA=500\nM=5\nY=5\n", "ul_tama_black_axolotl"},
        {"V=1\nS=1\nG=3\nA=500\nM=5\nY=6\n", "ul_tama_white_dragon"},
        {"V=1\nS=2\nG=3\nA=500\nM=5\nY=7\n", "ul_tama_pie_fox"},
        {"V=1\nS=2\nG=3\nA=500\nM=5\nY=5\nX=1\n", "ul_tama_black_fox_real"},
        {"V=1\nS=0\nG=3\nA=500\nM=5\nNB=1\nAH=7\nO=2\n", "ul_tama_mono"},
        {"V=1\nS=2\nG=3\nA=500\nM=5\nAH=5\nAF=2\nAN=4\nO=5\nF=9\n", "ul_tama_wear_1"},
        {"V=1\nS=0\nG=3\nA=500\nM=5\nAH=6\nAF=4\nAN=2\nO=6\nF=6\n", "ul_tama_wear_2"},
        {"V=1\nS=1\nG=3\nA=500\nM=5\nAH=8\nAF=5\nAN=5\nO=7\nF=8\n", "ul_tama_wear_3"},
        {"V=1\nS=2\nG=3\nA=500\nM=5\nAH=9\nAF=6\nAN=3\nO=8\nF=5\nX=1\n", "ul_tama_wear_4"},
        {"V=1\nS=0\nG=3\nA=500\nM=5\nAH=10\nAF=3\nAN=6\nO=5\nF=7\nX=1\n", "ul_tama_wear_5"},
        {"V=1\nS=1\nG=3\nA=500\nM=5\nAH=1\nAF=1\nAN=1\nO=6\nX=1\nDS=2\n", "ul_tama_wear_6"},
        {"V=1\nS=2\nG=3\nA=500\nM=5\nZ=1\n2=300\nO=8\n", "ul_tama_forest_night"},
    };
    for (int i = 0; i < (int)(sizeof looks / sizeof looks[0]); i++) tama_shot(looks[i][0], looks[i][1]);
  }

  printf("userland: Tamagotchi, Personnaliser: themes, colours, black and white, the dragon's style, what it wears\n");
  fresh();
  {
    const char *f = "V=1\nS=2\nG=3\nA=500\nM=5\nI=1073741823\nI2=1023\n";
    np_file_write("mztama2.py", f, (uint32_t)strlen(f));
  }
  script_reset();
  wait_ms(150);
  key(eadk_key_down);
  key(eadk_key_ok);
  wait_ms(300);
  key(eadk_key_down); /* Options, the last button */
  key(eadk_key_ok);
  key(eadk_key_ok); /* Personnaliser */
  wait_ms(200);
  snap("ul_tama_custom");
  key(eadk_key_right); /* Realiste */
  key(eadk_key_down);
  key(eadk_key_right); /* Arctique */
  key_n(eadk_key_down, 2);
  key_n(eadk_key_right, 2); /* Tete: Fleur */
  key(eadk_key_down);
  key(eadk_key_right); /* Visage: Lunettes */
  key(eadk_key_down);
  key_n(eadk_key_right, 4); /* Cou: Cape */
  key(eadk_key_down);
  key_n(eadk_key_right, 5); /* Decor: Neige */
  key(eadk_key_down);
  key_n(eadk_key_right, 6); /* Meuble: Aquarium */
  wait_ms(300);
  snap("ul_tama_custom_real");
  key(eadk_key_back);
  key(eadk_key_back);
  wait_ms(200);
  CHECK(shell(false) == -1);
  {
    const char *c = (const char *)np_file_read("mztama2.py", &(uint32_t){0});
    CHECK(c && strstr(c, "X=1\n") && strstr(c, "Y=1\n") && strstr(c, "AH=2\n") && strstr(c, "AF=1\n") &&
          strstr(c, "AN=4\n") && strstr(c, "O=5\n") && strstr(c, "F=6\n"));
  }
  fresh(); /* a dragon: its style; black and white */
  {
    const char *f = "V=1\nS=1\nG=3\nA=500\nM=5\nDS=0\nI=0\n";
    np_file_write("mztama2.py", f, (uint32_t)strlen(f));
  }
  script_reset();
  wait_ms(150);
  key(eadk_key_down);
  key(eadk_key_ok);
  wait_ms(300);
  key(eadk_key_down);
  key(eadk_key_ok);
  key(eadk_key_ok);
  key_n(eadk_key_down, 3);
  key(eadk_key_right); /* Style: Epineux */
  key(eadk_key_up);
  key(eadk_key_right); /* Noir et blanc */
  key_n(eadk_key_down, 4);
  key(eadk_key_right); /* Cou: not bought, it stays Aucun */
  wait_ms(300);
  snap("ul_tama_custom_dragon");
  key(eadk_key_ok);
  key(eadk_key_back);
  wait_ms(200);
  CHECK(shell(false) == -1);
  {
    const char *c = (const char *)np_file_read("mztama2.py", &(uint32_t){0});
    CHECK(c && strstr(c, "DS=1\n") && strstr(c, "NB=1\n") && strstr(c, "AN=0\n"));
  }

  printf("userland: Tamagotchi, the new games: Saut, Memoire, Gobelets, Chifoumi, Reflexe, Plus ou moins\n");
  fresh();
  {
    const char *f = "V=1\nS=0\nG=3\nA=500\nM=5\n2=1000\nG4=3\n";
    np_file_write("mztama2.py", f, (uint32_t)strlen(f));
  }
  script_reset();
  wait_ms(150);
  key(eadk_key_down);
  key(eadk_key_ok);
  wait_ms(300);
  key(eadk_key_right); /* Jouer */
  key(eadk_key_ok);
  key(eadk_key_down); /* Saut */
  wait_ms(200);
  snap("ul_tama_games_jump");
  key(eadk_key_ok);
  wait_ms(1400);
  key(eadk_key_ok); /* a jump */
  wait_ms(150);
  snap("ul_tama_game_jump");
  key(eadk_key_back); /* abandoned */
  wait_ms(300);
  key(eadk_key_ok);
  key(eadk_key_right); /* Memoire */
  key(eadk_key_ok);
  wait_ms(900);
  snap("ul_tama_game_simon");
  wait_ms(800);
  key(eadk_key_back);
  wait_ms(300);
  key(eadk_key_ok);
  key(eadk_key_left);
  key(eadk_key_down); /* Gobelets */
  key(eadk_key_ok);
  wait_ms(1200);
  snap("ul_tama_game_cups");
  wait_ms(1500);
  snap("ul_tama_game_cups_mix");
  wait_ms(2500);
  key(eadk_key_right);
  wait_ms(200);
  snap("ul_tama_game_cups_choose");
  key(eadk_key_back);
  wait_ms(300);
  key(eadk_key_ok);
  key(eadk_key_right); /* Chifoumi */
  key(eadk_key_ok);
  wait_ms(300);
  snap("ul_tama_game_rps");
  key(eadk_key_ok);
  wait_ms(500);
  snap("ul_tama_game_rps_reveal");
  wait_ms(1500);
  key(eadk_key_back);
  wait_ms(300);
  key(eadk_key_ok);
  key(eadk_key_down);
  key(eadk_key_left); /* Reflexe */
  key(eadk_key_ok);
  wait_ms(2400);
  snap("ul_tama_game_reflex");
  key(eadk_key_back);
  wait_ms(300);
  key(eadk_key_ok);
  key(eadk_key_right); /* Plus ou moins */
  key(eadk_key_ok);
  wait_ms(300);
  key_n(eadk_key_right, 2);
  key(eadk_key_ok);
  wait_ms(400);
  snap("ul_tama_game_guess");
  key(eadk_key_back);
  wait_ms(300);
  snap("ul_tama_game_abandoned");
  key(eadk_key_back);
  wait_ms(200);
  CHECK(shell(false) == -1);
  {
    const char *c = (const char *)np_file_read("mztama2.py", &(uint32_t){0});
    CHECK(c && strstr(c, "G4=3\n") && strstr(c, "G2=0\n")); /* the records stay; abandoned games count for nothing */
  }

  printf("userland: Tamagotchi, the Boutique: departments, coins earned by caring, items bought and worn\n");
  fresh();
  {
    const char *f = "V=1\nS=1\nG=3\nA=500\nM=5\n$=70\nI=0\n0=200\n3=300\nP=2\n";
    np_file_write("mztama2.py", f, (uint32_t)strlen(f));
  }
  script_reset();
  wait_ms(150);
  key(eadk_key_down);
  key(eadk_key_ok);
  wait_ms(300);
  key(eadk_key_ok); /* Manger, Repas: +2 (it is hungry) */
  key(eadk_key_ok);
  wait_ms(400);
  snap("ul_tama_coins_earned");
  wait_ms(1800);
  key_n(eadk_key_right, 2); /* Laver: +3 +2 droppings */
  key(eadk_key_ok);
  wait_ms(1800);
  key_n(eadk_key_right, 5); /* Boutique */
  wait_ms(200);
  snap("ul_tama_buttons_shop");
  key(eadk_key_ok);
  wait_ms(300);
  snap("ul_tama_shop");
  key_n(eadk_key_down, 2); /* Haut-de-forme, 60 */
  key(eadk_key_ok);
  wait_ms(400);
  snap("ul_tama_shop_bought");
  key(eadk_key_down); /* Couronne, 120: too dear */
  key(eadk_key_ok);
  wait_ms(300);
  snap("ul_tama_shop_too_dear");
  key(eadk_key_right); /* Visage */
  wait_ms(300);
  snap("ul_tama_shop_face");
  key_n(eadk_key_right, 2); /* Decors */
  key(eadk_key_down); /* Plage, tried on */
  wait_ms(300);
  snap("ul_tama_shop_try_beach");
  key(eadk_key_right); /* Meubles: the Plante is on sale today */
  wait_ms(300);
  snap("ul_tama_shop_furniture");
  key(eadk_key_back);
  wait_ms(300);
  snap("ul_tama_shop_after");
  key(eadk_key_back);
  wait_ms(200);
  CHECK(shell(false) == -1);
  {
    const char *c = (const char *)np_file_read("mztama2.py", &(uint32_t){0});
    CHECK(c && strstr(c, "$=17\n") && strstr(c, "I=16\n") && strstr(c, "AH=3\n") && strstr(c, "O=0\n") && strstr(c, "F=0\n"));
  }

  printf("userland: Tamagotchi keeps everything after quitting, even if a record cannot change size\n");
  {
    extern bool mock_fs_strict;
    mock_fs_strict = true;
    uint32_t n = 0;
    np_file_read("mztama2.py", &n);
    CHECK(n == 480);
    script_reset();
    wait_ms(150);
    key(eadk_key_down);
    key(eadk_key_ok); /* back in: Manger, a snack */
    wait_ms(300);
    key(eadk_key_ok);
    key(eadk_key_down);
    key(eadk_key_ok);
    wait_ms(1500);
    key(eadk_key_back);
    wait_ms(200);
    CHECK(shell(false) == -1);
    const char *c = (const char *)np_file_read("mztama2.py", &n);
    CHECK(c && n == 480 && strstr(c, "I=16\n") && strstr(c, "AH=3\n") && !strstr(c, "$=17\n"));
    mock_fs_strict = false;
  }
  printf("userland: Tamagotchi picks up a save from before\n");
  fresh();
  {
    const char *f = "V=1\nS=1\nG=3\nA=700\n$=42\nI=3\nU=2\nN=\"Vieux\"\n";
    np_file_write("mztama.py", f, (uint32_t)strlen(f));
  }
  script_reset();
  wait_ms(150);
  key(eadk_key_down);
  key(eadk_key_ok);
  wait_ms(300);
  key(eadk_key_back);
  wait_ms(200);
  CHECK(shell(false) == -1);
  {
    const char *c = (const char *)np_file_read("mztama2.py", &(uint32_t){0});
    CHECK(c && strstr(c, "S=1\n") && strstr(c, "$=42\n") && strstr(c, "Vieux") && strstr(c, "AH=3\n") && strstr(c, "I=3\n"));
  }

  printf("userland: Intelligences contains all three IA choices\n");
  fresh();
  n_apps = 3;
  script_reset();
  wait_ms(150);
  key_n(eadk_key_right, 3);
  key(eadk_key_ok);
  CHECK(shell(false) == STI_UL_EXTERNAL && req.entry == app_matrices);
  n_apps = 6;
  script_reset();
  wait_ms(150);
  key_n(eadk_key_right, 3);
  key(eadk_key_ok);
  wait_ms(200);
  snap("ul_ai_list");
  key_n(eadk_key_down, 2);
  key(eadk_key_ok);
  CHECK(shell(false) == STI_UL_EXTERNAL && req.entry == app_stmg);
  n_apps = 2;
  script_reset();
  wait_ms(150);
  key_n(eadk_key_right, 3);
  key(eadk_key_ok);
  wait_ms(200);
  snap("ul_ai_none");
  CHECK(shell(false) == -1);

  printf("userland: Control Center opens the NumWorks settings\n");
  fresh();
  n_apps = 4;
  script_reset();
  wait_ms(150);
  key_n(eadk_key_down, 2); /* row 2: Terminal */
  key(eadk_key_right); /* Centre de controle */
  key(eadk_key_ok);
  wait_ms(150);
  key_n(eadk_key_down, 6); /* Parametres NumWorks */
  wait_ms(150);
  snap("ul_control_center");
  key(eadk_key_ok);
  CHECK(shell(false) == STI_UL_BUILTIN && req.index == N_BUILTIN - 1);

  printf("userland: double pi to MZ Play: the games in the terminal, sudo starts one\n");
  fresh();
  n_apps = 6;
  script_reset();
  wait_ms(150);
  key(eadk_key_pi);
  key(eadk_key_pi);
  wait_ms(600);
  wait_ms(800); /* (the code rain) */
  snap("ul_hacker");
  key(eadk_key_down); /* Tetris */
  wait_ms(300);
  snap("ul_hacker_tetris");
  key(eadk_key_ok);   /* sudo ./tetris.exe */
  wait_ms(1300);
  snap("ul_hacker_sudo");
  wait_ms(600);
  CHECK(shell(false) == STI_UL_EXTERNAL && req.entry == app_tetris);
  CHECK(sti_v2_env() == STI_ENV_OS); /* leaving the game: MZ's main menu */

  printf("userland: double pi to MZ Play, Toolbox: its Calculatrice card, and back\n");
  fresh();
  script_reset();
  wait_ms(150);
  key(eadk_key_pi);
  key(eadk_key_pi);
  wait_ms(400);
  key(eadk_key_toolbox); /* the cards of MZ Play */
  wait_ms(300);
  snap("ul_classic");
  key(eadk_key_ok); /* Calculatrice card */
  wait_ms(150);
  key(eadk_key_ok);
  CHECK(shell(false) == STI_UL_BUILTIN && req.index == 0);
  CHECK(sti_v2_env() == STI_ENV_CLASSIC);
  script_reset();
  wait_ms(150);
  key(eadk_key_back); /* the terminal's Back: MZ's home */
  wait_ms(300);
  snap("ul_back_to_os");
  CHECK(shell(false) == -1);
  CHECK(sti_v2_env() == STI_ENV_OS);

  printf("userland: the Hacker tile opens the fake hacker tools (visual only)\n");
  fresh();
  script_reset();
  wait_ms(150);
  key(eadk_key_down); /* Tamagotchi */
  key(eadk_key_down); /* Texte defilant */
  key_n(eadk_key_right, 3); /* MZ Tools */
  wait_ms(250);
  snap("ul_hacker_tile");
  key(eadk_key_ok);
  wait_ms(800);
  snap("ul_hacker_boot_open");
  wait_ms(1200);
  snap("ul_hacker_boot_left");
  wait_ms(1300);
  snap("ul_hacker_boot_right");
  wait_ms(2300);
  snap("ul_hacker_boot_text");
  wait_ms(2600);
  key(eadk_key_up); /* the colour row (the menu wraps) */
  key(eadk_key_right); /* Ambre */
  wait_ms(200);
  snap("ul_hacker_menu");
  key(eadk_key_down); /* Scanner Wi-Fi */
  key(eadk_key_ok);
  wait_ms(3000);
  key(eadk_key_down);
  wait_ms(200);
  snap("ul_hacker_wifi_choose");
  key(eadk_key_ok);
  wait_ms(3000);
  snap("ul_hacker_wifi_done");
  key(eadk_key_ok);
  key(eadk_key_down); /* Scan de ports */
  key(eadk_key_ok);
  wait_ms(300);
  snap("ul_hacker_ports_input");
  key(eadk_key_ok);
  wait_ms(4000);
  snap("ul_hacker_ports_done");
  key(eadk_key_ok);
  key(eadk_key_down); /* Craqueur */
  key(eadk_key_ok);
  key(eadk_key_ok); /* "admin" */
  key_n(eadk_key_seven, 6);
  wait_ms(700);
  snap("ul_hacker_crack");
  key(eadk_key_back);
  key_n(eadk_key_down, 2); /* Pare-feu */
  key(eadk_key_ok);
  wait_ms(400);
  key(eadk_key_ok);
  wait_ms(300);
  snap("ul_hacker_firewall");
  key(eadk_key_back);
  key(eadk_key_down); /* Mainframe */
  key(eadk_key_ok);
  key_n(eadk_key_four, 14);
  wait_ms(300);
  snap("ul_hacker_mainframe");
  key(eadk_key_back);
  key(eadk_key_down); /* Satellite */
  key(eadk_key_ok);
  wait_ms(300);
  snap("ul_hacker_sat");
  key(eadk_key_back);
  key(eadk_key_down); /* Animations */
  key(eadk_key_ok);
  wait_ms(200);
  snap("ul_hacker_anims");
  key(eadk_key_ok); /* Pluie Matrix */
  wait_ms(800);
  snap("ul_hacker_matrix");
  key(eadk_key_back); /* the list */
  key(eadk_key_down); /* Oeil MZ */
  key(eadk_key_ok);
  wait_ms(2500);
  snap("ul_hacker_anim_eye");
  key(eadk_key_back);
  key(eadk_key_down); /* Lycoris */
  key(eadk_key_ok);
  wait_ms(1200);
  snap("ul_lycoris_bloom");
  wait_ms(2500);
  snap("ul_lycoris_open");
  key(eadk_key_back);
  key(eadk_key_down); /* Radar */
  key(eadk_key_ok);
  wait_ms(1500);
  snap("ul_hacker_radar");
  key(eadk_key_back);
  key(eadk_key_down); /* Hyperespace */
  key(eadk_key_ok);
  wait_ms(1500);
  snap("ul_hacker_stars");
  key(eadk_key_back);
  key(eadk_key_down); /* Hexdump */
  key(eadk_key_ok);
  wait_ms(1500);
  snap("ul_hacker_hex");
  key(eadk_key_back); /* the list */
  key(eadk_key_back); /* the menu */
  key(eadk_key_back); /* MZ's home */
  wait_ms(300);
  CHECK(shell(false) == -1);
  {
    uint32_t n = 0;
    const char *c = (const char *)np_file_read("mzhack.py", &n);
    CHECK(c && strstr(c, "C=1"));
  }

  printf("userland: Classic exam mode is a non-restrictive demo with LED cleanup\n");
  fresh();
  demo_exam_led = false;
  demo_exam_led_was_enabled = false;
  script_reset();
  wait_ms(150);
  key(eadk_key_pi);
  key(eadk_key_pi);
  wait_ms(350);
  key(eadk_key_toolbox); /* the cards */
  wait_ms(300);
  key_n(eadk_key_right, 5); /* Mode examen */
  key(eadk_key_ok);
  wait_ms(900);
  snap("ul_classic_exam_demo");
  key(eadk_key_back);
  wait_ms(100);
  key(eadk_key_pi);
  key(eadk_key_pi);
  wait_ms(300);
  CHECK(shell(false) == -1);
  CHECK(demo_exam_led_was_enabled);
  CHECK(!demo_exam_led);
  CHECK(sti_v2_env() == STI_ENV_OS);

  printf("userland: lock screen cannot be skipped\n");
  fresh();
  char rec[STI_RECOVERY_LEN + 1];
  CHECK(sti_v2_pin_set("2580", rec));
  CHECK(sti_ul_pin_enabled());
  script_reset();
  wait_ms(150);
  wait_ms(200);
  snap("ul_locked");
  key(eadk_key_back);
  key(eadk_key_home);
  wait_ms(200);
  CHECK(shell(true) == -1);
  script_reset();
  wait_ms(150);
  key(eadk_key_two);
  key(eadk_key_five);
  key(eadk_key_eight);
  key(eadk_key_zero);
  key(eadk_key_ok);
  wait_ms(9000); /* PBKDF2 */
  snap("ul_unlocked");
  key(eadk_key_ok); /* then Calculatrice > Calculs */
  wait_ms(150);
  key(eadk_key_ok);
  CHECK(shell(true) == STI_UL_BUILTIN && req.index == 0);
  /* not locked again when coming back from an app */
  script_reset();
  wait_ms(150);
  key(eadk_key_ok);
  wait_ms(150);
  key(eadk_key_ok);
  CHECK(shell(false) == STI_UL_BUILTIN);

  printf("\n%d checks passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
