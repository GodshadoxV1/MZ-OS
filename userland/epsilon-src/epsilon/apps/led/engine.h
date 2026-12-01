#pragma once

#include <apps/i18n.h>
#include <stdint.h>

/* NUMLED: the engine that drives the RGB LED of the calculator.
 *
 * It lives outside the LED app, so the effects keep running in every app:
 * AppsContainer asks it for an animation period and calls frame() on every
 * step of the run loop. Colours are computed from the time, so the effects
 * stay smooth whatever the frame rate. In exam mode the engine does nothing
 * (the LED belongs to the exam mode). */

namespace Led {
namespace Engine {

enum class Mode : uint8_t {
  Menu,     // the colour of the selected app (home) or of the open app
  Fixed,    // one colour
  Rainbow,  // every colour, one after the other
  Breath,   // one colour that breathes
  Siren,    // police, firefighters, ambulance
  Fire,     // candle, campfire, blaze
  Disco,    // random colours on the beat
  Morse,    // a message in Morse code
  Off,
};
constexpr int k_numberOfModes = 9;

struct Rgb {
  uint8_t r, g, b;
};

Mode mode();
void setMode(Mode m);
const char* modeName(Mode m);
const char* modeHelp(Mode m);

// The setting of each mode (colour, speed, message...), chosen with < >
int numberOfParams(Mode m);
int param(Mode m);
void setParam(Mode m, int value);
const char* paramName(Mode m, int value);

// 1 to 5
int brightness();
void setBrightness(int level);

// Menu mode: what is selected in the home menu, or the app that is open
void menuApp(I18n::Message appName, bool inHome);
void menuGame(const char* name, bool inHome);

// The games of the LED app take the LED until release()
void hold(Rgb c);
void release();
bool held();

// Milliseconds between two frames, 0 when nothing moves
int period();
// Computes and sends the colour of now
void frame();
/* Epsilon set the LED back to its plug / charge colour (USB events): put
 * ours back */
void restore();
// The colour the LED shows now, before brightness (for the previews)
Rgb color();
// the last colour sent to the LED (0xFFFFFFFF: none yet), and whether an exam mode keeps it
uint32_t lastSent();
bool blockedByExamMode();
// Morse: the character being sent (-1 between two messages)
int morseCharacter();
const char* morseText();
// A colour of the palette (12 hues, then white)
Rgb hue(int index);
constexpr int k_numberOfHues = 13;

}  // namespace Engine
}  // namespace Led
