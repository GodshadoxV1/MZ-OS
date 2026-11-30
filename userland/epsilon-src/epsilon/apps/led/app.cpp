#include "app.h"

#include <apps/i18n.h>
#include <apps/icons/led_icon.h>
#include <escher/container.h>

namespace Led {

Escher::ThemedImage App::Descriptor::icon() const {
  return *ImageStore::LedIcon;
}

App* App::Snapshot::unpack(Escher::Container* container) {
  return new (container->currentAppBuffer()) App(this);
}

const App::Descriptor* App::Snapshot::descriptor() const {
  constexpr static Descriptor s_descriptor;
  return &s_descriptor;
}

App::App(Snapshot* snapshot)
    : Escher::App(snapshot, &m_controller),
      m_controller(&m_modalViewController) {}

void App::willBecomeInactive() {
  m_controller.leave();
  Escher::App::willBecomeInactive();
}

}  // namespace Led
