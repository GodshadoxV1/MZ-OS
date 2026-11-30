/* Runs firmware/sti2d-play-source-v1/launcher/src/pack.c on a linked MZ Play image (tests/test_pack_scan.py).
 *
 *   main <image.bin> <base address>   prints each game found: id<TAB>title<TAB>tagline, then checks mzplay.py
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pack.h"

int main(int argc, char **argv) {
  if (argc < 3) return 1;
  FILE *f = fopen(argv[1], "rb");
  if (!f) return 2;
  static uint8_t mem[4 << 20];
  size_t len = fread(mem, 1, sizeof mem, f);
  fclose(f);
  uint32_t base = (uint32_t)strtoul(argv[2], 0, 0);
  uint32_t size;
  memcpy(&size, mem + 24, 4); /* the app's size, in its EADK header */
  if (size > len) return 3;
  pack_game_t g[PACK_MAX];
  int n = pack_find_games(mem, base, size, g, PACK_MAX);
  const char *ids[PACK_MAX];
  for (int k = 0; k < n; k++) {
    ids[k] = pack_str(mem, base, g[k].id);
    printf("%s\t%s\t%s\n", ids[k], pack_str(mem, base, g[k].title), pack_str(mem, base, g[k].tagline));
  }
  /* mzplay.py as the pack writes it, then rewritten by MZ with a favourite more */
  static const char pack_file[] = "\0# MZ Play : sauvegarde (ne pas modifier)\nT=3\nM=1\nC=0\nF=\"tetris\"\n";
  bool fav[PACK_MAX];
  pack_parse_favs(pack_file, sizeof pack_file - 1, ids, n, fav);
  int tetris = -1, snake = -1;
  for (int k = 0; k < n; k++) {
    if (!strcmp(ids[k], "tetris")) tetris = k;
    if (!strcmp(ids[k], "snake")) snake = k;
  }
  if (tetris < 0 || snake < 0 || !fav[tetris] || fav[snake]) return 4;
  fav[snake] = true;
  char out[512];
  int w = pack_write_save(out, sizeof out, pack_file, sizeof pack_file - 1, PACK_CARD_FAV, ids, n, fav, 0);
  if (out[0] != 0 || out[w - 1] != 0) return 5;
  if (!strstr(out + 1, "T=3\nM=1\nC=2\n")) return 6; /* the pack's theme and mode are kept */
  bool again[PACK_MAX];
  pack_parse_favs(out, (uint32_t)w, ids, n, again);
  for (int k = 0; k < n; k++)
    if (again[k] != (k == tetris || k == snake)) return 7;
  /* no file yet: defaults, card kept as asked */
  w = pack_write_save(out, sizeof out, 0, 0, -1, ids, n, fav, 0);
  if (!strstr(out + 1, "T=0\nM=0\nC=1\n") || strstr(out + 1, "G=")) return 8;
  /* MZ starts a game of the pack: G="id", read by the pack's launcher (STI_PACK) */
  w = pack_write_save(out, sizeof out, 0, 0, PACK_CARD_GAMES, ids, n, fav, ids[snake]);
  if (!strstr(out + 1, "\"\nG=\"snake\"\n") || out[w - 1] != 0) return 9;
  puts("favoris OK");
  return 0;
}
