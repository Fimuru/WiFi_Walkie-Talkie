/*
 * t06_udp_ping.ino
 * Tahap Uji 6: Benchmark link Wi-Fi UDP (tanpa audio).
 *
 * Upload sketch yang SAMA ke Unit A dan Unit B.
 * Sesuaikan WIFI_SSID & WIFI_PASS dengan hotspot/router yang dipakai.
 *
 * Cara memulai uji 1000 paket (ukuran 248 byte, interval 7.5 ms):
 *   - Ketik 's' di Serial Monitor (115200 baud) pada salah satu unit, ATAU
 *   - Tekan tombol PTT (GPIO 13) pada salah satu unit.
 *
 * Output CSV untuk tools/serial_logger.py & tools/analyze_results.py:
 *   PING_SUMMARY,UDP,sent,received,tx_fail,pdr_pct,rtt_avg_ms,rtt_min_ms,rtt_p95_ms,rtt_max_ms,rssi_avg
 */

#include <Arduino.h>
#include <WiFi.h>
#include <AsyncUDP.h>
#include <esp_wifi.h>
#include <esp_timer.h>
#include <algorithm>

#define PIN_PTT       13
#define PIN_LED_TX     2

#define WIFI_SSID     "WalkieNet"
#define WIFI_PASS     "walkie123"
#define UDP_PORT      4210

constexpr uint16_t TOTAL_PACKETS = 1000;
constexpr uint32_t INTERVAL_US   = 7500;   // 7.5 ms
constexpr uint32_t TAIL_WAIT_MS  = 600;
constexpr uint8_t  PKT_MAGIC     = 0x57;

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

static AsyncUDP udp;
static uint16_t myId = 0;

static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static bool      peerReady = false;
static IPAddress peerIp;
static bool      peerAnnounce = false;

static volatile bool     benchActive = false;
static volatile uint16_t rxCount     = 0;
static volatile int32_t  rssiSum     = 0;
static volatile int8_t   rssiMin     = 0;
static volatile int8_t   rssiMax     = -127;
static float             rttMs[TOTAL_PACKETS];

static uint32_t lastHelloMs = 0;

static IPAddress getBroadcastIp() {
  uint32_t ip   = (uint32_t)WiFi.localIP();
  uint32_t mask = (uint32_t)WiFi.subnetMask();
  return IPAddress(ip | ~mask);
}

