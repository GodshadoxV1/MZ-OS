/* MZ Play, the pack app (one app with its games, made by the installer from the STI2D-Play kit):
 * MZ lists its games in the Jeux and Favoris tabs and shares its favourites (mzplay.py). */
#ifndef PACK_H
#define PACK_H
#include <stdbool.h>
#include <stdint.h>

#define PACK_APP_NAME "MZ Play"
#define PACK_SAVE "mzplay.py"
#define PACK_MAX 40
/* the pack's carousel cards (4 since the Credits card was removed: make_play_kit.py) */
#define PACK_CARD_GAMES 1
#define PACK_CARD_FAV 2

/* A game of the pack, as addresses in the calculator's flash (strings of the pack). */
typedef struct {
  uint32_t id, title, tagline;
} pack_game_t;

/* The games of a pack linked at `base` (size bytes): the entries of its np_games table, found
 * by what they point to (the game's block starts with "NPG1" and ends with "PEND", its id,
 * title and tagline are strings of the pack). mem is the pack's bytes (on the calculator,
 * the flash itself: mem == (const uint8_t *)base). */
int pack_find_games(const uint8_t *mem, uint32_t base, uint32_t size, pack_game_t *out, int max);
/* a string of the pack, at address a */
const char *pack_str(const uint8_t *mem, uint32_t base, uint32_t a);

/* mzplay.py: "T=", "M=", "C=" (one digit each) and F="id,id". fav[k] is set for the games
 * (ids[k]) listed in F. */
void pack_parse_favs(const char *s, uint32_t n, const char *const *ids, int count, bool *fav);
/* The file, with these favourites and this card (-1: the file's own, else 1), and G="id" when
 * launch is a game's id: MZ Play (built with STI_PACK) starts that game at once. Returns its
 * length (first byte 0: Python's auto-import flag, as the pack writes it). */
int pack_write_save(char *out, int cap, const char *old, uint32_t old_n, int card,
                    const char *const *ids, int count, const bool *fav, const char *launch);
#endif
