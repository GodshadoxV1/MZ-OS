/* MZ-OS userland — the host of the MZ-OS shell.
 *
 * The MZ-OS shell (the MZ-Play launcher and the MZ-OS layer, in C:
 * firmware/mz-play-source-v1/launcher and firmware/v2) is compiled into
 * this Epsilon userland with STI_USERLAND=1. It replaces Epsilon's home screen:
 * every time Epsilon would show its grid of apps, AppsContainer calls
 * RunShell() instead (apps_container.cpp).
 *
 * While the shell runs:
 *  - it gets the external apps RAM as its arena (the RAM an installed app would
 *    get): the current app is torn down and Poincare's pool and tree stack are
 *    deinitialized first, exactly as for an external app, then the RAM is
 *    zeroed before they are rebuilt (their "initialized" flags live there);
 *  - Home is held back (circuit breaker locked): the shell reads Home as a key;
 *  - the EADK functions the shell is written against are implemented here on
 *    top of Ion, and the keyboard scan also watches what Epsilon's run loop
 *    would have handled: On/Off (suspend, then the PIN lock screen), the USB
 *    cable (the calculator becomes reachable by the computer), an empty
 *    battery, and inactivity (dimming, then sleep).
 *
 * The shell returns what the user opened: an Epsilon app (by its place in the
 * home grid), an installed app (its entry point), or Epsilon's own grid. */

#include <apps/apps_container.h>
#include <apps/exam_mode_manager.h>
#include <apps/global_preferences.h>
#include <apps/home/apps_layout.h>
#include <apps/i18n.h>
#include <ion.h>
#include <ion/circuit_breaker.h>
#include <ion/display.h>
#include <ion/led.h>
#include <poincare/src/memory/tree_stack_checkpoint.h>
#include <poincare/pool.h>
#include <setjmp.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#include <string.h>

extern "C" {
#include <eadk.h>

#include "v2/include/sti_userland.h"
}

using namespace Poincare;

namespace Ion { namespace LED {
void setBlinking(uint16_t periodInMilliseconds, float dutyCycle);
void setLock(bool locked);
} }

