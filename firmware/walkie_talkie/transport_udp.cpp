#include "transport_udp.h"
#include "audio_packet.h"
#include "config.h"

#include <Arduino.h>
#include <WiFi.h>

bool TransportUdp::begin(uint16_t myId, RxHandler handler) {
  myId_      = myId;
  rxHandler_ = handler;

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // Wajib: power-save menambah latensi > 100 ms
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  Serial.printf("[UDP] Menghubungkan ke Wi-Fi '%s'", WIFI_SSID);
  const uint32_t startMs = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - startMs) < 10000) {
    delay(250);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    startUdpListener();
  } else {
    Serial.println("[UDP] Belum tersambung (akan terus mencoba di background)...");
  }
  return true;
}

void TransportUdp::startUdpListener() {
  if (listening_) return;
  if (udp_.listen(UDP_PORT)) {
    udp_.onPacket([this](AsyncUDPPacket& packet) {
      this->handlePacket(packet);
    });
    listening_ = true;
    Serial.printf("[UDP] Siap! IP=%s | Port=%d | RSSI=%d dBm\n",
                  WiFi.localIP().toString().c_str(), UDP_PORT, WiFi.RSSI());
  }
}

IPAddress TransportUdp::broadcastIp() const {
  uint32_t ip   = (uint32_t)WiFi.localIP();
  uint32_t mask = (uint32_t)WiFi.subnetMask();
  return IPAddress(ip | ~mask);
}

bool TransportUdp::hasPeer() const {
  portENTER_CRITICAL(&mux_);
  bool known = peerKnown_;
  portEXIT_CRITICAL(&mux_);
  return known;
}

bool TransportUdp::send(const uint8_t* data, size_t len) {
  if (!data || len == 0 || WiFi.status() != WL_CONNECTED || !listening_) {
    portENTER_CRITICAL(&mux_);
    txFail_++;
    portEXIT_CRITICAL(&mux_);
    return false;
  }

  IPAddress target;
  portENTER_CRITICAL(&mux_);
  if (peerKnown_) {
    target = peerIp_;
  } else {
    target = broadcastIp();
  }
  portEXIT_CRITICAL(&mux_);

  size_t sent = udp_.writeTo(data, len, target, UDP_PORT);
  if (sent != len) {
    portENTER_CRITICAL(&mux_);
    txFail_++;
    portEXIT_CRITICAL(&mux_);
    return false;
  }
  return true;
}

void TransportUdp::loop() {
  const uint32_t now = millis();

  if (WiFi.status() != WL_CONNECTED) {
    if (now - lastRetryMs_ >= 5000) {
      lastRetryMs_ = now;
      Serial.println("[UDP] Wi-Fi terputus, mencoba sambung ulang...");
      WiFi.reconnect();
    }
    return;
  }

  if (!listening_) {
    startUdpListener();
  }

  if (peerKnown_ && !peerLogged_) {
    IPAddress ip;
    portENTER_CRITICAL(&mux_);
    ip = peerIp_;
    peerLogged_ = true;
    portEXIT_CRITICAL(&mux_);
    Serial.printf("[UDP] Peer ditemukan: %s\n", ip.toString().c_str());
  }

  if (now - lastHelloMs_ >= HELLO_INTERVAL_MS) {
    lastHelloMs_ = now;
    PacketHeader hello = {};
    hello.magic     = PKT_MAGIC;
    hello.type      = PKT_HELLO;
    hello.seq       = 0;
    hello.sender_id = myId_;
    hello.len       = 0;
    udp_.writeTo((const uint8_t*)&hello, sizeof(hello), broadcastIp(), UDP_PORT);
  }
}

uint32_t TransportUdp::txFailCount() const {
  portENTER_CRITICAL(&mux_);
  uint32_t v = txFail_;
  portEXIT_CRITICAL(&mux_);
  return v;
}

void TransportUdp::resetTxFailCount() {
  portENTER_CRITICAL(&mux_);
  txFail_ = 0;
  portEXIT_CRITICAL(&mux_);
}

void TransportUdp::handlePacket(AsyncUDPPacket& packet) {
  const uint8_t* data = packet.data();
  const size_t len    = packet.length();
  if (!data || len < sizeof(PacketHeader)) return;

  const PacketHeader* h = (const PacketHeader*)data;
  if (h->magic != PKT_MAGIC || h->sender_id == myId_) return;

  IPAddress src = packet.remoteIP();
  portENTER_CRITICAL(&mux_);
  if (!peerKnown_ || peerIp_ != src) {
    peerIp_     = src;
    peerKnown_  = true;
    peerLogged_ = false;
  }
  portEXIT_CRITICAL(&mux_);

  if (rxHandler_) {
    rxHandler_(data, len, (int8_t)WiFi.RSSI());
  }
}
