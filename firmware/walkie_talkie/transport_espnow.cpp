#include "transport_espnow.h"
#include "audio_packet.h"
#include "config.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <string.h>

TransportEspNow* TransportEspNow::instance_ = nullptr;
static const uint8_t kBroadcastMac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

bool TransportEspNow::begin(uint16_t myId, RxHandler handler) {
  myId_      = myId;
  rxHandler_ = handler;
  instance_  = this;

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_ps(WIFI_PS_NONE);
  esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE);

  if (esp_now_init() != ESP_OK) {
    return false;
  }

  esp_now_register_send_cb(onSentStatic);
  esp_now_register_recv_cb(onRecvStatic);
  registerPeer(kBroadcastMac);

  uint8_t mac[6] = {0};
  esp_wifi_get_mac(WIFI_IF_STA, mac);
  Serial.printf("[ESPNOW] Siap di channel %d | MAC %02X:%02X:%02X:%02X:%02X:%02X\n",
                ESPNOW_CHANNEL, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return true;
}

void TransportEspNow::registerPeer(const uint8_t* mac) {
  if (esp_now_is_peer_exist(mac)) return;
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, mac, 6);
  peer.channel = ESPNOW_CHANNEL;
  peer.encrypt = false;
  esp_now_add_peer(&peer);
}

bool TransportEspNow::hasPeer() const {
  portENTER_CRITICAL(&mux_);
  bool known = peerKnown_;
  portEXIT_CRITICAL(&mux_);
  return known;
}

bool TransportEspNow::send(const uint8_t* data, size_t len) {
  if (!data || len == 0 || len > sizeof(AudioPacket)) return false;

  uint8_t target[6];
  portENTER_CRITICAL(&mux_);
  if (peerKnown_) {
    memcpy(target, peerMac_, 6);
  } else {
    memcpy(target, kBroadcastMac, 6);
  }
  portEXIT_CRITICAL(&mux_);

  return esp_now_send(target, data, len) == ESP_OK;
}

void TransportEspNow::loop() {
  if (peerKnown_ && !peerLogged_) {
    uint8_t mac[6];
    portENTER_CRITICAL(&mux_);
    memcpy(mac, peerMac_, 6);
    peerLogged_ = true;
    portEXIT_CRITICAL(&mux_);
    Serial.printf("[ESPNOW] Peer ditemukan: %02X:%02X:%02X:%02X:%02X:%02X\n",
                  mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  }

  const uint32_t now = millis();
  if (now - lastHelloMs_ >= HELLO_INTERVAL_MS) {
    lastHelloMs_ = now;
    PacketHeader hello = {};
    hello.magic     = PKT_MAGIC;
    hello.type      = PKT_HELLO;
    hello.seq       = 0;
    hello.sender_id = myId_;
    hello.len       = 0;
    esp_now_send(kBroadcastMac, (const uint8_t*)&hello, sizeof(hello));
  }
}

uint32_t TransportEspNow::txFailCount() const {
  portENTER_CRITICAL(&mux_);
  uint32_t v = txCbFail_;
  portEXIT_CRITICAL(&mux_);
  return v;
}

void TransportEspNow::resetTxFailCount() {
  portENTER_CRITICAL(&mux_);
  txCbFail_ = 0;
  portEXIT_CRITICAL(&mux_);
}

void TransportEspNow::handleSent(esp_now_send_status_t status) {
  if (status != ESP_NOW_SEND_SUCCESS) {
    portENTER_CRITICAL(&mux_);
    txCbFail_++;
    portEXIT_CRITICAL(&mux_);
  }
}

void TransportEspNow::handleRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  if (!info || !data || len < (int)sizeof(PacketHeader)) return;
  const PacketHeader* h = (const PacketHeader*)data;
  if (h->magic != PKT_MAGIC || h->sender_id == myId_) return;

  bool isNew = false;
  portENTER_CRITICAL(&mux_);
  if (!peerKnown_ || memcmp(peerMac_, info->src_addr, 6) != 0) {
    memcpy(peerMac_, info->src_addr, 6);
    peerKnown_  = true;
    peerLogged_ = false;
    isNew = true;
  }
  portEXIT_CRITICAL(&mux_);

  if (isNew) {
    registerPeer(info->src_addr);
  }

  const int8_t rssi = (info->rx_ctrl != nullptr) ? (int8_t)info->rx_ctrl->rssi : 0;
  if (rxHandler_) {
    rxHandler_(data, (size_t)len, rssi);
  }
}

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 5, 0)
void TransportEspNow::onSentStatic(const wifi_tx_info_t* info, esp_now_send_status_t status) {
  (void)info;
  if (instance_) instance_->handleSent(status);
}
#else
void TransportEspNow::onSentStatic(const uint8_t* mac, esp_now_send_status_t status) {
  (void)mac;
  if (instance_) instance_->handleSent(status);
}
#endif

void TransportEspNow::onRecvStatic(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  if (instance_) instance_->handleRecv(info, data, len);
}
