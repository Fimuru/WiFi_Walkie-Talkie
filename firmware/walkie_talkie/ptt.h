#pragma once

#include <stdint.h>

class PttButton {
public:
  void begin(int pin, uint32_t debounceMs);
  void update();

  bool     isPressed() const { return pressed_; }
  bool     justPressed() const { return justPressed_; }
  bool     justReleased() const { return justReleased_; }
  uint32_t heldMs() const;

  // Dipanggil saat setup(): true jika tombol ditahan terus selama holdMs sejak menyala
  bool checkBootHold(uint32_t holdMs, int ledPin);

private:
  int      pin_          = -1;
  uint32_t debounceMs_   = 25;
  bool     rawLast_      = true;
  bool     pressed_      = false;
  bool     justPressed_  = false;
  bool     justReleased_ = false;
  uint32_t lastEdgeMs_   = 0;
  uint32_t pressStartMs_ = 0;
};
