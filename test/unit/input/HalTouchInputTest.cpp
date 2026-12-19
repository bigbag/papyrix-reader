#include <Arduino.h>
#include <InputManager.h>
#include <MappedInputManager.h>
#include <TargetConfig.h>
#include <Wire.h>

#if PAPYRIX_TARGET_MURPHY_M4
#include "MurphyM4TouchFixture.h"
#endif
#include "hal/Input.h"
#include "test_utils.h"

InputManager inputManager;
MappedInputManager mappedInputManager(inputManager);

int main() {
  TestUtils::TestRunner runner("GT911 HAL input");
  using namespace papyrix;
#if PAPYRIX_TARGET_MURPHY_M4
  MurphyM4TouchFixture fixture;
#endif
  Wire.reset();
  Wire.setPresent(0x5D, true);
  Wire.setWideAddress(0x5D);
  testSetManualMillis(100);
  EventQueue queue;
  hal::Input input;
  runner.expectTrue(input.init(queue).ok(), "touch input initializes");
  inputManager.stopSampling();
#if PAPYRIX_TARGET_MURPHY_M4
  fixture.waitPaused();
  auto frame = MurphyM4TouchFixture::frame(0);
#endif
  const auto poll = [&](uint8_t status) {
#if PAPYRIX_TARGET_MURPHY_M4
    if (status != 0) frame = MurphyM4TouchFixture::frame(status & 0x0F ? 1 : 0);
    fixture.step(static_cast<uint32_t>(millis()) + 50, frame);
#else
    Wire.setRegister(0x5D, 0x814E, status);
    testManualMillisValue += 50;
#endif
    input.poll();
  };
  Event event{};
  poll(0);
#if !PAPYRIX_TARGET_MURPHY_M4
  constexpr int irq = PAPYRIX_TARGET_STICKY ? 21 : 10;
  const auto waitMs = [&]() {
    const auto start = millis();
    input.waitForNextPoll(50);
    return millis() - start;
  };
  runner.expectEq(50UL, waitMs(), "idle polling retains the full delay without a report");
  runner.expectTrue(testInterruptHandlers[irq] != nullptr, "GT911 listens on the board interrupt pin");
  if (testInterruptHandlers[irq]) testInterruptHandlers[irq]();
  runner.expectEq(10UL, waitMs(), "a short interrupt pulse wakes the next poll");
  input.poll();
  runner.expectFalse(queue.pop(event), "an interrupt without a report does not emit a gesture");
  runner.expectEq(10UL, waitMs(), "GT911 can raise the interrupt before the report is ready");
  input.poll();
  runner.expectEq(10UL, waitMs(), "a delayed report gets a second retry");
  input.poll();
  runner.expectEq(50UL, waitMs(), "one pulse does not keep the reader awake");
  for (int i = 0; i < 3; ++i) {
    if (testInterruptHandlers[irq]) testInterruptHandlers[irq]();
    runner.expectEq(10UL, waitMs(), "an empty interrupt burst shares one retry window");
    input.poll();
  }
  if (testInterruptHandlers[irq]) testInterruptHandlers[irq]();
  runner.expectEq(50UL, waitMs(), "continued empty interrupts cannot bypass the idle wait");
  Wire.setRegister(0x5D, 0x814E, 0x80);
  input.poll();
  runner.expectEq(50UL, waitMs(), "a report during the idle wait consumes the pending interrupt");
  if (testInterruptHandlers[irq]) testInterruptHandlers[irq]();
  Wire.setRegister(0x5D, 0x814E, 0x80);
  input.poll();
  runner.expectEq(50UL, waitMs(), "a ready frame consumes an interrupt between the wait and the poll");
  if (testInterruptHandlers[irq]) testInterruptHandlers[irq]();
  input.waitForNextPoll(10);
  Wire.setRegister(0x5D, 0x814E, 0x80);
  input.poll();
  runner.expectEq(50UL, waitMs(), "a fresh report ends the interrupt retry window");
#endif
  poll(0x90);
  poll(0);
  runner.expectFalse(queue.pop(event), "held Home does not emit an early Back or Tap");
  poll(0x80);
#if PAPYRIX_TARGET_STICKY || PAPYRIX_TARGET_MURPHY_M4
  runner.expectFalse(queue.pop(event), "board has no capacitive Home key");
#else
  runner.expectTrue(queue.pop(event) && event.type == EventType::ButtonPress && event.button == Button::Back,
                    "first Home release after an unchanged idle poll emits Back");
#endif
  poll(0);
  runner.expectFalse(queue.pop(event), "acknowledged Home release does not repeat");

  board::suppressTouchUntilIdle();
  poll(0);
  Wire.setRegister(0x5D, 0x8150, 100);
  Wire.setRegister(0x5D, 0x8152, 200);
  poll(0x81);
  runner.expectFalse(queue.pop(event), "first contact after a refresh holds events until release");
  runner.expectTrue(input.hasPendingInteraction(), "a held contact prevents Clock standby");
#if !PAPYRIX_TARGET_MURPHY_M4
  runner.expectEq(10UL, waitMs(), "a pending release keeps active polling");
  testManualMillisValue += board::TapClassifier::STALE_CONTACT_MS;
  poll(0);
  runner.expectEq(50UL, waitMs(), "unchanged reports cannot hold fast polling indefinitely");
  if (testInterruptHandlers[irq]) testInterruptHandlers[irq]();
  runner.expectEq(10UL, waitMs(), "an interrupt ends the wait for a late release");
  input.poll();
  runner.expectEq(10UL, waitMs(), "a late release can become ready after its interrupt");
#endif
  poll(0);
  runner.expectFalse(queue.pop(event), "unchanged held contact emits nothing");
  runner.expectTrue(input.hasPendingInteraction(), "an unchanged contact still prevents Clock standby");
  poll(0x80);
  runner.expectTrue(queue.pop(event) && event.type == EventType::Tap, "first post-refresh contact emits Tap");
  runner.expectEq(uint32_t{0}, input.userIdleTimeMs(), "an accepted tap records activity without consuming its action");
  runner.expectFalse(queue.pop(event), "release emits a single Tap");
  runner.expectFalse(input.hasPendingInteraction(), "a consumed touch release permits Clock standby");
  const auto lastTapMs = static_cast<uint32_t>(millis());
  testManualMillisValue += 123;
  input.resetIdleTimer();
  runner.expectEq(uint32_t{0}, input.idleTimeMs(), "network keep-awake resets only the sleep timer");
  runner.expectEq(uint32_t{123}, input.userIdleTimeMs(), "touch inactivity survives network keep-awake");

  poll(0x81);
  runner.expectFalse(queue.pop(event), "second contact holds events until release");
  board::suppressTouchUntilIdle();
  poll(0);
  poll(0x81);
  poll(0x80);
  runner.expectFalse(queue.pop(event), "refresh during a held contact cannot create a tap");
  runner.expectFalse(input.hasPendingInteraction(), "a canceled gesture does not block Clock after release");
  runner.expectEq(static_cast<uint32_t>(millis()) - lastTapMs, input.userIdleTimeMs(),
                  "a suppressed contact does not restore the light");
#if !PAPYRIX_TARGET_MURPHY_M4
  poll(0x81);
  runner.expectEq(10UL, waitMs(), "new contact resumes active polling");
  Wire.setPresent(0x5D, false);
  testManualMillisValue += board::TapClassifier::STALE_CONTACT_MS;
  input.poll();
  runner.expectEq(50UL, waitMs(), "a disconnected controller cannot hold fast polling");
  runner.expectFalse(queue.pop(event), "a stale contact is not a tap");
#else
  fixture.releaseForStop();
#endif
  input.shutdown();
#if !PAPYRIX_TARGET_MURPHY_M4
  runner.expectTrue(testInterruptHandlers[irq] == nullptr, "shutdown detaches the GT911 interrupt");
  runner.expectEq(50UL, waitMs(), "shutdown restores normal waits");
#endif
  cleanupMockTasks();
  testManualMillisEnabled = false;
  return runner.allPassed() ? 0 : 1;
}
