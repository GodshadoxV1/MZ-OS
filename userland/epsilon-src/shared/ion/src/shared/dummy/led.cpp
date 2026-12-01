#include <ion/led.h>
#include <kandinsky/basic_color.h>
#include <stdio.h>
#include <stdlib.h>

/* No LED here. With MZ_SIM_LED set (the MZ simulator), its changes are printed. */
namespace Ion {
namespace LED {

static KDColor s_color = BasicColor::Black;
static bool s_locked = false;

static void log(const char* what) {
#if !defined(__EMSCRIPTEN__)
  if (getenv("MZ_SIM_LED")) {
    fprintf(stderr, "LED %s %02X%02X%02X%s\n", what, s_color.red(), s_color.green(), s_color.blue(),
            s_locked ? " (locked)" : "");
  }
#endif
}

KDColor getColor() { return s_color; }

void setColor(KDColor c) {
  if (s_locked) return;
  s_color = c;
  log("color");
}

void setBlinking(uint16_t period, float dutyCycle) { log("blinking"); }

void setLock(bool locked) {
  s_locked = locked;
  log("lock");
}

KDColor updateColorWithPlugAndCharge() {
  if (!s_locked) s_color = BasicColor::Black;
  log("plug-and-charge");
  return s_color;
}

}  // namespace LED
}  // namespace Ion