#if STI_SIMULATOR
/* The MZ simulator (make PLATFORM=linux epsilon.bin, see userland/simulator.md): the shell's
 * device code runs on the computer. The flash and the file system are mapped where they are
 * on an N0120 (the shell keeps addresses in 32 bits): the apps area of slot A (0x90190000)
 * (MZ_SIM_APPS: an apps image, as the installer writes it), and a file system of its own at
 * 0x24000000 (MZ_SIM_FILES: a file of `name<TAB>content` lines with \n escapes). */
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>
static char s_simArena[256 * 1024];
#define _external_apps_RAM_start (s_simArena[0])
#define _external_apps_RAM_end (s_simArena[sizeof(s_simArena)])
#define USERLAND_ORIGIN (*Mz::SimHeader())
namespace Mz {
#ifdef __EMSCRIPTEN__
/* the web simulator (32-bit WebAssembly memory): no fixed addresses, the flash's apps
 * area and the file system are ordinary buffers, whose addresses fit in 32 bits */
static uint8_t s_simApps[0x90400000 - 0x90190000];
static uint8_t s_simRam[0x40000];
static const uint32_t k_simAppsStart = reinterpret_cast<uintptr_t>(s_simApps);
static const uint32_t k_simAppsEnd = k_simAppsStart + sizeof(s_simApps);
static const uint32_t k_simStorage = reinterpret_cast<uintptr_t>(s_simRam);
static constexpr uint32_t k_simStorageSize = 0x8000;
#else
static constexpr uint32_t k_simAppsStart = 0x90190000, k_simAppsEnd = 0x90400000;
static constexpr uint32_t k_simStorage = 0x24000000, k_simStorageSize = 0x8000;
#endif
static void simPut(uint8_t*& o, const char* name, const char* content, uint32_t len) {
  uint32_t nlen = strlen(name) + 1, total = 2 + nlen + len;
  o[0] = total, o[1] = total >> 8;
  memcpy(o + 2, name, nlen);
  memcpy(o + 2 + nlen, content, len);
  o += total;
}
static const char* SimHeader() {
  static uint32_t header[12];
  if (header[0]) return reinterpret_cast<const char*>(header);
#ifdef __EMSCRIPTEN__
  memset(s_simApps, 0xFF, sizeof(s_simApps));
#else
  void* flash = mmap(reinterpret_cast<void*>(0x90000000), 0x800000, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  void* ram = mmap(reinterpret_cast<void*>(0x24000000), 0x40000, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  if (flash != reinterpret_cast<void*>(0x90000000) || ram != reinterpret_cast<void*>(0x24000000)) {
    fprintf(stderr, "MZ simulator: cannot map the flash and the RAM\n");
    abort();
  }
  memset(flash, 0xFF, 0x800000);
#endif
  if (const char* path = getenv("MZ_SIM_APPS")) {
    FILE* f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "MZ simulator: %s?\n", path); abort(); }
    size_t n = fread(reinterpret_cast<void*>(k_simAppsStart), 1, k_simAppsEnd - k_simAppsStart, f);
    fclose(f);
    fprintf(stderr, "MZ simulator: %zu bytes of apps at %08x\n", n, k_simAppsStart);
  }
  /* the file system: magic, records, a zero size, magic, then Epsilon's lookup cache (size, 0, 0) */
  uint8_t* fs = reinterpret_cast<uint8_t*>(k_simStorage);
  uint32_t magic = 0xEE0BDDBA;
  memcpy(fs, &magic, 4);
  uint8_t* o = fs + 4;
  if (const char* path = getenv("MZ_SIM_FILES")) {
    FILE* f = fopen(path, "rb");
    static char line[8192], body[8192];
    while (f && fgets(line, sizeof line, f)) {
      char* tab = strchr(line, '\t');
      if (!tab) continue;
      *tab = 0;
      uint32_t n = 0;
      body[n++] = 0;  // Python's auto-import flag
      for (char* c = tab + 1; *c && *c != '\n'; c++) body[n++] = (c[0] == '\\' && c[1] == 'n') ? (c++, '\n') : *c;
      body[n++] = 0;
      simPut(o, line, body, n);
    }
    if (f) fclose(f);
  }
  o[0] = o[1] = 0;
  memcpy(fs + 4 + k_simStorageSize, &magic, 4);
  uint32_t cache[3] = {k_simStorageSize, 0, 0};
  memcpy(fs + 8 + k_simStorageSize + 4, cache, sizeof cache);
  header[0] = 0xDEC0EDFE;
  memcpy(&header[1], "26.3.0", 7);
  header[3] = k_simStorage, header[4] = k_simStorageSize;
  header[5] = k_simAppsStart, header[6] = k_simAppsEnd;
  header[7] = 0x24080000, header[8] = 0x24100000;
  header[11] = 0xDEC0EDFE;
  return reinterpret_cast<const char*>(header);
}
}  // namespace Mz
static uint32_t simCrc(uint32_t crc, uint8_t byte) {
  crc ^= static_cast<uint32_t>(byte) << 24;
  for (int i = 0; i < 8; i++) crc = crc & 0x80000000 ? (crc << 1) ^ 0x04C11DB7 : crc << 1;
  return crc;
}
extern "C" uint32_t sti_sim_svc(int n, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d) {
  switch (n) {
    case 3: return Ion::Battery::isCharging();
    case 4: return static_cast<uint32_t>(Ion::Battery::level());
    case 15: case 16: {  // Ion::crc32Byte, Ion::crc32Word (the STM32's CRC unit)
      uint32_t crc = 0xFFFFFFFF;
      const uint8_t* p = reinterpret_cast<const uint8_t*>(a);
      if (n == 15) for (uintptr_t i = 0; i < b; i++) crc = simCrc(crc, p[i]);
      else for (uintptr_t i = 0; i < 4 * b; i += 4) for (int k = 3; k >= 0; k--) crc = simCrc(crc, p[i + k]);
      return crc;
    }
    case 30: fprintf(stderr, "MZ simulator: erase sector %d\n", static_cast<int>(a)); return 1;
    case 32: memcpy(reinterpret_cast<void*>(a), reinterpret_cast<const void*>(b), c); return 1;
    default: return 0;
  }
}
/* MZ_SIM_SCRIPT: a test script, one command per line, run from the start:
 *   wait <ms>            key <name> [<ms held>]     shot <file.ppm>     quit
 * key names: left up down right ok back home shift alpha toolbox pi exe zero..nine (as EADK) */
