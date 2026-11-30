#pragma once

#include <escher/timer.h>
#include <ion.h>

namespace Escher {

class RunLoop {
 public:
  RunLoop();
  void run();
  void runWhile(bool (*callback)(void* ctx), void* ctx);

 protected:
  virtual bool dispatchEvent(Ion::Events::Event e) = 0;
  virtual int numberOfTimers();
  virtual Timer* timerAtIndex(int i);
  virtual void listenToExternalEvents() = 0;
  /* Userland animations: when animationPeriod() > 0 (in ms), events are waited
   * for at most that long and animationFrame() is called on every step. */
  virtual int animationPeriod() { return 0; }
  virtual void animationFrame() {}

 private:
  // Returns true while the Termination event is not fired.
  bool step();
  int m_time;
  /* When the Termination event is fired in a run loop, this bool is set to
   * true so that all parent run loops are stopped. */
  bool m_breakAllLoops;
};

}  // namespace Escher
