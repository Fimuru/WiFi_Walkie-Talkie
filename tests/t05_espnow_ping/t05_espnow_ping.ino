/*
 * t05_espnow_ping.ino
 * Tahap Uji 5: Benchmark link ESP-NOW (tanpa audio).
 *
 * Upload sketch yang SAMA ke Unit A dan Unit B.
 * Kedua unit otomatis saling menemukan lewat broadcast HELLO.
 *
 * Cara memulai uji 1000 paket (ukuran 248 byte, interval 7.5 ms):
 *   - Ketik 's' di Serial Monitor (115200 baud) pada salah satu unit, ATAU
 *   - Tekan tombol PTT (GPIO 13) pada salah satu unit.
 *
 * Output CSV untuk tools/serial_logger.py & tools/analyze_results.py:
 *   PING_SUMMARY,ESPNOW,sent,received,tx_fail,pdr_pct,rtt_avg_ms,rtt_min_ms,rtt_p95_ms,rtt_max_ms,rssi_avg
 */

#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_timer.h>
#include <esp_idf_version.h>
#include <algorithm>

#define PIN_PTT           13
#define PIN_LED_TX         2
#define ESPNOW_CHANNEL     1

constexpr uint16_t TOTAL_PACKETS  = 1000;
constexpr uint32_t INTERVAL_US    = 7500;   // 7.5 ms (sama dengan paket audio)
constexpr uint32_t TAIL_WAIT_MS   = 500;
constexpr uint8_t  PKT_MAGIC      = 0x57;

enum PingPktType : uint8_t {
  PKT_HELLO = 1,
  PKT_PING  = 5,
  PKT_PONG  = 6
};

struct __attribute__((packed)) PingPacket {
  uint8_t  magic;
  uint8_t  type;
  uint16_t seq;
  uint16_t sender_id;
  uint16_t len;
  int64_t  tx_us;
  int8_t   echo_rssi;
  uint8_t  padding[240 - sizeof(int64_t) - sizeof(int8_t)];
};
static_assert(sizeof(PingPacket) == 248, "Ukuran paket benchmark harus 248 byte");

static const uint8_t BROADCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static uint8_t  myMac[6]   = {0};
static uint16_t myId       = 0;

static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static bool    peerReady   = false;
static uint8_t peerMac[6]  = {0};
static bool    needAddPeer = false;

static volatile bool     benchActive   = false;
static volatile uint16_t rxCount       = 0;
static volatile uint32_t txCbFail      = 0;
static volatile int32_t  rssiSum       = 0;
static volatile int8_t   rssiMin       = 0;
static volatile int8_t   rssiMax       = -127;
static float             rttMs[TOTAL_PACKETS];

static uint32_t lastHelloMs = 0;

static void registerPeerIfNeeded(const uint8_t* mac) {
  if (esp_now_is_peer_exist(mac)) return;
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, mac, 6);
  peer.channel = ESPNOW_CHANNEL;
  peer.encrypt = false;
  esp_now_add_peer(&peer);
}

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 5, 0)
static void onEspNowSent(const wifi_tx_info_t* info, esp_now_send_status_t status) {
  (void)info;
#else
static void onEspNowSent(const uint8_t* mac, esp_now_send_status_t status) {
  (void)mac;
#endif
  if (status != ESP_NOW_SEND_SUCCESS) {
    txCbFail++;
  }
}

static void onEspNowRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  if (!info || !data || len < 8) return;
  const PingPacket* pkt = (const PingPacket*)data;
  if (pkt->magic != PKT_MAGIC || pkt->sender_id == myId) return;

  const int8_t rssi = (info->rx_ctrl != nullptr) ? (int8_t)info->rx_ctrl->rssi : 0;

  // Simpan MAC peer bila belum dikenal
  bool isNewPeer = false;
  portENTER_CRITICAL(&mux);
  if (!peerReady || memcmp(peerMac, info->src_addr, 6) != 0) {
    memcpy(peerMac, info->src_addr, 6);
    peerReady = true;
    needAddPeer = true;
    isNewPeer = true;
  }
  portEXIT_CRITICAL(&mux);

  if (isNewPeer) {
    registerPeerIfNeeded(info->src_addr);
  }

  if (pkt->type == PKT_PING && len == (int)sizeof(PingPacket)) {
    PingPacket pong = *pkt;
    pong.type = PKT_PONG;
    pong.sender_id = myId;
    pong.echo_rssi = rssi;
    esp_now_send(info->src_addr, (const uint8_t*)&pong, sizeof(pong));
  } else if (pkt->type == PKT_PONG && len == (int)sizeof(PingPacket)) {
    const int64_t nowUs = esp_timer_get_time();
    const float rtt = (float)(nowUs - pkt->tx_us) / 1000.0f;

    portENTER_CRITICAL(&mux);
    if (benchActive && rxCount < TOTAL_PACKETS) {
      rttMs[rxCount] = rtt;
      rxCount++;
      rssiSum += rssi;
      if (rxCount == 1 || rssi < rssiMin) rssiMin = rssi;
      if (rxCount == 1 || rssi > rssiMax) rssiMax = rssi;
    }
    portEXIT_CRITICAL(&mux);
  }
}

