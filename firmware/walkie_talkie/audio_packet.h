#pragma once

#include <stddef.h>
#include <stdint.h>

constexpr uint8_t PKT_MAGIC   = 0x57;  // 'W'
constexpr size_t  MAX_PAYLOAD = 240;   // 120 sampel x 2 byte (batas payload ESP-NOW 250 B)

enum PacketType : uint8_t {
  PKT_HELLO     = 1,
  PKT_PTT_START = 2,
  PKT_AUDIO     = 3,
  PKT_PTT_END   = 4,
  PKT_PING      = 5,
  PKT_PONG      = 6
};

struct __attribute__((packed)) PacketHeader {
  uint8_t  magic;      // 0x57 'W'
  uint8_t  type;       // PacketType
  uint16_t seq;        // nomor urut (wrap 65535)
  uint16_t sender_id;  // 2 byte terakhir MAC untuk mengabaikan paket sendiri
  uint16_t len;        // panjang payload dalam byte
};
static_assert(sizeof(PacketHeader) == 8, "PacketHeader harus tepat 8 byte");

struct __attribute__((packed)) AudioPacket {
  PacketHeader hdr;
  uint8_t      payload[MAX_PAYLOAD];
};
static_assert(sizeof(AudioPacket) == 248, "AudioPacket harus tepat 248 byte");

struct __attribute__((packed)) PingPayload {
  int64_t tx_us;
};
