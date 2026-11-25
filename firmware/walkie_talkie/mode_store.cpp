#include "mode_store.h"
#include <Preferences.h>

namespace ModeStore {

static constexpr const char* kNamespace = "walkie";
static constexpr const char* kKeyMode   = "mode";

TransportMode load(TransportMode fallback) {
  Preferences prefs;
  if (!prefs.begin(kNamespace, true)) {
    return fallback;
  }
  uint8_t val = prefs.getUChar(kKeyMode, (uint8_t)fallback);
  prefs.end();
  if (val > TRANSPORT_UDP) {
    return fallback;
  }
  return (TransportMode)val;
}

void save(TransportMode mode) {
  if (mode == TRANSPORT_LOOPBACK) return;  // Jangan simpan mode loopback ke NVS
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) {
    return;
  }
  prefs.putUChar(kKeyMode, (uint8_t)mode);
  prefs.end();
}

TransportMode toggleWireless(TransportMode current) {
  return (current == TRANSPORT_ESPNOW) ? TRANSPORT_UDP : TRANSPORT_ESPNOW;
}

const char* modeName(TransportMode mode) {
  switch (mode) {
    case TRANSPORT_ESPNOW:   return "ESPNOW";
    case TRANSPORT_UDP:      return "UDP";
    case TRANSPORT_LOOPBACK: return "LOOPBACK";
    default:                 return "UNKNOWN";
  }
}

}  // namespace ModeStore
