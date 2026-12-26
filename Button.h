// Measures how long the USER (PRG) button is held, in a small task of its own. The main loop
// can stop for seconds while it connects to the broker, which would make a short press look long.
#pragma once
#include <Arduino.h>

class Button {
public:
  void begin(uint8_t buttonPin) {
    pin = buttonPin;
    pinMode(pin, INPUT_PULLUP);
    presses = xQueueCreate(4, sizeof(uint32_t));
    xTaskCreate(taskEntry, "button", 2048, this, 2, nullptr);
  }

  // How long the button has been held so far, 0 = not pressed
  uint32_t heldMs() const { return held; }

  // Returns true once for each press, when the button is released
  bool released(uint32_t &durationMs) { return xQueueReceive(presses, &durationMs, 0) == pdTRUE; }

private:
  uint8_t pin = 0;
  QueueHandle_t presses = nullptr;
  volatile uint32_t held = 0;

  static void taskEntry(void *self) { static_cast<Button *>(self)->run(); }

  void run() {
    const uint32_t STEP_MS = 20;      // Longer than the contacts bounce
    uint32_t downMs = 0;
    bool down = false;
    for (;;) {
      bool pressed = digitalRead(pin) == LOW;
      if (pressed && !down) {
        downMs = millis();
      } else if (pressed) {
        held = millis() - downMs;
      } else if (down) {
        uint32_t duration = millis() - downMs;
        held = 0;
        xQueueSend(presses, &duration, 0);
      }
      down = pressed;
      vTaskDelay(pdMS_TO_TICKS(STEP_MS));
    }
  }
};
