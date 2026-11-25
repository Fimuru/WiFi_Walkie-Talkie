#pragma once

#include "config.h"

namespace ModeStore {
  TransportMode load(TransportMode fallback);
  void          save(TransportMode mode);
  TransportMode toggleWireless(TransportMode current);
  const char*   modeName(TransportMode mode);
}
