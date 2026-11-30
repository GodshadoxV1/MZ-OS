#include "controller.h"

#include <ion/events.h>
#include <ion/timing.h>
#include <kandinsky/font.h>
#include <math.h>
#include <string.h>

#include "app.h"

namespace Led {

using Engine::Mode;
using Engine::Rgb;

namespace {

/* ------------------------------------------------------------- layout */

constexpr int k_listW = 132;
constexpr int k_rowH = 20;
constexpr int k_panelX = 134;
constexpr int k_panelW = 320 - k_panelX;
constexpr int k_cx = k_panelX + k_panelW / 2;
constexpr int k_ledY = 46;
constexpr int k_ledR = 26;
constexpr KDRect k_previewRect = {k_cx - 44, 0, 88, 96};
constexpr KDRect k_morseRect = {k_panelX, 164, k_panelW, 22};
constexpr KDRect k_panelRect = {k_panelX, 0, k_panelW, 222};

constexpr uint32_t k_ink = 0x1F1F24;
constexpr uint32_t k_grey = 0x8C8C8C;
constexpr uint32_t k_list = 0xF7F9FA;
constexpr uint32_t k_select = 0xD4D7E0;
constexpr uint32_t k_yellow = 0xFFB734;

constexpr Rgb k_simonColors[4] = {
    {255, 0, 0}, {0, 230, 30}, {0, 40, 255}, {255, 170, 0}};
const char* const k_simonNames[4] = {"1", "2", "3", "4"};
const char* const k_gameNames[2] = {"Jeu : Simon", "Jeu : Réflexes"};

Controller::State s_state;
uint32_t s_seed = 0x9E3779B9;

uint32_t now() { return static_cast<uint32_t>(Ion::Timing::millis()); }

uint32_t rnd() {
  s_seed = s_seed * 1664525u + 1013904223u;
  return s_seed >> 8;
}

uint32_t pack(Rgb c) { return (c.r << 16) | (c.g << 8) | c.b; }

KDColor col(uint32_t c) { return KDColor::RGB24(c); }

uint32_t mix(uint32_t a, uint32_t b, int t256) {
  int r = ((a >> 16) & 255) + ((((int)((b >> 16) & 255)) - (int)((a >> 16) & 255)) * t256 >> 8);
  int g = ((a >> 8) & 255) + ((((int)((b >> 8) & 255)) - (int)((a >> 8) & 255)) * t256 >> 8);
  int bl = (a & 255) + ((((int)(b & 255)) - (int)(a & 255)) * t256 >> 8);
  return (r << 16) | (g << 8) | bl;
}

void text(KDContext* ctx, const char* s, int x, int y, uint32_t fg,
          uint32_t bg, KDFont::Size font = KDFont::Size::Small) {
  ctx->drawString(s, KDPoint(x, y), {col(fg), col(bg), font});
}

void centered(KDContext* ctx, const char* s, int y, uint32_t fg, uint32_t bg,
              KDFont::Size font = KDFont::Size::Small, int cx = k_cx,
              int w = k_panelW) {
  ctx->alignAndDrawString(s, KDPoint(cx - w / 2, y), KDSize(w, 20),
                          KDGlyph::Format{{col(fg), col(bg), font}, 0.5f, 0.f});
}

// Text with '\n', one line every 16 px
void lines(KDContext* ctx, const char* s, int y, uint32_t fg, uint32_t bg) {
  char line[40];
  while (*s) {
    int n = 0;
    while (s[n] && s[n] != '\n' && n < 39) {
      n++;
    }
    memcpy(line, s, n);
    line[n] = 0;
    centered(ctx, line, y, fg, bg);
    y += 16;
    s += n;
    if (*s == '\n') {
      s++;
    }
  }
}

/* The LED preview, computed pixel by pixel in bands of 12 rows and sent
 * with one call per band (a few calls per frame instead of hundreds of
 * small rectangles: the effects stay smooth on the calculator). */
constexpr int k_bandH = 12;
KDColor s_band[88 * k_bandH];

float coverage(float r, float d) {
  float c = r - d + 0.5f;
  return c < 0.f ? 0.f : (c > 1.f ? 1.f : c);
}

uint32_t over(uint32_t dst, uint32_t src, float a) {
  return a <= 0.f ? dst : (a >= 1.f ? src : mix(dst, src, static_cast<int>(a * 256)));
}

uint32_t diodePixel(int x, int y, int cx, int cy, int r, uint32_t v,
                    uint32_t bg) {
  bool off = v == 0;
  float fx = x + 0.5f - cx, fy = y + 0.5f - cy;
  float d = sqrtf(fx * fx + fy * fy);
  uint32_t p = bg;
  if (!off) {
    for (int k = 3; k >= 1; k--) {
      p = over(p, mix(bg, v, 70 - 18 * k), coverage(r + 5 * k, d));
    }
  }
  // legs
  if ((x >= cx - 8 && x < cx - 5 && y >= cy + r - 2 && y < cy + r + 18) ||
      (x >= cx + 5 && x < cx + 8 && y >= cy + r - 2 && y < cy + r + 13)) {
    p = 0xA0A4AE;
  }
  uint32_t body = off ? 0x4A4A52 : v;
  p = over(p, 0xB8BCC6, coverage(r + 1, d));
  p = over(p, body, coverage(r, d));
  // the rim at the bottom of the dome
  if (x >= cx - r - 3 && x < cx + r + 3 && y >= cy + r - 6 && y < cy + r - 1) {
    p = off ? 0x3A3A40 : mix(v, 0x000000, 60);
  }
  // a reflection
  float rx = x + 0.5f - (cx - r / 2 + 1), ry = y + 0.5f - (cy - r / 2 + 1);
  p = over(p, mix(body, 0xFFFFFF, 170), coverage(5, sqrtf(rx * rx + ry * ry)));
  return p;
}

void diode(KDContext* ctx, KDRect area, int cx, int cy, int r, Rgb c,
           uint32_t bg) {
  uint32_t v = pack(c);
  int w = area.width() > 88 ? 88 : area.width();
  for (int y0 = area.y(); y0 < area.bottom(); y0 += k_bandH) {
    int h = area.bottom() - y0;
    h = h > k_bandH ? k_bandH : h;
    for (int j = 0; j < h; j++) {
      for (int i = 0; i < w; i++) {
        s_band[j * w + i] =
            col(diodePixel(area.x() + i, y0 + j, cx, cy, r, v, bg));
      }
    }
    ctx->fillRectWithPixels(KDRect(area.x(), y0, w, h), s_band, nullptr);
  }
}

}  // namespace

/* ======================================================== controller */

Controller::Controller(Escher::Responder* parentResponder)
    : ViewController(parentResponder), m_view(this), m_state(&s_state) {}

void Controller::handleResponderChainEvent(ResponderChainEvent event) {
  if (event.type == ResponderChainEventType::HasBecomeFirst) {
    if (!isGameRow()) {
      m_state->row = static_cast<int>(Engine::mode());
    }
    m_state->shownColor = 0xFFFFFFFF;
    m_view.dirtyAll();
  } else {
    ViewController::handleResponderChainEvent(event);
  }
}

void Controller::selectRow(int row) {
  if (row < 0 || row >= k_numberOfRows || row == m_state->row) {
    return;
  }
  if (isGameRow()) {
    stopGame();
  }
  m_state->row = row;
  if (row < Engine::k_numberOfModes) {
    Engine::setMode(static_cast<Mode>(row));
  }
  m_view.dirtyAll();
}

bool Controller::handleEvent(Ion::Events::Event event) {
  State& s = *m_state;
  if (event == Ion::Events::Up || event == Ion::Events::Down) {
    selectRow(s.row + (event == Ion::Events::Up ? -1 : 1));
    return true;
  }
  if (!isGameRow()) {
    Mode m = static_cast<Mode>(s.row);
    if (event == Ion::Events::Left || event == Ion::Events::Right) {
      if (Engine::numberOfParams(m) > 0) {
        Engine::setParam(m, Engine::param(m) +
                                (event == Ion::Events::Left ? -1 : 1));
        m_view.dirty(k_panelRect);
      }
      return true;
    }
  }
  if (event == Ion::Events::Plus || event == Ion::Events::Minus) {
    Engine::setBrightness(Engine::brightness() +
                          (event == Ion::Events::Plus ? 1 : -1));
    m_view.dirty(k_panelRect);
    return true;
  }
  if (s.row == k_simonRow) {
    if (event == Ion::Events::OK || event == Ion::Events::EXE) {
      if (s.game == Game::Idle || s.game == Game::Lost) {
        startSimon();
      }
      return true;
    }
    const Ion::Events::Event keys[4] = {Ion::Events::One, Ion::Events::Two,
                                        Ion::Events::Three, Ion::Events::Four};
    for (int i = 0; i < 4; i++) {
      if (event == keys[i]) {
        simonPress(i);
        return true;
      }
    }
  }
  if (s.row == k_reflexRow &&
      (event == Ion::Events::OK || event == Ion::Events::EXE)) {
    if (s.game == Game::Wait || s.game == Game::Go) {
      reflexPress();
    } else {
      startReflex();
    }
    return true;
  }
  return false;
}

/* ---------------------------------------------------------------- Simon */

void Controller::startSimon() {
  State& s = *m_state;
  s_seed ^= now() * 2654435761u;
  for (uint8_t& v : s.sequence) {
    v = rnd() % 4;
  }
  s.length = 1;
  s.position = 0;
  s.showOn = false;
  s.lit = -1;
  s.game = Game::Show;
  s.t0 = now();
  Engine::hold({0, 0, 0});
  m_view.dirtyAll();
}

void Controller::simonPress(int button) {
  State& s = *m_state;
  if (s.game != Game::Input) {
    return;
  }
  s.lit = button;
  s.litUntil = now() + 260;
  Engine::hold(k_simonColors[button]);
  if (button != s.sequence[s.position]) {
    s.game = Game::Lost;
    s.t0 = now();
    s.showOn = true;
    if (s.length - 1 > s.simonRecord) {
      s.simonRecord = s.length - 1;
    }
    Engine::hold({255, 0, 0});
    m_view.dirtyAll();
    return;
  }
  s.position++;
  if (s.position >= s.length) {
    s.game = Game::Pause;
    s.t0 = now();
  }
  m_view.dirtyAll();
}

/* ------------------------------------------------------------- Reflexes */

void Controller::startReflex() {
  State& s = *m_state;
  s_seed ^= now() * 2654435761u;
  s.game = Game::Wait;
  s.goAt = now() + 1500 + rnd() % 3000;
  Engine::hold({70, 0, 0});
  m_view.dirtyAll();
}

void Controller::reflexPress() {
  State& s = *m_state;
  if (s.game == Game::Wait) {
    s.reaction = -1;
  } else {
    s.reaction = static_cast<int>(now() - s.t0);
    if (s.reflexRecord == 0 || s.reaction < s.reflexRecord) {
      s.reflexRecord = s.reaction;
    }
  }
  s.game = Game::Done;
  Engine::hold({0, 0, 0});
  m_view.dirtyAll();
}

void Controller::stopGame() {
  m_state->game = Game::Idle;
  m_state->lit = -1;
  Engine::release();
}

void Controller::leave() {
  if (isGameRow()) {
    stopGame();
  }
}

/* ---------------------------------------------------------------- frame */

bool Controller::frame() {
  State& s = *m_state;
  uint32_t t = now();
  bool redraw = false;
  if (s.lit >= 0 && t >= s.litUntil && s.game != Game::Lost) {
    s.lit = -1;
    Engine::hold({0, 0, 0});
    m_view.dirtyAll();
    redraw = true;
  }
  switch (s.game) {
    case Game::Show: {
      int onMs = 480 - s.length * 15;
      onMs = onMs < 230 ? 230 : onMs;
      if (!s.showOn && t - s.t0 >= 180) {
        s.showOn = true;
        s.t0 = t;
        Engine::hold(k_simonColors[s.sequence[s.position]]);
      } else if (s.showOn && t - s.t0 >= static_cast<uint32_t>(onMs)) {
        s.showOn = false;
        s.t0 = t;
        Engine::hold({0, 0, 0});
        s.position++;
        if (s.position >= s.length) {
          s.game = Game::Input;
          s.position = 0;
          m_view.dirtyAll();
          redraw = true;
        }
      }
      break;
    }
    case Game::Pause:
      if (t - s.t0 >= 700) {
        s.length = s.length < 40 ? s.length + 1 : 40;
        s.position = 0;
        s.showOn = false;
        s.game = Game::Show;
        s.t0 = t;
        m_view.dirtyAll();
        redraw = true;
      }
      break;
    case Game::Lost:
      if (s.showOn && t - s.t0 >= 900) {
        s.showOn = false;
        s.lit = -1;
        Engine::hold({0, 0, 0});
        m_view.dirtyAll();
        redraw = true;
      }
      break;
    case Game::Wait:
      if (t >= s.goAt) {
        // only the LED changes: the screen must not give it away
        s.game = Game::Go;
        s.t0 = t;
        Engine::hold({0, 255, 40});
      }
      break;
    case Game::Go:
      if (t - s.t0 > 2500) {
        s.reaction = -2;
        s.game = Game::Done;
        Engine::hold({0, 0, 0});
        m_view.dirtyAll();
        redraw = true;
      }
      break;
    default:
      break;
  }
  if (!isGameRow()) {
    uint32_t c = pack(Engine::color());
    if (c != s.shownColor) {
      s.shownColor = c;
      m_view.dirty(k_previewRect);
      redraw = true;
    }
    int m = Engine::morseCharacter();
    if (Engine::mode() == Mode::Morse && m != s.shownMorse) {
      s.shownMorse = m;
      m_view.dirty(k_morseRect);
      redraw = true;
    }
  }
  return redraw;
}

/* ============================================================== drawing */

void Controller::ContentView::drawRect(KDContext* ctx, KDRect rect) const {
  drawList(ctx);
  ctx->fillRect(k_panelRect, col(0xFFFFFF));
  int row = m_controller->m_state->row;
  if (row == k_simonRow) {
    drawSimon(ctx);
  } else if (row == k_reflexRow) {
    drawReflex(ctx);
  } else {
    drawPreview(ctx);
    drawEffect(ctx);
  }
}

void Controller::ContentView::drawList(KDContext* ctx) const {
  int sel = m_controller->m_state->row;
  ctx->fillRect(KDRect(0, 0, k_listW, 222), col(k_list));
  ctx->fillRect(KDRect(k_listW, 0, 2, 222), col(0xE0E3EA));
  for (int i = 0; i < k_numberOfRows; i++) {
    int y = 1 + i * k_rowH;
    uint32_t bg = i == sel ? k_select : k_list;
    if (i == sel) {
      ctx->fillRect(KDRect(0, y, k_listW, k_rowH), col(bg));
      ctx->fillRect(KDRect(0, y, 3, k_rowH), col(k_yellow));
    }
    if (i == k_simonRow) {
      ctx->fillRect(KDRect(6, y - 1, k_listW - 12, 1), col(0xD0D4DC));
    }
    // a dot of the colour of the effect
    uint32_t dot;
    if (i < Engine::k_numberOfModes) {
      Mode m = static_cast<Mode>(i);
      switch (m) {
        case Mode::Fixed:
        case Mode::Breath:
          dot = pack(Engine::hue(Engine::param(m)));
          break;
        case Mode::Rainbow:
          dot = 0x00C8FF;
          break;
        case Mode::Siren:
          dot = 0x1030FF;
          break;
        case Mode::Fire:
          dot = 0xFF6A00;
          break;
        case Mode::Disco:
          dot = 0xFF20C0;
          break;
        case Mode::Morse:
          dot = 0xC0C4CC;
          break;
        case Mode::Off:
          dot = 0x4A4A52;
          break;
        default:
          dot = k_yellow;
      }
    } else {
      dot = i == k_simonRow ? 0x00C830 : 0xFF3030;
    }
    ctx->fillAntialiasedCircle(KDPoint(8, y + 6), 4, col(dot), col(bg));
    const char* name = i < Engine::k_numberOfModes
                           ? Engine::modeName(static_cast<Mode>(i))
                           : k_gameNames[i - k_simonRow];
    bool running = i < Engine::k_numberOfModes &&
                   static_cast<int>(Engine::mode()) == i;
    text(ctx, name, 20, y + 3, running ? k_ink : 0x555A66, bg);
  }
}

void Controller::ContentView::drawPreview(KDContext* ctx) const {
  diode(ctx, k_previewRect, k_cx, k_ledY, k_ledR, Engine::color(), 0xFFFFFF);
}

void Controller::ContentView::drawEffect(KDContext* ctx) const {
  Mode m = static_cast<Mode>(m_controller->m_state->row);
  centered(ctx, Engine::modeName(m), 96, k_ink, 0xFFFFFF, KDFont::Size::Large);
  if (Engine::numberOfParams(m) > 0) {
    text(ctx, "<", k_panelX + 12, 122, 0xE09000, 0xFFFFFF, KDFont::Size::Large);
    text(ctx, ">", 320 - 22, 122, 0xE09000, 0xFFFFFF, KDFont::Size::Large);
    centered(ctx, Engine::paramName(m, Engine::param(m)), 124, 0x333333,
             0xFFFFFF);
  }
  // brightness
  text(ctx, "Luminosité", k_panelX + 10, 146, k_grey, 0xFFFFFF);
  for (int i = 0; i < 5; i++) {
    KDRect r(k_panelX + 96 + i * 16, 148, 12, 10);
    if (i < Engine::brightness()) {
      ctx->fillRect(r, col(k_yellow));
    } else {
      ctx->strokeRect(r, col(0xC8CCD4));
    }
  }
  if (m == Mode::Morse) {
    // the message, the letter being sent in yellow
    const char* msg = Engine::morseText();
    int n = strlen(msg);
    int cur = Engine::morseCharacter();
    int x = k_cx - n * 5;
    ctx->fillRect(k_morseRect, col(0xFFFFFF));
    for (int i = 0; i < n; i++) {
      char c[2] = {msg[i], 0};
      text(ctx, c, x + i * 10, 166, i == cur ? 0xE09000 : 0x333333, 0xFFFFFF,
           KDFont::Size::Large);
    }
    lines(ctx, "+/- : luminosité", 192, k_grey, 0xFFFFFF);
  } else {
    lines(ctx, Engine::modeHelp(m), 170, k_grey, 0xFFFFFF);
    centered(ctx, "< > réglage   +/- lumière", 204, 0xB0B4BC, 0xFFFFFF);
  }
}

void Controller::ContentView::drawSimon(KDContext* ctx) const {
  const State& s = *m_controller->m_state;
  for (int i = 0; i < 4; i++) {
    KDRect r(k_panelX + 14 + (i % 2) * 82, 6 + (i / 2) * 62, 76, 56);
    uint32_t c = pack(k_simonColors[i]);
    bool lit = s.lit == i;
    ctx->fillRect(r, col(lit ? c : mix(c, 0xFFFFFF, 190)));
    ctx->strokeRect(r, col(mix(c, 0x000000, 60)));
    centered(ctx, k_simonNames[i], r.y() + 20, lit ? 0xFFFFFF : mix(c, 0x000000, 80),
             lit ? c : mix(c, 0xFFFFFF, 190), KDFont::Size::Large,
             r.x() + r.width() / 2, 30);
  }
  const char* status;
  char score[32];
  switch (s.game) {
    case Game::Show:
      status = "Regarde la LED !";
      break;
    case Game::Input:
    case Game::Pause:
      status = "À toi : touches 1 à 4";
      break;
    case Game::Lost:
      status = "Perdu !";
      break;
    default:
      status = "Simon";
  }
  centered(ctx, status, 128, k_ink, 0xFFFFFF, KDFont::Size::Large);
  if (s.game == Game::Idle) {
    lines(ctx, "Retiens les couleurs de\nla LED et refais-les.", 152, k_grey,
          0xFFFFFF);
  } else {
    int done = s.game == Game::Lost ? s.length - 1 : s.length;
    strlcpy(score, "Manche : ", sizeof(score));
    int len = strlen(score);
    if (done >= 10) {
      score[len++] = '0' + done / 10;
    }
    score[len++] = '0' + done % 10;
    score[len] = 0;
    centered(ctx, score, 156, 0x333333, 0xFFFFFF);
  }
  strlcpy(score, "Record : ", sizeof(score));
  int len = strlen(score);
  if (s.simonRecord >= 10) {
    score[len++] = '0' + s.simonRecord / 10;
  }
  score[len++] = '0' + s.simonRecord % 10;
  score[len] = 0;
  centered(ctx, score, 186, k_grey, 0xFFFFFF);
  if (s.game == Game::Idle || s.game == Game::Lost) {
    centered(ctx, "OK : jouer", 204, 0xE09000, 0xFFFFFF);
  }
}

namespace {
void msText(char* out, int ms) {
  char tmp[8];
  int n = 0;
  do {
    tmp[n++] = '0' + ms % 10;
    ms /= 10;
  } while (ms);
  int i = 0;
  while (n) {
    out[i++] = tmp[--n];
  }
  strlcpy(out + i, " ms", 8);
}
}  // namespace

void Controller::ContentView::drawReflex(KDContext* ctx) const {
  const State& s = *m_controller->m_state;
  // the diode stays grey on the screen: only the real LED tells
  diode(ctx, k_previewRect, k_cx, k_ledY, k_ledR, {0, 0, 0}, 0xFFFFFF);
  char buf[32];
  switch (s.game) {
    case Game::Wait:
    case Game::Go:
      centered(ctx, "Regarde la LED...", 96, k_ink, 0xFFFFFF,
               KDFont::Size::Large);
      lines(ctx, "Dès qu'elle passe au\nvert : OK !", 126, k_grey, 0xFFFFFF);
      break;
    case Game::Done:
      if (s.reaction == -1) {
        centered(ctx, "Trop tôt !", 96, 0xE03020, 0xFFFFFF, KDFont::Size::Large);
      } else if (s.reaction == -2) {
        centered(ctx, "Trop lent !", 96, 0xE03020, 0xFFFFFF,
                 KDFont::Size::Large);
      } else {
        msText(buf, s.reaction);
        centered(ctx, buf, 96, k_ink, 0xFFFFFF, KDFont::Size::Large);
        centered(ctx,
                 s.reaction < 250   ? "Éclair !"
                 : s.reaction < 350 ? "Bien joué"
                                    : "Un peu lent",
                 124, 0x333333, 0xFFFFFF);
      }
      centered(ctx, "OK : rejouer", 204, 0xE09000, 0xFFFFFF);
      break;
    default:
      centered(ctx, "Réflexes", 96, k_ink, 0xFFFFFF, KDFont::Size::Large);
      lines(ctx, "La LED est rouge, puis\npasse au vert : appuie\nsur OK le plus vite\npossible !",
            122, k_grey, 0xFFFFFF);
      centered(ctx, "OK : jouer", 204, 0xE09000, 0xFFFFFF);
  }
  if (s.reflexRecord > 0) {
    strlcpy(buf, "Record : ", sizeof(buf));
    msText(buf + strlen(buf), s.reflexRecord);
    centered(ctx, buf, 186, k_grey, 0xFFFFFF);
  }
}

}  // namespace Led