static const char* const k_simKeys[] = {"left", "up", "down", "right", "ok", "back", "home", "", "onoff",
  "", "", "", "shift", "alpha", "xnt", "var", "toolbox", "backspace", "exp", "ln", "log", "i", "comma",
  "power", "sin", "cos", "tan", "pi", "sqrt", "square", "seven", "eight", "nine", "(", ")", "", "four",
  "five", "six", "mul", "div", "", "one", "two", "three", "plus", "minus", "", "zero", "dot", "ee", "ans", "exe"};
static void simShot(const char* path) {
  static KDColor px[Ion::Display::Width * Ion::Display::Height];
  Ion::Display::pullRect(KDRect(0, 0, Ion::Display::Width, Ion::Display::Height), px);
  FILE* f = fopen(path, "wb");
  if (!f) return;
  fprintf(f, "P6\n%d %d\n255\n", Ion::Display::Width, Ion::Display::Height);
  for (KDColor c : px) {
    uint8_t rgb[3] = {c.red(), c.green(), c.blue()};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
  fprintf(stderr, "MZ simulator: %s\n", path);
}
extern "C" uint64_t mz_sim_script_scan(uint64_t held) {
  static FILE* script = nullptr;
  static bool started = false, done = false;
  static uint64_t until = 0, keys = 0;
  if (!started) {
    started = true;
    const char* path = getenv("MZ_SIM_SCRIPT");
    script = path ? fopen(path, "r") : nullptr;
    if (!script) done = true;
    until = Ion::Timing::millis() + 1500;
  }
  if (done) return held;
  uint64_t now = Ion::Timing::millis();
  while (now >= until) {
    if (keys) {  // a key was held: let it go, then a pause
      keys = 0;
      until = now + 150;
      continue;
    }
    char line[256], cmd[32] = "", arg[200] = "";
    int ms = 0;
    if (!fgets(line, sizeof line, script)) { done = true; break; }
    if (sscanf(line, "%31s %199s %d", cmd, arg, &ms) < 1 || cmd[0] == '#') continue;
    if (!strcmp(cmd, "wait")) until = now + atoi(arg);
    else if (!strcmp(cmd, "shot")) simShot(arg);
    else if (!strcmp(cmd, "quit")) { fprintf(stderr, "MZ simulator: end of the script\n"); fflush(stderr); _exit(0); }
    else if (!strcmp(cmd, "key")) {
      for (unsigned i = 0; i < sizeof k_simKeys / sizeof k_simKeys[0]; i++)
        if (!strcmp(k_simKeys[i], arg)) keys = 1ull << i;
      if (!keys) fprintf(stderr, "MZ simulator: unknown key %s\n", arg);
      until = now + (ms ? ms : 100);
    }
  }
  return held | keys;
}
#else
extern "C" {
extern char _external_apps_RAM_start;
extern char _external_apps_RAM_end;
/* The userland header sits at the start of the userland (userland_shared.ld) */
extern const char USERLAND_ORIGIN;
}
#endif

namespace Mz {

enum Exit { Normal = 0, Suspended = 1, USBEnumerated = 2, BatteryEmpty = 3, Woke = 4 };

static jmp_buf s_exit;
static bool s_inShell = false;
static bool s_locked = true;     // the PIN screen comes first (boot, wake-up)
static bool s_returning = false;  // keep the home screen's selection
static bool s_showGrid = false;   // the shell asked for Epsilon's grid
static bool s_inDFU = false;      // openDFU() switching apps under us
static bool s_booted = false;     // the eye was shown at start
static bool s_externalRunning = false;
static bool s_usbEnabled = false;
static uint64_t s_lastActivity = 0;
static bool s_dimmed = false;
static uint64_t s_lastEventPoll = 0;

constexpr uint64_t k_dimAfter = 30 * 1000;
constexpr uint64_t k_sleepAfter = 5 * 60 * 1000;  // as SuspendTimer
constexpr uint8_t k_dimBrightness = 0;            // as BacklightDimmingTimer

bool Available() { return !ExamModeManager::ExamMode().isActive(); }

/* True when switching to the home snapshot must run the shell instead of
 * showing Epsilon's grid. */
bool ShouldRunShell() {
  if (s_inDFU || !Available()) {
    return false;
  }
  if (s_showGrid) {
    s_showGrid = false;
    return false;
  }
  return true;
}

bool LockOnWake() {
  if (Available() && sti_ul_pin_enabled()) {
    s_locked = true;
  }
  return s_locked;
}

static void restoreBacklight() {
  Ion::Backlight::setBrightness(SharedGlobalPrefs().brightnessLevel());
  s_dimmed = false;
}

/* Everything Epsilon's run loop would do between two events, checked at each
 * keyboard scan of the shell. Leaves the shell (longjmp) when the userland has
 * to take over. */
static uint64_t watch(uint64_t state) {
  uint64_t now = Ion::Timing::millis();
  /* USB: enable the peripheral when a cable is plugged, as AppsContainer does
   * on USBPlug; once a computer has enumerated it, hand over to Epsilon's
   * "calculator is connected" screen (DFU). */
  bool plugged = Ion::USB::isPlugged();
  if (plugged && !s_usbEnabled) {
    Ion::USB::enable();
    s_usbEnabled = true;
    restoreBacklight();
  } else if (!plugged && s_usbEnabled) {
    Ion::USB::disable();
    Ion::USB::clearEnumerationInterrupt();
    s_usbEnabled = false;
  }
  /* On/Off held: MZ switches off (with its closing screen), before the events
   * below, where the same press can also show up as an OnOff event */
  if (Ion::Keyboard::State(state).keyDown(Ion::Keyboard::Key::OnOff)) {
    longjmp(s_exit, Suspended);
  }
  /* The events the kernel produces for the run loop (the shell reads the
   * keyboard state, not events): the enumeration by a computer, and a wake-up
   * when the kernel suspended on On/Off by itself. Key events are dropped. */
  if (now - s_lastEventPoll >= 60) {
    s_lastEventPoll = now;
    for (int i = 0; i < 16; i++) {
      int32_t timeout = 0;
      Ion::Events::Event e = Ion::Events::getEvent(&timeout);
      if (e == Ion::Events::None || e == Ion::Events::TimerFire) {
        break;
      }
      if (e == Ion::Events::USBEnumeration) {
        if (Ion::USB::isPlugged()) {
          longjmp(s_exit, USBEnumerated);
        }
        Ion::USB::clearEnumerationInterrupt();
      } else if (e == Ion::Events::OnOff) {
        longjmp(s_exit, Woke);
      }
    }
  }
  if (Ion::Battery::level() == Ion::Battery::Charge::EMPTY && !plugged) {
    longjmp(s_exit, BatteryEmpty);
  }
  Ion::Keyboard::State keys(state);
  if (keys.keyDown(Ion::Keyboard::Key::OnOff)) {
    longjmp(s_exit, Suspended);
  }
  if (state) {
    s_lastActivity = now;
    if (s_dimmed) {
      restoreBacklight();
    }
  } else if (!s_dimmed && now - s_lastActivity > k_dimAfter) {
    Ion::Backlight::setBrightness(k_dimBrightness);
    s_dimmed = true;
  } else if (now - s_lastActivity > k_sleepAfter && !plugged) {
    longjmp(s_exit, Suspended);
  }
  return state;
}

/* Runs the shell once. Returns how it ended (Exit). */
static int runOnce(sti_ul_request_t* request) {
  uint8_t* arena = reinterpret_cast<uint8_t*>(&_external_apps_RAM_start);
  uint32_t size = &_external_apps_RAM_end - &_external_apps_RAM_start;
  s_lastActivity = Ion::Timing::millis();
  /* A cable already plugged must be reachable now: after a DFU session (the
   * installer, my.numworks.com) the USB stack leaves the peripheral
   * soft-disconnected, and booting with the cable in gives no USBPlug event.
   * enable() only clears the soft-disconnect bit, so it is safe to repeat. */
  s_usbEnabled = Ion::USB::isPlugged();
  if (s_usbEnabled) {
    Ion::USB::enable();
  }
  request->kind = STI_UL_NONE;
  Ion::CircuitBreaker::lock();
  s_inShell = true;
  int exit = setjmp(s_exit);
  if (exit == Normal) {
    bool lock = s_locked;
    sti_ul_run(arena, size, lock, s_returning, request);
    s_locked = false;
    s_returning = true;
  }
  s_inShell = false;
  Ion::CircuitBreaker::unlock();
  /* The pool and the tree stack (and their "initialized" flags) live in this
   * RAM: give it back clean. */
  memset(arena, 0, size);
  restoreBacklight();
  return exit;
}

/* The keys pressed in the shell are still queued for Epsilon's run loop:
 * drop them, so the app opened does not get the OK that opened it. */
static void flushEvents() {
  for (int i = 0; i < 64; i++) {
    while (Ion::Keyboard::scan() != 0) {
      Ion::Timing::msleep(10);
    }
    int32_t timeout = 0;
    Ion::Events::Event e = Ion::Events::getEvent(&timeout);
    if (e == Ion::Events::None || e == Ion::Events::TimerFire) {
      return;
    }
  }
}

}  // namespace Mz

/* ------------------------------------------------------------------ host */

/* The Classic demo borrows the physical LED for a short visual effect. It is
 * deliberately independent of Ion::ExamMode: no exam flags, restrictions,
 * persistence, reset or authentication state are changed. */
extern "C" void sti_host_demo_exam_led(bool enabled) {
  static bool active = false;
  if (enabled == active) return;
  if (enabled) {
    Ion::LED::setColor(KDColor::RGB24(0xFF4B20));
    Ion::LED::setBlinking(900, 0.35f);
    Ion::LED::setLock(true);
    active = true;
  } else {
    Ion::LED::setLock(false);
    Ion::LED::setColor(Ion::LED::updateColorWithPlugAndCharge());
    active = false;
  }
}

Escher::App::Snapshot* AppsContainer::runMzShell() {
#ifdef __EMSCRIPTEN__
  /* web simulator (MZ tester): the page hides its loading spinner when Epsilon's run
   * loop goes idle, which the shell (reading the keyboard itself) never does */
  EM_ASM({
    if (typeof Module.onEpsilonIdle === "function") Module.onEpsilonIdle();
  });
#endif
  for (;;) {
    /* Leave the current app and free the external apps RAM, as
     * switchToExternalApp does. After Home interrupted an installed app the
     * pool's flags hold that app's garbage: the RAM is only zeroed then. */
    if (activeApp()) {
      resetShiftAlphaStatus();
    }
    Container::switchToBuiltinApp(nullptr);
    Ion::Events::setSpinner(false);
    Ion::Display::setScreenshotCallback(nullptr);
    if (Mz::s_externalRunning) {
      Mz::s_externalRunning = false;
    } else {
      Internal::TreeStack::SharedTreeStack.deinit();
      Pool::sharedPool.deinit();
    }

    if (!Mz::s_booted) {
      // switching on: the eye opens
      Mz::s_booted = true;
      Mz::restoreBacklight();
      sti_ul_eye(STI_UL_EYE_ON);
    }

    sti_ul_request_t request;
    int exit = Mz::runOnce(&request);

    Internal::TreeStack::SharedTreeStack.init();
    Pool::sharedPool.init();
    Ion::Events::setSpinner(true);
    Ion::Display::setScreenshotCallback(ShowCursor);
    m_backlightDimmingTimer.reset();
    m_suspendTimer.reset();

    switch (exit) {
      case Mz::Suspended:
        while (Ion::Keyboard::scan().keyDown(Ion::Keyboard::Key::OnOff)) {
          Ion::Timing::msleep(10);
        }
        // switching off from MZ's home: the eye closes, then opens at wake-up
        sti_ul_eye(STI_UL_EYE_OFF);
        Ion::Power::suspend(true);
        Ion::Battery::level(true);
        Mz::restoreBacklight();
        sti_ul_eye(STI_UL_EYE_ON);
        Mz::LockOnWake();
        Mz::s_returning = true;
        Mz::flushEvents();
        continue;
      case Mz::Woke:
        // the kernel already suspended (On/Off seen as an event)
        Ion::Battery::level(true);
        Mz::restoreBacklight();
        sti_ul_eye(STI_UL_EYE_ON);
        Mz::LockOnWake();
        Mz::s_returning = true;
        Mz::flushEvents();
        continue;
      case Mz::USBEnumerated:
        Mz::s_inDFU = true;
        if (!ExamModeManager::ExamMode().isActive()) {
          openDFU(true);
        }
        Mz::s_inDFU = false;
        Mz::flushEvents();
        if (!Mz::Available()) {
          // the computer turned the exam mode on: Epsilon's home from now on
          return homeAppSnapshot();
        }
        continue;
      case Mz::BatteryEmpty:
        shutdownDueToLowBattery();
        Mz::flushEvents();
        continue;
      default:
        break;
    }

    Mz::flushEvents();
    if (request.kind == STI_UL_BUILTIN && request.index >= 0 &&
        request.index < sti_host_builtin_count()) {
      return appSnapshotAtIndex(Home::PermutedAppSnapshotIndex(request.index + 1));
    }
    if (request.kind == STI_UL_GRID) {
      Mz::s_showGrid = true;
      return homeAppSnapshot();
    }
    if (request.kind == STI_UL_EXTERNAL && request.entry) {
      /* As switchToExternalApp: the app gets the external apps RAM. If Home
       * interrupts it, AppsContainer::run() comes back here through
       * switchToBuiltinApp(home). */
      reloadTitleBarView();
      Ion::Events::setSpinner(false);
      Ion::Display::setScreenshotCallback(nullptr);
      Internal::TreeStack::SharedTreeStack.deinit();
      Pool::sharedPool.deinit();
      Mz::s_externalRunning = true;
      request.entry();
      /* Back in the shell: its RAM is the app's leftovers, zeroed by the
       * shell's run (s_externalRunning: nothing to deinitialize). */
      memset(&_external_apps_RAM_start, 0,
             &_external_apps_RAM_end - &_external_apps_RAM_start);
      Mz::flushEvents();
      continue;
    }
  }
}

bool AppsContainer::mzDidSuspend() {
  // woken up in an app: the eye opens first (the window is redrawn after)
  if (Mz::Available()) {
    sti_ul_eye(STI_UL_EYE_ON);
  }
  return Mz::LockOnWake();
}

/* ------------------------------------------------------------------ shell API */

extern "C" {

const void* sti_host_userland_header(void) { return &USERLAND_ORIGIN; }

int sti_host_builtin_count(void) {
  // the home app (index 0) is not one of them
  return AppsContainer::sharedAppsContainer()->numberOfBuiltinApps() - 1;
}

static const Escher::App::Descriptor* builtinDescriptor(int i) {
  AppsContainer* c = AppsContainer::sharedAppsContainer();
  return c->appSnapshotAtIndex(Home::PermutedAppSnapshotIndex(i + 1))->descriptor();
}

const char* sti_host_builtin_name(int i) {
  if (i < 0 || i >= sti_host_builtin_count()) {
    return "?";
  }
  return I18n::translate(builtinDescriptor(i)->name());
}

bool sti_host_builtin_allowed(int i) {
  if (i < 0 || i >= sti_host_builtin_count()) {
    return false;
  }
  I18n::Message name = builtinDescriptor(i)->name();
  ExamMode examMode = ExamModeManager::ExamMode();
  return Mz::Available() &&
         !((name == I18n::Message::CodeApp && examMode.forbidCodeApp()) ||
           (name == I18n::Message::ElementsApp && examMode.forbidElementsApp()) ||
           (name == I18n::Message::SolverApp && examMode.forbidSolverApp()));
}

int sti_host_builtin_settings(void) {
  for (int i = 0; i < sti_host_builtin_count(); i++) {
    if (builtinDescriptor(i)->name() == I18n::Message::SettingsApp) {
      return i;
    }
  }
  return -1;
}

/* ---- EADK, on top of Ion. Only the shell calls these: installed apps bring
 * their own EADK (system calls to the kernel). */

extern const char eadk_app_name[] = "MZ";
extern const uint32_t eadk_api_level = 0;
/* MZ-Play's start flags (launcher/app_name.c): start as itself, no disguise */
extern const unsigned char np_defaults[4] = {'D', 1, 0, 0};

#if STI_SIMULATOR
extern "C" uint64_t mz_sim_keys(uint64_t scanned);
#endif
eadk_keyboard_state_t eadk_keyboard_scan() {
  uint64_t state = Ion::Keyboard::scan();
#if STI_SIMULATOR
  state = mz_sim_keys(state);
#endif
  return Mz::s_inShell ? Mz::watch(state) : state;
}

eadk_event_t eadk_event_get(int32_t* timeout) {
  Ion::Events::Event e = Ion::Events::getEvent(timeout);
  return static_cast<eadk_event_t>(static_cast<uint8_t>(e));
}

void eadk_display_push_rect(eadk_rect_t rect, const eadk_color_t* pixels) {
  Ion::Display::pushRect(KDRect(rect.x, rect.y, rect.width, rect.height),
                         reinterpret_cast<const KDColor*>(pixels));
}

void eadk_display_push_rect_uniform(eadk_rect_t rect, eadk_color_t color) {
  Ion::Display::pushRectUniform(KDRect(rect.x, rect.y, rect.width, rect.height),
                                KDColor::RGB16(color));
}

void eadk_display_pull_rect(eadk_rect_t rect, eadk_color_t* pixels) {
  Ion::Display::pullRect(KDRect(rect.x, rect.y, rect.width, rect.height),
                         reinterpret_cast<KDColor*>(pixels));
}

bool eadk_display_wait_for_vblank() { return Ion::Display::waitForVBlank(); }

void eadk_display_draw_string(const char* text, eadk_point_t point,
                              bool large_font, eadk_color_t text_color,
                              eadk_color_t background_color) {
  KDContext* ctx = Ion::Display::Context::SharedContext;
  ctx->setOrigin(KDPointZero);
  ctx->setClippingRect(KDRect(0, 0, Ion::Display::Width, Ion::Display::Height));
  ctx->drawString(text, KDPoint(point.x, point.y),
                  {.glyphColor = KDColor::RGB16(text_color),
                   .backgroundColor = KDColor::RGB16(background_color),
                   .font = large_font ? KDFont::Size::Large : KDFont::Size::Small});
}

#if STI_SIMULATOR
void eadk_timing_usleep(uint32_t us) { Ion::Timing::msleep((us + 999) / 1000); }
#else
void eadk_timing_usleep(uint32_t us) { Ion::Timing::usleep(us); }
#endif
void eadk_timing_msleep(uint32_t ms) { Ion::Timing::msleep(ms); }
uint64_t eadk_timing_millis() { return Ion::Timing::millis(); }

bool eadk_usb_is_plugged() { return Ion::USB::isPlugged(); }
uint32_t eadk_random() { return Ion::random(); }

void eadk_backlight_set_brightness(uint8_t brightness) {
  Ion::Backlight::setBrightness(brightness);
}
uint8_t eadk_backlight_brightness() { return Ion::Backlight::brightness(); }
bool eadk_battery_is_charging() { return Ion::Battery::isCharging(); }
uint8_t eadk_battery_level() { return static_cast<uint8_t>(Ion::Battery::level()); }
float eadk_battery_voltage() { return Ion::Battery::voltage(); }

}  // extern "C"
