#include "engine.h"

#include <apps/exam_mode_manager.h>
#include <ion/led.h>
#include <ion/src/shared/led.h>
#include <ion/timing.h>
#include <kandinsky/color.h>
#include <math.h>

namespace Led {
namespace Engine {

namespace {

/* ---------------------------------------------------------------- data */

constexpr Rgb k_hues[k_numberOfHues] = {
    {255, 0, 0},   {255, 80, 0},  {255, 190, 0},  {160, 255, 0}, {0, 255, 30},
    {0, 255, 140}, {0, 220, 255}, {0, 120, 255},  {0, 20, 255},  {120, 0, 255},
    {255, 0, 220}, {255, 30, 110}, {255, 255, 255}};
const char* const k_hueNames[k_numberOfHues] = {
    "Rouge", "Orange", "Jaune",  "Citron",  "Vert", "Menthe", "Cyan",
    "Azur",  "Bleu",   "Violet", "Magenta", "Rose", "Blanc"};

const char* const k_modeNames[k_numberOfModes] = {
    "Menu lumineux", "Couleur fixe", "Arc-en-ciel", "Respiration", "Gyrophare",
    "Feu",           "Disco",        "Morse",       "Éteinte"};

const char* const k_modeHelp[k_numberOfModes] = {
    "La LED prend la couleur\nde l'appli choisie.",
    "Une couleur, toujours\nallumée.",
    "Toutes les couleurs,\nl'une après l'autre.",
    "La couleur s'allume et\ns'éteint doucement.",
    "Les gyrophares des\nsecours.",
    "Une flamme qui danse.",
    "Une couleur au hasard\nà chaque temps.",
    "Un message envoyé\nen code Morse.",
    "La LED redevient celle\nd'origine (charge)."};

const char* const k_speedNames[5] = {"Très lent", "Lent", "Moyen", "Rapide",
                                     "Turbo"};
const char* const k_menuNames[2] = {"Qui respire", "Fixe"};
const char* const k_sirenNames[3] = {"Police", "Pompiers", "Ambulance"};
const char* const k_fireNames[3] = {"Bougie", "Feu de camp", "Incendie"};
const char* const k_morseTexts[5] = {"SOS", "NUMWORKS", "BAC", "HELLO", "42"};

const char* const k_morse[36] = {
    ".-",    "-...",  "-.-.",  "-..",   ".",     "..-.",  "--.",   "....",
    "..",    ".---",  "-.-",   ".-..",  "--",    "-.",    "---",   ".--.",
    "--.-",  ".-.",   "...",   "-",     "..-",   "...-",  ".--",   "-..-",
    "-.--",  "--..",  "-----", ".----", "..---", "...--", "....-", ".....",
    "-....", "--...", "---..", "----."};

/* --------------------------------------------------------------- state */

Mode s_mode = Mode::Menu;
int8_t s_params[k_numberOfModes] = {0, 0, 2, 7, 0, 1, 2, 0, 0};
int s_brightness = 4;
// menu mode
Rgb s_menuColor = {255, 183, 52};
bool s_menuRainbow = false;
bool s_inHome = true;
// games
bool s_held = false;
Rgb s_holdColor = {0, 0, 0};
// what was sent last (after brightness), to send only changes
uint32_t s_sent = 0xFFFFFFFF;
Rgb s_now = {0, 0, 0};
int s_morseChar = -1;

/* ------------------------------------------------------------- helpers */

uint32_t millis() { return static_cast<uint32_t>(Ion::Timing::millis()); }

uint32_t hash(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352dU;
  x ^= x >> 15;
  x *= 0x846ca68bU;
  x ^= x >> 16;
  return x;
}

Rgb scale(Rgb c, float k) {
  if (k < 0.f) {
    k = 0.f;
  } else if (k > 1.f) {
    k = 1.f;
  }
  return {static_cast<uint8_t>(c.r * k), static_cast<uint8_t>(c.g * k),
          static_cast<uint8_t>(c.b * k)};
}

// Hue 0..1 to a saturated colour
Rgb wheel(float h) {
  h -= floorf(h);
  float x = h * 6.f;
  int i = static_cast<int>(x);
  float f = x - i;
  uint8_t up = static_cast<uint8_t>(255 * f);
  uint8_t down = static_cast<uint8_t>(255 * (1.f - f));
  switch (i % 6) {
    case 0:
      return {255, up, 0};
    case 1:
      return {down, 255, 0};
    case 2:
      return {0, 255, up};
    case 3:
      return {0, down, 255};
    case 4:
      return {up, 0, 255};
    default:
      return {255, 0, down};
  }
}

float breathe(uint32_t t, uint32_t periodMs, float low) {
  float x = (t % periodMs) / static_cast<float>(periodMs);
  return low + (1.f - low) * (0.5f - 0.5f * cosf(6.2831853f * x));
}

/* Siren patterns: 8 slots of 100 ms (police: blue blue red red,
 * firefighters: red flashes, ambulance: blue and white) */
Rgb siren(uint32_t t, int kind) {
  constexpr Rgb blue = {0, 40, 255};
  constexpr Rgb red = {255, 0, 0};
  constexpr Rgb white = {255, 255, 255};
  constexpr Rgb off = {0, 0, 0};
  int slot = (t / 90) % 8;
  switch (kind) {
    case 1: {
      static const bool on[8] = {1, 0, 1, 0, 0, 1, 0, 0};
      return on[slot] ? red : off;
    }
    case 2: {
      static const uint8_t pattern[8] = {1, 0, 1, 0, 2, 0, 2, 0};
      return pattern[slot] == 1 ? blue : (pattern[slot] == 2 ? white : off);
    }
    default: {
      static const uint8_t pattern[8] = {1, 0, 1, 0, 2, 0, 2, 0};
      return pattern[slot] == 1 ? blue : (pattern[slot] == 2 ? red : off);
    }
  }
}

Rgb fire(uint32_t t, int kind) {
  // smooth noise from random values every step ms
  static const int steps[3] = {140, 80, 45};
  static const float depth[3] = {0.25f, 0.55f, 0.8f};
  int step = steps[kind];
  uint32_t k = t / step;
  float f = (t % step) / static_cast<float>(step);
  float a = (hash(k) % 1000) / 1000.f;
  float b = (hash(k + 1) % 1000) / 1000.f;
  float n = a + (b - a) * f;
  float light = 1.f - depth[kind] * n;
  Rgb c = {255, static_cast<uint8_t>(70 + 110 * (1.f - n)), 0};
  if (kind == 0) {
    c = {255, static_cast<uint8_t>(120 + 60 * (1.f - n)), 10};
  }
  return scale(c, light);
}

Rgb disco(uint32_t t, int speed) {
  static const int beats[5] = {900, 650, 480, 330, 180};
  int beat = beats[speed];
  uint32_t k = t / beat;
  float f = (t % beat) / static_cast<float>(beat);
  Rgb c = k_hues[hash(k * 7 + 3) % 12];
  return scale(c, 1.f - 0.75f * f);
}

/* Morse: units of 150 ms. dot 1, dash 3, gap in a letter 1, between letters
 * 3, between words 7, before starting again 12. */
int morseLength(const char* text) {
  int units = 0;
  for (const char* p = text; *p; p++) {
    if (*p == ' ') {
      units += 7;
      continue;
    }
    int idx = (*p >= 'A' && *p <= 'Z') ? *p - 'A'
              : (*p >= '0' && *p <= '9') ? 26 + *p - '0'
                                         : -1;
    if (idx < 0) {
      continue;
    }
    for (const char* m = k_morse[idx]; *m; m++) {
      units += (*m == '.' ? 1 : 3) + 1;
    }
    units += 2;  // 1 + 2 = 3 between letters
  }
  return units + 12;
}

bool morseOn(const char* text, int unit, int* character) {
  int u = 0;
  int i = 0;
  for (const char* p = text; *p; p++, i++) {
    if (*p == ' ') {
      if (unit < u + 7) {
        *character = -1;
        return false;
      }
      u += 7;
      continue;
    }
    int idx = (*p >= 'A' && *p <= 'Z') ? *p - 'A'
              : (*p >= '0' && *p <= '9') ? 26 + *p - '0'
                                         : -1;
    if (idx < 0) {
      continue;
    }
    for (const char* m = k_morse[idx]; *m; m++) {
      int len = *m == '.' ? 1 : 3;
      if (unit < u + len) {
        *character = i;
        return true;
      }
      u += len;
      if (unit < u + 1) {
        *character = i;
        return false;
      }
      u += 1;
    }
    if (unit < u + 2) {
      *character = i;
      return false;
    }
    u += 2;
  }
  *character = -1;
  return false;
}

Rgb compute(uint32_t t) {
  if (s_held) {
    return s_holdColor;
  }
  int p = s_params[static_cast<int>(s_mode)];
  s_morseChar = -1;
  switch (s_mode) {
    case Mode::Menu:
      if (s_menuRainbow) {
        return wheel(t / 3000.f);
      }
      if (s_inHome && p == 0) {
        return scale(s_menuColor, breathe(t, 2400, 0.12f));
      }
      return s_menuColor;
    case Mode::Fixed:
      return k_hues[p];
    case Mode::Rainbow: {
      static const float periods[5] = {20000, 10000, 5000, 2500, 900};
      return wheel(t / periods[p]);
    }
    case Mode::Breath:
      return scale(k_hues[p], breathe(t, 3000, 0.f));
    case Mode::Siren:
      return siren(t, p);
    case Mode::Fire:
      return fire(t, p);
    case Mode::Disco:
      return disco(t, p);
    case Mode::Morse: {
      const char* text = k_morseTexts[p];
      int unit = (t / 150) % morseLength(text);
      int character;
      bool on = morseOn(text, unit, &character);
      s_morseChar = character;
      return on ? Rgb{255, 255, 255} : Rgb{0, 0, 0};
    }
    default:
      return {0, 0, 0};
  }
}

bool examMode() { return ExamModeManager::ExamMode().isActive(); }

void send(bool force) {
  if (examMode()) {
    return;
  }
  /* MZ: the kernel's LED lock (and an exam mode's blinking) may be left over from the
   * software that ran before (the official one in the other slot, a DFU session): Epsilon
   * only releases it when it reads an exam mode, which a third-party userland never does.
   * Released once, before the first colour; MZ's exam demo locks it again on purpose. */
  static bool s_unlocked = false;
  if (!s_unlocked) {
    s_unlocked = true;
    Ion::LED::setLock(false);
    force = true;
  }
  if (s_mode == Mode::Off && !s_held) {
    return;
  }
  static const float levels[5] = {0.08f, 0.2f, 0.4f, 0.7f, 1.f};
  Rgb c = scale(s_now, levels[s_brightness - 1]);
  uint32_t v = (c.r << 16) | (c.g << 8) | c.b;
  if (force || v != s_sent) {
    s_sent = v;
    Ion::LED::setColor(KDColor::RGB24(v));
  }
}

void apply() {
  s_now = compute(millis());
  send(true);
}

Rgb appColor(I18n::Message name, bool* rainbow) {
  *rainbow = false;
  struct Entry {
    I18n::Message name;
    Rgb color;
  };
  static const Entry k_entries[] = {
      {I18n::Message::CalculApp, {255, 110, 0}},
      {I18n::Message::FunctionApp, {0, 220, 60}},
      {I18n::Message::CodeApp, {40, 80, 255}},
      {I18n::Message::StatsApp, {150, 40, 255}},
      {I18n::Message::DistributionsApp, {255, 20, 120}},
      {I18n::Message::SolverApp, {0, 220, 200}},
      {I18n::Message::SequenceApp, {255, 200, 0}},
      {I18n::Message::RegressionApp, {0, 120, 255}},
      {I18n::Message::ElementsApp, {255, 30, 20}},
      {I18n::Message::InferenceApp, {90, 60, 255}},
      {I18n::Message::FinanceApp, {255, 160, 0}},
      {I18n::Message::SettingsApp, {200, 200, 200}},
  };
  if (name == I18n::Message::LedApp) {
    *rainbow = true;
    return {255, 255, 255};
  }
  for (const Entry& e : k_entries) {
    if (e.name == name) {
      return e.color;
    }
  }
  return {255, 183, 52};
}

}  // namespace

/* ------------------------------------------------------------------ API */

Mode mode() { return s_mode; }

void setMode(Mode m) {
  if (m == s_mode) {
    return;
  }
  s_mode = m;
  if (m == Mode::Off && !s_held) {
    s_now = {0, 0, 0};
    s_sent = 0xFFFFFFFF;
    if (!examMode()) {
      Ion::LED::updateColorWithPlugAndCharge();
    }
    return;
  }
  apply();
}

const char* modeName(Mode m) { return k_modeNames[static_cast<int>(m)]; }
const char* modeHelp(Mode m) { return k_modeHelp[static_cast<int>(m)]; }

int numberOfParams(Mode m) {
  switch (m) {
    case Mode::Menu:
      return 2;
    case Mode::Fixed:
    case Mode::Breath:
      return k_numberOfHues;
    case Mode::Rainbow:
    case Mode::Disco:
      return 5;
    case Mode::Siren:
    case Mode::Fire:
      return 3;
    case Mode::Morse:
      return 5;
    default:
      return 0;
  }
}

int param(Mode m) { return s_params[static_cast<int>(m)]; }

void setParam(Mode m, int value) {
  int n = numberOfParams(m);
  if (n == 0) {
    return;
  }
  value %= n;
  if (value < 0) {
    value += n;
  }
  s_params[static_cast<int>(m)] = static_cast<int8_t>(value);
  if (m == s_mode) {
    apply();
  }
}

const char* paramName(Mode m, int v) {
  switch (m) {
    case Mode::Menu:
      return k_menuNames[v];
    case Mode::Fixed:
    case Mode::Breath:
      return k_hueNames[v];
    case Mode::Rainbow:
    case Mode::Disco:
      return k_speedNames[v];
    case Mode::Siren:
      return k_sirenNames[v];
    case Mode::Fire:
      return k_fireNames[v];
    case Mode::Morse:
      return k_morseTexts[v];
    default:
      return "";
  }
}

int brightness() { return s_brightness; }

void setBrightness(int level) {
  s_brightness = level < 1 ? 1 : (level > 5 ? 5 : level);
  send(true);
}

void menuApp(I18n::Message appName, bool inHome) {
  bool rainbow;
  s_menuColor = appColor(appName, &rainbow);
  s_menuRainbow = rainbow;
  s_inHome = inHome;
  if (s_mode == Mode::Menu) {
    apply();
  }
}

void menuGame(const char* name, bool inHome) {
  uint32_t h = 7;
  for (const char* c = name; c && *c; c++) {
    h = h * 31 + static_cast<uint8_t>(*c);
  }
  s_menuColor = k_hues[hash(h) % 12];
  s_menuRainbow = false;
  s_inHome = inHome;
  if (s_mode == Mode::Menu) {
    apply();
  }
}

void hold(Rgb c) {
  s_held = true;
  s_holdColor = c;
  apply();
}

void release() {
  if (!s_held) {
    return;
  }
  s_held = false;
  if (s_mode == Mode::Off) {
    s_now = {0, 0, 0};
    s_sent = 0xFFFFFFFF;
    if (!examMode()) {
      Ion::LED::updateColorWithPlugAndCharge();
    }
    return;
  }
  apply();
}

bool held() { return s_held; }

int period() {
  if (s_held || examMode()) {
    return 0;
  }
  switch (s_mode) {
    case Mode::Fixed:
    case Mode::Off:
      return 0;
    case Mode::Menu:
      return s_menuRainbow || (s_inHome && s_params[0] == 0) ? 40 : 0;
    default:
      return 30;
  }
}

void frame() {
  if (period() == 0) {
    return;
  }
  s_now = compute(millis());
  send(false);
}

void restore() {
  if (s_mode == Mode::Off && !s_held) {
    return;
  }
  apply();
}

uint32_t lastSent() { return s_sent; }
bool blockedByExamMode() { return examMode(); }

Rgb color() {
  if (period() > 0) {
    s_now = compute(millis());
  }
  if (s_mode == Mode::Off && !s_held) {
    return {0, 0, 0};
  }
  return s_now;
}

int morseCharacter() { return s_mode == Mode::Morse ? s_morseChar : -1; }

const char* morseText() { return k_morseTexts[s_params[7]]; }

Rgb hue(int index) { return k_hues[index]; }

}  // namespace Engine
}  // namespace Led
