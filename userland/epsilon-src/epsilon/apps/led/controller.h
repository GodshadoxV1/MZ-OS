#pragma once

#include <escher/view.h>
#include <escher/view_controller.h>
#include <stdint.h>

#include "engine.h"

namespace Led {

class Controller : public Escher::ViewController {
 public:
  Controller(Escher::Responder* parentResponder);
  Escher::View* view() override { return &m_view; }
  bool handleEvent(Ion::Events::Event event) override;
  // One animation step (40 ms). Returns true to redraw.
  bool frame();
  // The app is closing: give the LED back
  void leave();

  // Rows of the list: the effects, then the games
  constexpr static int k_simonRow = Engine::k_numberOfModes;
  constexpr static int k_reflexRow = Engine::k_numberOfModes + 1;
  constexpr static int k_numberOfRows = Engine::k_numberOfModes + 2;

  enum class Game : uint8_t { Idle, Show, Input, Pause, Lost, Wait, Go, Done };

  struct State {
    int row = 0;
    Game game = Game::Idle;
    uint32_t t0 = 0;  // start of the current step
    // Simon
    uint8_t sequence[40] = {};
    int length = 0;
    int position = 0;   // shown or typed so far
    int lit = -1;       // button lit on the screen
    uint32_t litUntil = 0;
    int simonRecord = 0;
    bool showOn = false;
    // Reflexes
    uint32_t goAt = 0;
    int reaction = -1;  // ms, -1: too early, -2: too slow
    int reflexRecord = 0;
    // what is on the screen, to redraw only changes
    uint32_t shownColor = 0xFFFFFFFF;
    int shownMorse = -2;
  };

 protected:
  void handleResponderChainEvent(ResponderChainEvent event) override;

 private:
  class ContentView : public Escher::View {
   public:
    ContentView(Controller* c) : m_controller(c) {}
    void drawRect(KDContext* ctx, KDRect rect) const override;
    void dirty(KDRect r) { markRectAsDirty(r); }
    void dirtyAll() { markWholeFrameAsDirty(); }

   private:
    void drawList(KDContext* ctx) const;
    void drawPreview(KDContext* ctx) const;
    void drawEffect(KDContext* ctx) const;
    void drawSimon(KDContext* ctx) const;
    void drawReflex(KDContext* ctx) const;
    Controller* m_controller;
  };

  bool isGameRow() const { return m_state->row >= k_simonRow; }
  void selectRow(int row);
  void startSimon();
  void simonPress(int button);
  void startReflex();
  void reflexPress();
  void stopGame();

  ContentView m_view;
  State* m_state;
};

}  // namespace Led
