#pragma once

#include <apps/i18n.h>
#include <escher/app.h>

#include "controller.h"

namespace Led {

/* NUMLED: the LED app. A list of effects on the left (they keep running in
 * every app once chosen), a live preview of the LED on the right, and two
 * games played with the LED: Simon and Reflexes. */
class App : public Escher::App {
 public:
  class Descriptor : public Escher::App::Descriptor {
   public:
    I18n::Message name() const override { return I18n::Message::LedApp; }
    I18n::Message upperName() const override {
      return I18n::Message::LedAppCapital;
    }
    Escher::ThemedImage icon() const override;
  };

  class Snapshot : public Escher::App::Snapshot {
   public:
    App* unpack(Escher::Container* container) override;
    const Descriptor* descriptor() const override;
  };

  static App* app() { return static_cast<App*>(Escher::App::app()); }

  int animationPeriod() override { return 40; }
  bool animationFrame() override { return m_controller.frame(); }
  void willBecomeInactive() override;

 private:
  App(Snapshot* snapshot);
  Controller m_controller;
};

}  // namespace Led
