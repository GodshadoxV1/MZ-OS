/* MZ Play, the pack app: its games, found in its flash, and its favourites (pack.h). */
#include <string.h>
#include "pack.h"

#define NPG1 0x3147504Eu /* "NPG1": first word of a game's block (.0head) */
#define PEND 0x444E4550u /* "PEND": last word of a game's block (.zztail) */

static bool in(uint32_t a, uint32_t base, uint32_t size, uint32_t n) { return a >= base && a - base + n <= size; }

static uint32_t word(const uint8_t *mem, uint32_t base, uint32_t a) {
  uint32_t v;
  memcpy(&v, mem + (a - base), 4);
  return v;
}

const char *pack_str(const uint8_t *mem, uint32_t base, uint32_t a) { return (const char *)(mem + (a - base)); }

/* a short text of the pack: 1 to 63 bytes, none of them a control character */
static bool text(const uint8_t *mem, uint32_t base, uint32_t size, uint32_t a) {
  if (!in(a, base, size, 1)) return false;
  for (uint32_t i = 0; i < 64 && in(a + i, base, size, 1); i++) {
    uint8_t c = mem[a + i - base];
    if (c == 0) return i > 0;
    if (c < 32) return false;
  }
  return false;
}

/* np_game_t (np.h): id, title, tagline, credit, colours, then the block's begin and end */
#define E_ID 0x00
#define E_TITLE 0x04
#define E_TAGLINE 0x08
#define E_BEGIN 0x1c
#define E_END 0x20
#define E_SIZE 0x28

int pack_find_games(const uint8_t *mem, uint32_t base, uint32_t size, pack_game_t *out, int max) {
  int n = 0;
  if (size < E_SIZE) return 0;
  for (uint32_t a = base; a + E_SIZE <= base + size && n < max; a += 4) {
    uint32_t begin = word(mem, base, a + E_BEGIN);
    if (!in(begin, base, size, 4) || (begin & 3) || word(mem, base, begin) != NPG1) continue;
    uint32_t end = word(mem, base, a + E_END);
    if (end <= begin + 4 || !in(end - 4, base, size, 4) || word(mem, base, end - 4) != PEND) continue;
    uint32_t id = word(mem, base, a + E_ID), title = word(mem, base, a + E_TITLE), tag = word(mem, base, a + E_TAGLINE);
    if (!text(mem, base, size, id) || !text(mem, base, size, title) || !text(mem, base, size, tag)) continue;
    bool seen = false;
    for (int k = 0; k < n; k++) seen |= out[k].id == id;
    if (seen) continue;
    out[n].id = id, out[n].title = title, out[n].tagline = tag;
    n++;
    a += E_SIZE - 4;
  }
  return n;
}

static int digit_after(const char *s, uint32_t n, const char *key) {
  uint32_t kl = (uint32_t)strlen(key);
  for (uint32_t i = 0; i + kl < n; i++)
    if ((i == 0 || s[i - 1] == '\n' || s[i - 1] == 0) && !strncmp(s + i, key, kl) && s[i + kl] >= '0' && s[i + kl] <= '9')
      return s[i + kl] - '0';
  return -1;
}

void pack_parse_favs(const char *s, uint32_t n, const char *const *ids, int count, bool *fav) {
  for (int k = 0; k < count; k++) fav[k] = false;
  if (!s) return;
  for (uint32_t i = 0; i + 3 < n; i++) {
    if (s[i] != 'F' || s[i + 1] != '=' || s[i + 2] != '"' || (i && s[i - 1] != '\n' && s[i - 1] != 0)) continue;
    const char *p = s + i + 3, *end = s + n;
    while (p < end && *p != '"') {
      const char *q = p;
      while (q < end && *q != ',' && *q != '"') q++;
      for (int k = 0; k < count; k++)
        if (strlen(ids[k]) == (size_t)(q - p) && !strncmp(ids[k], p, (size_t)(q - p))) fav[k] = true;
      p = q < end && *q == ',' ? q + 1 : q;
    }
    return;
  }
}

static char *put(char *o, char *end, const char *s) {
  while (*s && o < end) *o++ = *s++;
  return o;
}

int pack_write_save(char *out, int cap, const char *old, uint32_t old_n, int card,
                    const char *const *ids, int count, const bool *fav, const char *launch) {
  char *o = out, *end = out + cap - 2;
  int t = old ? digit_after(old, old_n, "T=") : -1, m = old ? digit_after(old, old_n, "M=") : -1;
  if (card < 0) card = old ? digit_after(old, old_n, "C=") : -1;
  char v[2] = {0, 0};
  *o++ = 0; /* Python's auto-import flag: off */
  o = put(o, end, "# MZ Play : sauvegarde (ne pas modifier)\nT=");
  v[0] = (char)('0' + (t < 0 ? 0 : t)), o = put(o, end, v);
  o = put(o, end, "\nM=");
  v[0] = (char)('0' + (m < 0 ? 0 : m)), o = put(o, end, v);
  o = put(o, end, "\nC=");
  v[0] = (char)('0' + (card < 0 ? 1 : card)), o = put(o, end, v);
  o = put(o, end, "\nF=\"");
  bool first = true;
  for (int k = 0; k < count; k++) {
    if (!fav[k]) continue;
    if (!first) o = put(o, end, ",");
    o = put(o, end, ids[k]);
    first = false;
  }
  o = put(o, end, "\"\n");
  if (launch) {
    o = put(o, end, "G=\"");
    o = put(o, end, launch);
    o = put(o, end, "\"\n");
  }
  *o++ = 0;
  return (int)(o - out);
}
