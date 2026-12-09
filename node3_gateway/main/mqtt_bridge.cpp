// mqtt_bridge.cpp – bkz. mqtt_bridge.h
// MQTT_ENABLED 0 : Wi-Fi'ye baglanilmaz, radyo ESPNOW_CHANNEL'da sabitlenir.
//                  Tum yayinlar sadece seri porta "@MQ topic json" yazilir.
// MQTT_ENABLED 1 : AP'ye baglanir, esp-mqtt ile Pi'deki Mosquitto'ya yayinlar.
//                  Baglanti yokken alarm/erisim/olay mesajlari 50'lik kuyrukta
//                  bekler, telemetri ve stats atilir. CAN ve ESP-NOW hic durmaz.
#include "mqtt_bridge.h"
#include "config.h"
#include "platform.h"
#include "espnow_protocol.h"
#include "gw_core.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include <cstring>
#include <string>
#include <deque>
#include <sys/time.h>
#if MQTT_ENABLED
#include "mqtt_client.h"
#include "esp_netif_sntp.h"
#endif

static volatile bool    s_wifiUp   = false;
static volatile bool    s_mqttUp   = false;
static volatile uint8_t s_apChannel = 0;
static volatile bool    s_justConnected = false;

bool    wifiConnected()   { return s_wifiUp; }
bool    mqttConnected()   { return s_mqttUp; }
uint8_t wifiChannel()     { return s_apChannel; }
// Node 4 kanali beacon ile kendisi buluyor: AP kanalinin ESPNOW_CHANNEL'dan
// farkli olmasi artik hata degil.
bool    channelMismatch() { return false; }

int wifiRssi() {
  if (!s_wifiUp) return 0;
  wifi_ap_record_t ap;
  return esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
}

int64_t netEpochMs() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  if (tv.tv_sec < 1700000000) return -1;      // saat hic ayarlanmamis (1970)
  return (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}

// ---------------------------------------------------------------------
// Wi-Fi
// ---------------------------------------------------------------------
static void onWifiEvent(void*, esp_event_base_t base, int32_t id, void* data) {
  if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
#if MQTT_ENABLED
    esp_wifi_connect();
#endif
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_CONNECTED) {
    auto* ev = (wifi_event_sta_connected_t*)data;
    s_apChannel = ev->channel;
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    s_wifiUp = false;
#if MQTT_ENABLED
    esp_wifi_connect();                        // olay tabanli yeniden deneme
#endif
  } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    s_wifiUp = true;
    s_justConnected = true;
  }
}

void netBegin() {
  esp_err_t e = nvs_flash_init();
  if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    nvs_flash_init();
  }
  esp_netif_init();
  esp_event_loop_create_default();
  esp_netif_create_default_wifi_sta();
  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  esp_wifi_init(&cfg);
  esp_wifi_set_storage(WIFI_STORAGE_RAM);
  esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, onWifiEvent, nullptr);
  esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, onWifiEvent, nullptr);
  esp_wifi_set_mode(WIFI_MODE_STA);
#if MQTT_ENABLED
  wifi_config_t wc = {};
  strncpy((char*)wc.sta.ssid, WIFI_SSID, sizeof(wc.sta.ssid));
  strncpy((char*)wc.sta.password, WIFI_PASSWORD, sizeof(wc.sta.password));
  wc.sta.threshold.authmode = WIFI_AUTH_OPEN;
  esp_wifi_set_config(WIFI_IF_STA, &wc);
#endif
  esp_wifi_start();
  esp_wifi_set_ps(WIFI_PS_NONE);               // = WiFi.setSleep(false): ESP-NOW paket kacirmasin
#if MQTT_ENABLED
  LOG("WIFI", "AP'ye baglaniliyor: %s (beklenmeden devam)", WIFI_SSID);
#else
  esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE);
  LOG("WIFI", "MQTT_ENABLED 0: AP'ye baglanilmiyor, radyo kanal %d'da sabit", ESPNOW_CHANNEL);
#endif
}

// ---------------------------------------------------------------------
// MQTT
// ---------------------------------------------------------------------
#if MQTT_ENABLED
struct Pending { std::string topic, json; int qos; bool retain; };
static std::deque<Pending> s_queue;
static uint32_t s_queueDropped = 0;
static esp_mqtt_client_handle_t s_client = nullptr;
static volatile bool s_mqttJustUp = false;

// Gelen komutlar (medchain/cmd/#): MQTT gorevinden ana donguye kuyrukla
struct CmdIn { char topic[48]; char data[96]; };
static QueueHandle_t s_cmdQ = nullptr;

static void onMqttEvent(void*, esp_event_base_t, int32_t id, void* data) {
  switch ((esp_mqtt_event_id_t)id) {
    case MQTT_EVENT_CONNECTED:
      s_mqttUp = true;  s_mqttJustUp = true;
      esp_mqtt_client_subscribe(s_client, TOPIC_ROOT "/cmd/#", 1);
      break;
    case MQTT_EVENT_DISCONNECTED: s_mqttUp = false; break;
    case MQTT_EVENT_DATA: {
      auto* ev = (esp_mqtt_event_handle_t)data;
      if (!s_cmdQ || ev->current_data_offset != 0) break;   // parcali buyuk mesaj: yok say
      CmdIn c = {};
      memcpy(c.topic, ev->topic, ev->topic_len < 47 ? ev->topic_len : 47);
      memcpy(c.data, ev->data, ev->data_len < 95 ? ev->data_len : 95);
      xQueueSend(s_cmdQ, &c, 0);
      break;
    }
    default: break;
  }
}