static void runBenchmark() {
  uint8_t target[6];
  portENTER_CRITICAL(&mux);
  const bool ready = peerReady;
  memcpy(target, peerMac, 6);
  rxCount  = 0;
  txCbFail = 0;
  rssiSum  = 0;
  rssiMin  = 0;
  rssiMax  = -127;
  benchActive = true;
  portEXIT_CRITICAL(&mux);

  if (!ready) {
    benchActive = false;
    Serial.println("Peer belum ditemukan! Pastikan unit kedua menyala di channel yang sama.");
    return;
  }

  Serial.printf("\nMulai uji ESP-NOW: %u paket x %u byte (interval %.1f ms)...\n",
                TOTAL_PACKETS, (unsigned)sizeof(PingPacket), INTERVAL_US / 1000.0f);
  digitalWrite(PIN_LED_TX, HIGH);

  PingPacket ping = {};
  ping.magic     = PKT_MAGIC;
  ping.type      = PKT_PING;
  ping.sender_id = myId;
  ping.len       = 240;

  uint32_t txApiFail = 0;
  int64_t nextSendUs = esp_timer_get_time();

  for (uint16_t seq = 0; seq < TOTAL_PACKETS; seq++) {
    while (esp_timer_get_time() < nextSendUs) {
      delayMicroseconds(100);
    }
    ping.seq   = seq;
    ping.tx_us = esp_timer_get_time();
    if (esp_now_send(target, (const uint8_t*)&ping, sizeof(ping)) != ESP_OK) {
      txApiFail++;
    }
    nextSendUs += INTERVAL_US;
  }

  delay(TAIL_WAIT_MS);
  digitalWrite(PIN_LED_TX, LOW);

  portENTER_CRITICAL(&mux);
  benchActive = false;
  const uint16_t got      = rxCount;
  const uint32_t failTot  = txApiFail + txCbFail;
  const int32_t  rSum     = rssiSum;
  const int8_t   rMin     = rssiMin;
  const int8_t   rMax     = rssiMax;
  portEXIT_CRITICAL(&mux);

  const float pdr = 100.0f * (float)got / (float)TOTAL_PACKETS;
  float rttAvg = 0.0f, rttMin = 0.0f, rttP95 = 0.0f, rttMax = 0.0f;
  float rssiAvg = 0.0f;

  if (got > 0) {
    double sum = 0.0;
    for (uint16_t i = 0; i < got; i++) sum += rttMs[i];
    std::sort(rttMs, rttMs + got);
    rttAvg = (float)(sum / (double)got);
    rttMin = rttMs[0];
    rttMax = rttMs[got - 1];
    uint16_t idx95 = (uint16_t)((got - 1) * 0.95f);
    rttP95 = rttMs[idx95];
    rssiAvg = (float)rSum / (float)got;
  }

  Serial.println("--- HASIL BENCHMARK ESP-NOW ---");
  Serial.printf("Terkirim : %u | Diterima : %u | TX Fail : %lu\n",
                TOTAL_PACKETS, got, (unsigned long)failTot);
  Serial.printf("PDR      : %.2f %%\n", pdr);
  Serial.printf("RTT (ms) : avg=%.2f  min=%.2f  p95=%.2f  max=%.2f\n",
                rttAvg, rttMin, rttP95, rttMax);
  Serial.printf("RSSI(dBm): avg=%.1f  min=%d  max=%d\n", rssiAvg, rMin, rMax);
  Serial.printf("PING_SUMMARY,ESPNOW,%u,%u,%lu,%.2f,%.2f,%.2f,%.2f,%.2f,%.1f\n\n",
                TOTAL_PACKETS, got, (unsigned long)failTot, pdr,
                rttAvg, rttMin, rttP95, rttMax, rssiAvg);
}

void setup() {
  Serial.begin(115200);
  delay(300);

  pinMode(PIN_PTT, INPUT_PULLUP);
  pinMode(PIN_LED_TX, OUTPUT);
  digitalWrite(PIN_LED_TX, LOW);

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_ps(WIFI_PS_NONE);
  esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE);

  esp_wifi_get_mac(WIFI_IF_STA, myMac);
  myId = ((uint16_t)myMac[4] << 8) | myMac[5];

  if (esp_now_init() != ESP_OK) {
    Serial.println("ERROR: esp_now_init gagal!");
    while (true) delay(1000);
  }
  esp_now_register_send_cb(onEspNowSent);
  esp_now_register_recv_cb(onEspNowRecv);
  registerPeerIfNeeded(BROADCAST_MAC);

  Serial.println("\n=== t05_espnow_ping: Benchmark Link ESP-NOW ===");
  Serial.printf("MAC : %02X:%02X:%02X:%02X:%02X:%02X (ID=0x%04X, ch=%d)\n",
                myMac[0], myMac[1], myMac[2], myMac[3], myMac[4], myMac[5],
                myId, ESPNOW_CHANNEL);
  Serial.println("Menunggu peer... Ketik 's' atau tekan PTT untuk mulai uji 1000 paket.");
}

void loop() {
  if (needAddPeer) {
    uint8_t mac[6];
    portENTER_CRITICAL(&mux);
    memcpy(mac, peerMac, 6);
    needAddPeer = false;
    portEXIT_CRITICAL(&mux);
    Serial.printf("Peer ditemukan: %02X:%02X:%02X:%02X:%02X:%02X\n",
                  mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  }

  const uint32_t now = millis();
  if (now - lastHelloMs >= 1000) {
    lastHelloMs = now;
    PingPacket hello = {};
    hello.magic     = PKT_MAGIC;
    hello.type      = PKT_HELLO;
    hello.sender_id = myId;
    hello.len       = 0;
    esp_now_send(BROADCAST_MAC, (const uint8_t*)&hello, 8);
  }

  bool trigger = false;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == 's' || c == 'S') trigger = true;
  }
  if (digitalRead(PIN_PTT) == LOW) {
    delay(40);
    if (digitalRead(PIN_PTT) == LOW) {
      while (digitalRead(PIN_PTT) == LOW) delay(10);
      trigger = true;
    }
  }

  if (trigger) {
    runBenchmark();
  }
  delay(5);
}
