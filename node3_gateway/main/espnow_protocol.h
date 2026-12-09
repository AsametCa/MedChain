// =====================================================================
//  MedChain · espnow_protocol.h  —  Node 4 <-> Node 3 ESP-NOW paketleri
//  Kaynak: esp_now/README.md bolum 4.  Node 3, Node 4 ve PC mock testinde
//  BIREBIR ayni dosya (MedChain_Dokumanlar/sistem/guncelle.sh kopyalar).
//  #pragma pack(1), little-endian. Ilk byte her zaman msg_type.
// =====================================================================
#pragma once
#include <stdint.h>

// Varsayilan kanal. Node 3 Wi-Fi'ye BAGLI DEGILKEN radyosunu bu kanalda tutar.
// Node 4 kanali kendisi bulur (Node 3'un BEACON'ini tarar): AP kanali 6 olmak
// zorunda degil. Node 4 taramaya bu kanaldan baslar (en hizli bulma).
#define ESPNOW_CHANNEL 6

enum : uint8_t {
  MSG_TELEMETRY = 0x01,
  MSG_EVENT     = 0x02,
  MSG_PING      = 0x10,
  MSG_PONG      = 0x11,
  MSG_BEACON    = 0x12,   // Node 3 -> broadcast, 100 ms'de bir: "buradayim, kanalim bu, calis/bekle"
};

constexpr uint32_t BEACON_INTERVAL_MS = 100;   // Node 3 beacon araligi (10/s, 4 byte: yuk ihmal edilir)

enum : uint8_t {
  EVT_SHOCK        = 0x20,
  EVT_DROP         = 0x21,
  EVT_FLIP         = 0x22,
  EVT_TEMP_HIGH    = 0x23,
  EVT_TEMP_LOW     = 0x24,
  EVT_SENSOR_FAULT = 0x2F,
};

// TelemetryMsg.flags bitleri
enum : uint8_t {
  TFLAG_TEMP_ALARM = 1 << 0,
  TFLAG_FLIPPED    = 1 << 1,
  TFLAG_IMU_FAULT  = 1 << 2,
  TFLAG_ENV_FAULT  = 1 << 3,
};

#pragma pack(push, 1)
struct TelemetryMsg {        // 15 byte
  uint8_t  msg_type;         // MSG_TELEMETRY
  uint8_t  node_id;          // 4
  uint16_t seq;
  uint32_t uptime_ms;
  int16_t  temp_cx100;       // °C × 100
  uint16_t rh_x100;          // %RH × 100
  uint16_t accel_mag_mg;     // son 1 s'deki en yuksek |a|, mg
  uint8_t  flags;            // bit0 temp alarm, bit1 flipped, bit2 imu fault, bit3 env fault
};

struct EventMsg {            // 20 byte
  uint8_t  msg_type;         // MSG_EVENT
  uint8_t  node_id;          // 4
  uint16_t seq;
  uint32_t uptime_ms;
  uint8_t  event;            // EVT_*
  uint8_t  active;           // 1 basladi / 0 bitti
  uint8_t  severity;         // 0..3
  uint8_t  saturated;        // 1 = ±16 g tavani
  uint16_t peak_mg;
  uint16_t freefall_ms;
  uint16_t est_height_mm;
  int16_t  temp_cx100;
};

struct PingMsg {             // 8 byte  (PONG ayni yapi, msg_type = MSG_PONG)
  uint8_t  msg_type;         // MSG_PING veya MSG_PONG
  uint8_t  node_id;          // PING: 3 · PONG: 4
  uint16_t seq;              // PONG'da PING'in seq'i aynen
  uint32_t t_send_us;        // Node 3'un zaman damgasi (us), PONG'da aynen geri
};

struct BeaconMsg {           // 4 byte  Node 3 -> FF:FF:FF:FF:FF:FF
  uint8_t  msg_type;         // MSG_BEACON
  uint8_t  node_id;          // 3
  uint8_t  channel;          // Node 3'un radyosunun su anki kanali (1..13)
  uint8_t  run;              // 1 = sistem calisiyor (dashboard "Baslat"), 0 = bekle
};
#pragma pack(pop)

static_assert(sizeof(TelemetryMsg) == 15, "TelemetryMsg boyutu");
static_assert(sizeof(EventMsg) == 20, "EventMsg boyutu");
static_assert(sizeof(PingMsg) == 8, "PingMsg boyutu");
static_assert(sizeof(BeaconMsg) == 4, "BeaconMsg boyutu");

static inline const char* espnowEventName(uint8_t ev) {
  switch (ev) {
    case EVT_SHOCK:        return "SHOCK";
    case EVT_DROP:         return "DROP";
    case EVT_FLIP:         return "FLIP";
    case EVT_TEMP_HIGH:    return "TEMP_HIGH";
    case EVT_TEMP_LOW:     return "TEMP_LOW";
    case EVT_SENSOR_FAULT: return "SENSOR_FAULT";
    default:               return nullptr;
  }
}