static void onUdpPacket(AsyncUDPPacket& packet) {
  const uint8_t* data = packet.data();
  const size_t len    = packet.length();
  if (!data || len < 8) return;

  const PingPacket* pkt = (const PingPacket*)data;
  if (pkt->magic != PKT_MAGIC || pkt->sender_id == myId) return;

  IPAddress srcIp = packet.remoteIP();
  portENTER_CRITICAL(&mux);
  if (!peerReady || peerIp != srcIp) {
    peerIp = srcIp;
    peerReady = true;
    peerAnnounce = true;
  }
  portEXIT_CRITICAL(&mux);

  const int8_t rssi = (int8_t)WiFi.RSSI();

  if (pkt->type == PKT_PING && len == sizeof(PingPacket)) {
    PingPacket pong = *pkt;
    pong.type      = PKT_PONG;
    pong.sender_id = myId;
    pong.echo_rssi = rssi;
    udp.writeTo((const uint8_t*)&pong, sizeof(pong), srcIp, UDP_PORT);
  } else if (pkt->type == PKT_PONG && len == sizeof(PingPacket)) {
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
  IPAddress target;
  portENTER_CRITICAL(&mux);
  const bool ready = peerReady;
  target = peerIp;
  rxCount = 0;
  rssiSum = 0;
  rssiMin = 0;
  rssiMax = -127;
  benchActive = true;
  portEXIT_CRITICAL(&mux);

  if (!ready) {
    benchActive = false;
    Serial.println("Peer belum ditemukan! Pastikan kedua unit di Wi-Fi yang sama.");
    return;
  }

  Serial.printf("\nMulai uji Wi-Fi UDP ke %s: %u paket x %u byte (interval %.1f ms)...\n",
                target.toString().c_str(), TOTAL_PACKETS,
                (unsigned)sizeof(PingPacket), INTERVAL_US / 1000.0f);
  digitalWrite(PIN_LED_TX, HIGH);

  PingPacket ping = {};
  ping.magic     = PKT_MAGIC;
  ping.type      = PKT_PING;
  ping.sender_id = myId;
  ping.len       = 240;

  uint32_t txFail = 0;
  int64_t nextSendUs = esp_timer_get_time();

  for (uint16_t seq = 0; seq < TOTAL_PACKETS; seq++) {
    while (esp_timer_get_time() < nextSendUs) {
      delayMicroseconds(100);
    }
    ping.seq   = seq;
    ping.tx_us = esp_timer_get_time();
    if (udp.writeTo((const uint8_t*)&ping, sizeof(ping), target, UDP_PORT) == 0) {
      txFail++;
    }
    nextSendUs += INTERVAL_US;
  }

  delay(TAIL_WAIT_MS);
  digitalWrite(PIN_LED_TX, LOW);

  portENTER_CRITICAL(&mux);
  benchActive = false;
  const uint16_t got  = rxCount;
  const int32_t  rSum = rssiSum;
  const int8_t   rMin = rssiMin;
  const int8_t   rMax = rssiMax;
  portEXIT_CRITICAL(&mux);

  const float pdr = 100.0f * (float)got / (float)TOTAL_PACKETS;
  float rttAvg = 0.0f, rttMin = 0.0f, rttP95 = 0.0f, rttMax = 0.0f;
  float rssiAvg = (float)WiFi.RSSI();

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

  Serial.println("--- HASIL BENCHMARK WI-FI UDP ---");
  Serial.printf("Terkirim : %u | Diterima : %u | TX Fail : %lu\n",
                TOTAL_PACKETS, got, (unsigned long)txFail);
  Serial.printf("PDR      : %.2f %%\n", pdr);
  Serial.printf("RTT (ms) : avg=%.2f  min=%.2f  p95=%.2f  max=%.2f\n",
                rttAvg, rttMin, rttP95, rttMax);
  Serial.printf("RSSI(dBm): avg=%.1f  min=%d  max=%d\n", rssiAvg, rMin, rMax);
  Serial.printf("PING_SUMMARY,UDP,%u,%u,%lu,%.2f,%.2f,%.2f,%.2f,%.2f,%.1f\n\n",
                TOTAL_PACKETS, got, (unsigned long)txFail, pdr,
                rttAvg, rttMin, rttP95, rttMax, rssiAvg);
}

void setup() {
  Serial.begin(115200);
  delay(300);

  pinMode(PIN_PTT, INPUT_PULLUP);
  pinMode(PIN_LED_TX, OUTPUT);
  digitalWrite(PIN_LED_TX, LOW);

  Serial.println("\n=== t06_udp_ping: Benchmark Link Wi-Fi UDP ===");
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // Wajib: nonaktifkan power-save agar latensi rendah
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  Serial.printf("Menghubungkan ke Wi-Fi '%s'", WIFI_SSID);
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
  }
  Serial.println();

  uint8_t mac[6];
  esp_wifi_get_mac(WIFI_IF_STA, mac);
  myId = ((uint16_t)mac[4] << 8) | mac[5];

  if (!udp.listen(UDP_PORT)) {
    Serial.println("ERROR: Gagal membuka port UDP!");
    while (true) delay(1000);
  }
  udp.onPacket(onUdpPacket);

  Serial.printf("Terhubung! IP=%s | ID=0x%04X | RSSI=%d dBm | Port=%d\n",
                WiFi.localIP().toString().c_str(), myId, WiFi.RSSI(), UDP_PORT);
  Serial.println("Menunggu peer... Ketik 's' atau tekan PTT untuk mulai uji 1000 paket.");
}

void loop() {
  if (peerAnnounce) {
    IPAddress ip;
    portENTER_CRITICAL(&mux);
    ip = peerIp;
    peerAnnounce = false;
    portEXIT_CRITICAL(&mux);
    Serial.printf("Peer ditemukan: %s\n", ip.toString().c_str());
  }

  const uint32_t now = millis();
  if (WiFi.status() == WL_CONNECTED && (now - lastHelloMs >= 1000)) {
    lastHelloMs = now;
    PingPacket hello = {};
    hello.magic     = PKT_MAGIC;
    hello.type      = PKT_HELLO;
    hello.sender_id = myId;
    hello.len       = 0;
    udp.writeTo((const uint8_t*)&hello, 8, getBroadcastIp(), UDP_PORT);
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