// "medchain/cmd/run": {"run":true} / {"run":false} / "start" / "stop" / 1 / 0
static void handleCmd(const CmdIn& c) {
  if (strcmp(c.topic, TOPIC_ROOT "/cmd/run") != 0) {
    LOG("MQTT", "Bilinmeyen komut: %s", c.topic);
    return;
  }
  const char* d = c.data;
  bool run;
  if (strstr(d, "true") || strstr(d, "start") || strstr(d, "basla") || strcmp(d, "1") == 0 ||
      strstr(d, ":1"))
    run = true;
  else if (strstr(d, "false") || strstr(d, "stop") || strstr(d, "durdur") || strcmp(d, "0") == 0 ||
           strstr(d, ":0"))
    run = false;
  else {
    LOG("MQTT", "cmd/run anlasilmadi: %s", d);
    return;
  }
  LOG("MQTT", "Komut alindi: %s %s", c.topic, d);
  gwSetRun(run, "dashboard");
}

void mqttBegin() {
  static char uri[64];
  snprintf(uri, sizeof(uri), "mqtt://%s:%d", MQTT_HOST, MQTT_PORT);
  esp_mqtt_client_config_t c = {};
  c.broker.address.uri = uri;
  c.credentials.client_id = MQTT_CLIENT_ID;
  if (MQTT_USER[0]) {
    c.credentials.username = MQTT_USER;
    c.credentials.authentication.password = MQTT_PASS;
  }
  c.session.last_will.topic  = TOPIC_ROOT "/gateway/status";
  c.session.last_will.msg    = "{\"online\":false}";
  c.session.last_will.qos    = 1;
  c.session.last_will.retain = 1;
  c.session.keepalive = 10;                    // guc kesilince LWT ~15 s'de yayinlanir
  c.network.reconnect_timeout_ms = 3000;
  s_cmdQ = xQueueCreate(4, sizeof(CmdIn));
  s_client = esp_mqtt_client_init(&c);
  esp_mqtt_client_register_event(s_client, MQTT_EVENT_ANY, onMqttEvent, nullptr);
  esp_mqtt_client_start(s_client);
  LOG("MQTT", "Broker: %s", uri);

  esp_sntp_config_t sc = ESP_NETIF_SNTP_DEFAULT_CONFIG(SNTP_SERVER);
  esp_netif_sntp_init(&sc);
}

static bool rawPublish(const char* topic, const char* json, int qos, bool retain) {
  // enqueue: bloklamaz, QoS1 mesaji outbox'ta PUBACK'e kadar tutulur
  return esp_mqtt_client_enqueue(s_client, topic, json, 0, qos, retain, true) >= 0;
}

void netPublish(const char* topic, const char* json, int qos, bool retain) {
#if SERIAL_MQ_MIRROR
  printf("@MQ %s %s\n", topic, json);
#endif
  if (s_mqttUp && s_queue.empty() && rawPublish(topic, json, qos, retain)) return;
  // Baglanti yok: sadece kalici olmasi gerekenler bekler (README 9)
  bool keep = strstr(topic, "/alarm") || strstr(topic, "/access") || strstr(topic, "/event");
  if (!keep) return;                           // telemetri / stats / status atilir
  if (s_queue.size() >= MQTT_QUEUE_LEN) { s_queue.pop_front(); s_queueDropped++; }
  s_queue.push_back({topic, json, qos, retain});
}

void mqttService() {
  static bool lastWifi = false, lastMqtt = false;
  if (s_justConnected) {
    s_justConnected = false;
    LOG("WIFI", "Baglandi. AP kanali %u (ESP-NOW da bu kanalda; Node 4 beacon ile bulur)", s_apChannel);
  }
  if (lastWifi && !s_wifiUp) LOG("WIFI", "Baglanti koptu, yeniden deneniyor");
  if (s_mqttJustUp) {
    s_mqttJustUp = false;
    LOG("MQTT", "Baglandi. Kuyrukta %u mesaj%s", (unsigned)s_queue.size(),
        s_queueDropped ? " (bazilari kuyruk dolunca atildi)" : "");
    gwRepublishAll();                          // retained durumlar + gateway/status
  }
  if (lastMqtt && !s_mqttUp) LOG("MQTT", "Baglanti koptu");
  CmdIn cmd;
  while (s_cmdQ && xQueueReceive(s_cmdQ, &cmd, 0) == pdTRUE) handleCmd(cmd);
  lastWifi = s_wifiUp;
  lastMqtt = s_mqttUp;
  // Kuyrugu sirayla bosalt (dongu basina birkac mesaj)
  for (int i = 0; i < 5 && s_mqttUp && !s_queue.empty(); i++) {
    Pending& p = s_queue.front();
    if (!rawPublish(p.topic.c_str(), p.json.c_str(), p.qos, p.retain)) break;
    s_queue.pop_front();
  }
}

#else   // ---------------- MQTT_ENABLED 0 ----------------
void mqttBegin() { LOG("MQTT", "MQTT_ENABLED 0 -> yayinlar sadece seri porta (@MQ satirlari)"); }
void mqttService() {}
void netPublish(const char* topic, const char* json, int, bool) {
#if SERIAL_MQ_MIRROR
  printf("@MQ %s %s\n", topic, json);
#else
  (void)topic; (void)json;
#endif
}
#endif
