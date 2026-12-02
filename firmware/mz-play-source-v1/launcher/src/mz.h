/* MZ-Play : l'interface (accueil, listes, reglages) par-dessus le moteur de NumPlay. */
#ifndef MZ_H
#define MZ_H
#include "np.h"

/* Apps installees a cote de MZ-Play (gros jeux, emulateurs) : lues dans la zone des apps. */
typedef struct {
  const char *name;
  void (*entry)(void);
  uint32_t size;
  uint32_t start; /* where the app is in flash (0 in host tests) */
} sti_app_t;
#ifndef STI_PACK
#define STI_PACK 0 /* 1: MZ Play, the pack app (userland/tools/make_play_kit.py) */
#endif
#define STI_MAX_APPS 32
int sti_apps_scan(sti_app_t *out, int max);
/* Remet a neuf la RAM de l'app (apres une app lancee, ou np_session_end) */
void sti_reinit_ram(void);

/* Ce que l'accueil demande a main() */
enum { STI_QUIT = -2, STI_EXTERNAL = -3, STI_GRID = -4 };
/* MZ-OS userland: an Epsilon app to open, STI_BUILTIN_BASE - index */
#define STI_BUILTIN_BASE (-100)
extern void (*sti_external)(void);   /* l'app a lancer quand sti_home() rend STI_EXTERNAL */

void sti_load(void);                  /* reglages et favoris (mzosplay.py) */
/* un jeu de np_games a lancer, STI_QUIT ou STI_EXTERNAL. Ouvre l'accueil de
 * l'interface choisie : MZ-OS (nid d'abeilles, V2) ou MZ Classic. */
int sti_home(bool returning);

/* ---- partage avec la couche MZ-OS (firmware/v2) : un seul theme */
typedef struct {
  color_t bg, panel, line, text, dim, acc, acc2, dark;
  uint32_t bg888, top888, bottom888, acc888;
  bool light;
} sti_palette_t;
const sti_palette_t *sti_palette(void);
void sti_hacker_mode(bool on);   /* the hacker palette of MZ's apps (black, MZ Tools' colour) */
bool sti_hacker_mode_on(void);
uint32_t mz_tools_rgb(void);     /* hacktools.c: the colour chosen in MZ Tools (mzhack.py) */
void sti_apply_theme(void);           /* apres un changement de theme, de mode ou d'accent */
int sti_theme_count(void);
int sti_theme_get(void);
void sti_theme_set(int theme);        /* enregistre */
const char *sti_theme_name(int theme);
bool sti_light_get(void);
void sti_light_set(bool light);       /* enregistre */
/* les ecrans de MZ-Play, ouverts aussi depuis l'accueil MZ-OS :
 * un jeu, -1 (retour), STI_QUIT ou STI_EXTERNAL */
int sti_run_list(bool apps, bool favs);
/* the apps installed, and the games read in MZ Play, the pack app (-1: no pack installed) */
int sti_pack_info(int *pack_games);
/* MZ Play in the terminal (hacker.c): the games, their favourites, and opening one */
#define STI_HACKER_CARDS (-60) /* the terminal asks for the cards of MZ Play */
#define STI_HACKER_BACK (-61)  /* the cards go back to the terminal */
#define STI_HACKER_NONE (-62)  /* nothing to start */
/* The games in the terminal (hacker.c): in MZ (STI_USERLAND) the games installed and those of the MZ Play
 * pack app; in the pack app itself (STI_PACK) its own games. */
int sti_hacker_items(const char **names, bool *favs, int max);
bool sti_hacker_in_pack(int j);
const char *sti_hacker_sub(int j); /* the panel's second line, or NULL */
/* starts game j: a game index (STI_PACK), STI_EXTERNAL (sti_external set), or STI_HACKER_NONE */
int sti_hacker_open(int j);
void sti_hacker_fav(int j);
int sti_run_settings(void);
int sti_matrices_game(void);          /* l'IA Matrices, ou -1 */
int sti_count_games(bool favs);
int sti_count_apps(void);             /* apps installed in the app area */
#endif
