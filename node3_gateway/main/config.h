// =====================================================================
//  MedChain · Node 3 – Gateway (ESP-IDF surumu)
//  config.h : sureler, bayraklar, ag bilgileri
//  Hedef: ESP32 DevKit V1 (ESP32-WROOM-32), ESP-IDF v6.1
//
//  Bu dosya SAF C++'tir (IDF basligi yok). Pin tipleri platform.h'tadir.
// =====================================================================
#pragma once
#include <stdint.h>

// ---------------------------------------------------------------------
// 1) Derleme bayraklari
// ---------------------------------------------------------------------
// 1 -> Wi-Fi'ye baglanir ve MQTT'ye yayinlar (Raspberry Pi gerekir).
// 0 -> Wi-Fi'ye BAGLANMAZ, radyo ESPNOW_CHANNEL'da sabitlenir, tum JSON'lar
//      sadece seri porta "@MQ <topic> <json>" satiri olarak yazilir.
//      (Pi yokken 3 dugumlu test bu modda yapilir.)
#define MQTT_ENABLED     1

#define CAN_ENABLED      1   // 0 -> TWAI hic baslatilmaz
#define CAN_SNIFFER      0   // 1 -> her CAN cercevesi ham olarak seri porta
#define PING_ENABLED     1   // gecikme olcumu (CAN + ESP-NOW PING/PONG)
#define LATENCY_LOG      0   // 1 -> her RTT olcumu CSV: node;link;rtt_us;one_way_us
#define ESPNOW_TEST_LOG  0   // 1 -> her ESP-NOW paketinde CSV: seq;rssi;len
#define OLED_ENABLED     1   // SSD1306 0x3C bulunamazsa kendiliginden devre disi

// 1 -> her yayin seri porta "@MQ topic json" olarak da yazilir.
// Gateway USB'ye bagliyken tum trafigi seri porttan izlemeyi saglar.
#define SERIAL_MQ_MIRROR 1

// ---------------------------------------------------------------------
// 2) Kimlik
// ---------------------------------------------------------------------
constexpr uint8_t NODE_ID = 3;

// ---------------------------------------------------------------------
// 3) Sureler (ms)
// ---------------------------------------------------------------------
constexpr uint32_t NODE_TIMEOUT_CAN_MS    = 2000;
constexpr uint32_t NODE_TIMEOUT_ESPNOW_MS = 3000;
constexpr uint32_t STATUS_REPUBLISH_MS    = 5000;
constexpr uint32_t HEARTBEAT_MS           = 500;
constexpr uint32_t STATS_MS               = 5000;
constexpr uint32_t PING_INTERVAL_MS       = 1000;
constexpr uint32_t PING_TIMEOUT_MS        = 500;
constexpr uint32_t CAN_STATUS_POLL_MS     = 1000;
constexpr uint32_t OLED_PERIOD_MS         = 500;    // 2 Hz
constexpr uint16_t LATENCY_WINDOW         = 100;    // son 100 olcum
constexpr uint16_t MQTT_QUEUE_LEN         = 50;
constexpr float    RSSI_EMA_ALPHA         = 0.2f;

// ---------------------------------------------------------------------
// 4) Ag bilgileri
// ---------------------------------------------------------------------
// WIFI_SSID, WIFI_PASSWORD ve MQTT_HOST wifi_secrets.h'tadir (git'e girmez).
// wifi_secrets.example.h dosyasini wifi_secrets.h adiyla kopyalayip doldurun.
#if __has_include("wifi_secrets.h")
#include "wifi_secrets.h"
#elif MQTT_ENABLED
#error "main/wifi_secrets.h yok: wifi_secrets.example.h dosyasini kopyalayip doldurun."
#else
#define WIFI_SSID       ""
#define WIFI_PASSWORD   ""
#define MQTT_HOST       ""
#endif
#define MQTT_PORT       1883
#define MQTT_CLIENT_ID  "medchain-gw"
#define MQTT_USER       ""                  // broker sifresiz (yerel ag)
#define MQTT_PASS       ""
#define SNTP_SERVER     MQTT_HOST           // Pi'de chrony varsa; yoksa ts = null
#define TOPIC_ROOT      "medchain"
// ESPNOW_CHANNEL (6) espnow_protocol.h'tadir.
