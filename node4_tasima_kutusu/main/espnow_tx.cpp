// espnow_tx.cpp – Node 4 -> Node 3 ESP-NOW (README bolum 9, esp_now/README.md)
//
// * Telemetri: 1 s'de bir, FAIL olursa tekrar YOK.
// * Olay: kuyruga alinir. FAIL -> 50 ms arayla en fazla 3 tekrar (ayni seq).
//   Hepsi basarisizsa olay 10'luk kuyrukta "park" edilir; ilk basarili
//   gonderimden (baglanti dondu) sonra sirayla yeniden yollanir. Park
//   edilen olay yeniden yollanirken YENI seq alir: Node 3 ilk denemenin
//   bosluğunu radyo kaybi olarak sayar, gec gelen paketi "yeniden baslama"
//   sanip sayaci bozmaz.
// * PING gelince (callback sadece kopyalar) dongunun basinda PONG gonderilir.
// * Callback'lerde is yok: sonuc/paket FreeRTOS kuyruguna kopyalanir.
//   ESP-NOW gonderim sonuclari gonderim sirasiyla gelir; hangi sonucun hangi
//   pakete ait oldugu "ucusta" FIFO'su ile eslenir.
// * KANAL TARAMA: Node 3 bulundugu kanalda 100 ms'de bir BEACON yayinlar
//   (Wi-Fi'ye bagliyken AP'nin kanali). Node 4 acilista ESPNOW_CHANNEL'dan
//   baslayarak 1..13 kanallarini SCAN_DWELL_MS dinler, beacon'i duyunca o
//   kanala kilitlenir ve gateway MAC'ini beacon'dan ogrenir (unicast, ACK'li).
//   Kilitliyken LINK_LOST_MS boyunca beacon/PING gelmezse yeniden tarar.
//   Tarama sirasinda telemetri gonderilmez; olaylar kuyrukta bekler.
// * GATEWAY_MAC doluysa sadece o MAC'in beacon'i kabul edilir.
#include "config.h"

#if ESPNOW_ENABLED
#include "transport.h"
#include "report.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"


enum Kind : uint8_t { K_TEL = 0, K_EVT, K_PONG };

static QueueHandle_t s_resQ  = nullptr;   // callback -> ana dongu: gonderim sonucu
static QueueHandle_t s_pingQ = nullptr;   // callback -> ana dongu: gelen PING
static QueueHandle_t s_bcnQ  = nullptr;   // callback -> ana dongu: gelen BEACON
struct PingIn { PingMsg msg; uint8_t mac[6]; };
struct BeaconIn { BeaconMsg msg; uint8_t mac[6]; };

static bool    s_ready    = false;
static bool    s_unicast  = false;        // gateway MAC'i biliniyor mu
static uint8_t s_gw[6]    = {};
static bool    s_fixedGw  = false;        // GATEWAY_MAC config.h'ta elle verilmis

// Kanal tarama durumu
static bool     s_locked    = false;      // Node 3'un kanali bulundu mu
static uint8_t  s_curCh     = ESPNOW_CHANNEL;
static uint8_t  s_scanStep  = 0;          // tarama sirasindaki konum
static uint32_t s_dwellFrom = 0;
static uint32_t s_lastHeard = 0;          // Node 3'ten son beacon/PING
static uint32_t s_scanFrom  = 0;
static bool     s_sysRun    = false;      // Node 3 beacon'indaki run bayragi

// Ucustaki paketlerin turleri (sonuc sirasiyla eslenir)
static Kind    s_inflight[8];
static uint8_t s_inHead = 0, s_inCount = 0;

// Olay kuyrugu
struct EvSlot {
  EventMsg msg;
  uint8_t  attempts;      // bu turda yapilan deneme sayisi
  bool     parked;        // 1+EVENT_RETRY deneme basarisiz -> baglanti bekliyor
};
static EvSlot   s_evq[EVENT_QUEUE_LEN];
static uint8_t  s_evHead = 0, s_evCount = 0;
static bool     s_evWaiting = false;      // bas olay icin sonuc bekleniyor
static uint32_t s_evNextTry = 0;
static uint32_t s_evDropped = 0;

static uint32_t s_telOk = 0, s_telFail = 0;
#if !TX_STUB_LOG_TELEMETRY
static uint32_t s_lastFailLog = 0;
#endif

// ---------------------------------------------------------------------
// Callback'ler (Wi-Fi gorevi) – sadece kopyala
// ---------------------------------------------------------------------
static void onSent(const esp_now_send_info_t*, esp_now_send_status_t status) {
  uint8_t ok = status == ESP_NOW_SEND_SUCCESS;
  xQueueSend(s_resQ, &ok, 0);
}

static void onRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  if (len == (int)sizeof(BeaconMsg) && data[0] == MSG_BEACON) {
    BeaconIn b;
    memcpy(&b.msg, data, sizeof(BeaconMsg));
    memcpy(b.mac, info->src_addr, 6);
    xQueueSend(s_bcnQ, &b, 0);
    return;
  }
  if (len != (int)sizeof(PingMsg) || data[0] != MSG_PING) return;
  PingIn p;
  memcpy(&p.msg, data, sizeof(PingMsg));
  memcpy(p.mac, info->src_addr, 6);
  xQueueSend(s_pingQ, &p, 0);
}

// ---------------------------------------------------------------------
// Yardimcilar
// ---------------------------------------------------------------------
static void macStr(const uint8_t m[6], char* b, size_t n) {
  snprintf(b, n, "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
}

static bool addPeer(const uint8_t mac[6]) {
  if (esp_now_is_peer_exist(mac)) return true;
  esp_now_peer_info_t p = {};
  memcpy(p.peer_addr, mac, 6);
  p.channel = 0;            // 0 = radyonun o anki kanali (tarama ile degisir)
  p.ifidx   = WIFI_IF_STA;
  p.encrypt = false;
  esp_err_t e = esp_now_add_peer(&p);
  if (e != ESP_OK) LOG("TX", "HATA: peer eklenemedi: %s", esp_err_to_name(e));
  return e == ESP_OK;
}

static bool rawSend(const void* data, size_t len, Kind k) {
  if (!s_ready || !s_locked || !s_unicast || s_inCount >= sizeof(s_inflight)) return false;
  const uint8_t* dst = s_gw;
  if (esp_now_send(dst, (const uint8_t*)data, len) != ESP_OK) return false;
  s_inflight[(s_inHead + s_inCount) % sizeof(s_inflight)] = k;
  s_inCount++;
  return true;
}

static void logEvent(const EventMsg& m, const char* res) {
  const char* n = espnowEventName(m.event);
  LOG("TX", "EVENT %s seq=%u active=%u sev=%u peak=%umg ff=%ums h=%ucm -> %s",
      n ? n : "?", m.seq, m.active, m.severity, m.peak_mg, m.freefall_ms, m.est_height_mm / 10, res);
}

// Baglanti dondu: park edilmis olaylari yeniden siraya al (yeni seq ile)
static void unparkAll() {
  bool any = false;
  for (uint8_t i = 0; i < s_evCount; i++) {
    EvSlot& s = s_evq[(s_evHead + i) % EVENT_QUEUE_LEN];
    if (!s.parked) continue;
    s.parked   = false;
    s.attempts = 0;
    s.msg.seq  = reportNextSeq();
    any = true;
  }
  if (any) LOG("TX", "Baglanti dondu: kuyrukta bekleyen %u olay gonderiliyor", s_evCount);
}

static void onResult(bool ok) {
  if (!s_inCount) return;
  Kind k = s_inflight[s_inHead];
  s_inHead = (uint8_t)((s_inHead + 1) % sizeof(s_inflight));
  s_inCount--;

  if (k == K_TEL) {
    if (ok) {
      s_telOk++;
      unparkAll();
    } else {
      s_telFail++;
    }
#if TX_STUB_LOG_TELEMETRY
    LOG("TX", "TELEM -> %s (ok=%lu fail=%lu)", ok ? "SUCCESS" : "FAIL", (unsigned long)s_telOk,
        (unsigned long)s_telFail);
#else
    if (!ok && millis() - s_lastFailLog > 5000) {
      s_lastFailLog = millis();
      LOG("TX", "Telemetri FAIL (toplam %lu, kanal %u). Node 3 acik mi?",
          (unsigned long)s_telFail, s_curCh);
    }
#endif
    return;
  }
  if (k != K_EVT || !s_evWaiting || !s_evCount) return;
  s_evWaiting = false;
  EvSlot& head = s_evq[s_evHead];
  if (ok) {
    logEvent(head.msg, "SUCCESS");
    s_evHead = (uint8_t)((s_evHead + 1) % EVENT_QUEUE_LEN);
    s_evCount--;
    unparkAll();
    return;
  }
  if (head.attempts < 1 + EVENT_RETRY) {
    s_evNextTry = millis() + EVENT_RETRY_MS;
    LOG("TX", "EVENT seq=%u FAIL, %u. tekrar %lu ms sonra", head.msg.seq, head.attempts,
        (unsigned long)EVENT_RETRY_MS);
  } else {
    head.parked = true;
    logEvent(head.msg, "FAIL x4, kuyrukta bekliyor (baglanti donunce gonderilecek)");
  }
}

// ---------------------------------------------------------------------
// Kanal tarama
// ---------------------------------------------------------------------
// Sira: ESPNOW_CHANNEL, sonra 1..SCAN_MAX_CH (ESPNOW_CHANNEL atlanir)
static uint8_t scanChannel(uint8_t step) {
  if (step == 0) return ESPNOW_CHANNEL;
  uint8_t ch = step;                     // 1..
  if (ch >= ESPNOW_CHANNEL) ch++;        // ESPNOW_CHANNEL'i atla
  return ch;
}

static void setChannel(uint8_t ch) {
  s_curCh = ch;
  esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
}

static void startScan(const char* why) {
  s_locked    = false;
  s_sysRun    = false;                     // Node 3 yok: tekrar bulununca beacon soyler
  s_scanStep  = 0;
  s_dwellFrom = millis();
  s_scanFrom  = s_dwellFrom;
  setChannel(scanChannel(0));
  LOG("TX", "Kanal taraniyor (%s): Node 3'un beacon'i araniyor...", why);
}

static void scanService(uint32_t now) {
  if (s_locked || now - s_dwellFrom < SCAN_DWELL_MS) return;
  s_scanStep = (uint8_t)((s_scanStep + 1) % SCAN_MAX_CH);
  if (s_scanStep == 0)
    LOG("TX", "Tum kanallar tarandi, beacon yok (Node 3 kapali / Wi-Fi'ye baglanmadi mi?). Tekrar...");
  s_dwellFrom = now;
  setChannel(scanChannel(s_scanStep));
}

static void onBeacon(const BeaconIn& b, uint32_t now) {
  if (b.msg.node_id != 3 || b.msg.channel < 1 || b.msg.channel > 14) return;
  if (s_fixedGw && memcmp(b.mac, s_gw, 6) != 0) return;     // baska gateway
  if (s_locked) {
    if (memcmp(b.mac, s_gw, 6) != 0) return;
    s_lastHeard = now;
    s_sysRun    = b.msg.run != 0;
    // Komsu kanaldan sizan beacon: Node 3 kanal degistirmis -> takip et
    if (b.msg.channel != s_curCh) {
      LOG("TX", "Node 3 kanal %u -> %u gecti, takip ediliyor", s_curCh, b.msg.channel);
      setChannel(b.msg.channel);
    }
    return;
  }
  // Kilitlen: beacon'daki kanal esas (komsu kanaldan duyulmus olabilir)
  setChannel(b.msg.channel);
  if (!s_unicast || memcmp(b.mac, s_gw, 6) != 0) {
    if (s_unicast) esp_now_del_peer(s_gw);
    memcpy(s_gw, b.mac, 6);
    s_unicast = addPeer(s_gw);
  }
  s_locked    = true;
  s_lastHeard = now;
  s_sysRun    = b.msg.run != 0;
  char m[20];
  macStr(s_gw, m, sizeof(m));
  LOG("TX", "Node 3 bulundu: kanal %u, MAC %s (%lu ms'de)", s_curCh, m,
      (unsigned long)(now - s_scanFrom));
  unparkAll();
}

// ---------------------------------------------------------------------
// Arayuz
// ---------------------------------------------------------------------
void transportBegin() {
  esp_err_t e = nvs_flash_init();
  if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    nvs_flash_init();
  }
  esp_netif_init();
  esp_event_loop_create_default();
  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  if (esp_wifi_init(&cfg) != ESP_OK) { LOG("TX", "HATA: esp_wifi_init"); return; }
  esp_wifi_set_storage(WIFI_STORAGE_RAM);
  esp_wifi_set_mode(WIFI_MODE_STA);          // AP'ye BAGLANILMAZ
  esp_wifi_start();
  esp_wifi_set_ps(WIFI_PS_NONE);

  s_resQ  = xQueueCreate(8, sizeof(uint8_t));
  s_pingQ = xQueueCreate(4, sizeof(PingIn));
  s_bcnQ  = xQueueCreate(8, sizeof(BeaconIn));
  if (esp_now_init() != ESP_OK) { LOG("TX", "HATA: esp_now_init"); return; }
  esp_now_register_send_cb(onSent);
  esp_now_register_recv_cb(onRecv);

  static const uint8_t zero[6] = {};
  s_fixedGw = memcmp(GATEWAY_MAC, zero, 6) != 0;
  if (s_fixedGw) {
    memcpy(s_gw, GATEWAY_MAC, 6);
    s_unicast = addPeer(s_gw);
  }
  s_ready = true;

  uint8_t me[6];
  char a[20], b[20];
  esp_wifi_get_mac(WIFI_IF_STA, me);
  macStr(me, a, sizeof(a));
  macStr(GATEWAY_MAC, b, sizeof(b));
  LOG("TX", "ESP-NOW hazir. Kendi MAC: %s", a);
  if (s_fixedGw) LOG("TX", "Hedef (GATEWAY_MAC): %s, sadece onun beacon'i kabul edilir", b);
  else           LOG("TX", "GATEWAY_MAC bos -> gateway MAC'i beacon'dan ogrenilecek");
  startScan("acilis");
}

void transportService() {
  if (!s_ready) return;
  uint32_t now = millis();
  // 0) Kanal: beacon'lar, tarama, baglanti kaybi
  BeaconIn bc;
  while (xQueueReceive(s_bcnQ, &bc, 0) == pdTRUE) onBeacon(bc, now);
  if (s_locked && now - s_lastHeard > LINK_LOST_MS) startScan("Node 3 sesi kesildi");
  scanService(now);

  // 1) PING -> PONG (ilk is: olculen gecikmeye dongu suresi eklenmesin)
  PingIn p;
  while (xQueueReceive(s_pingQ, &p, 0) == pdTRUE) {
    if (!s_locked) continue;                                    // kanal henuz bulunmadi
    if (s_unicast && memcmp(p.mac, s_gw, 6) != 0) continue;     // baska cihazdan
    s_lastHeard = now;
    if (!s_unicast) {
      if (p.msg.node_id != 3) continue;
      memcpy(s_gw, p.mac, 6);
      if (addPeer(s_gw)) {
        s_unicast = true;
        char m[20];
        macStr(s_gw, m, sizeof(m));
        LOG("TX", "Gateway MAC ogrenildi: %s -> unicast'e gecildi. Kalici yapmak icin config.h:", m);
        LOG("TX", "  GATEWAY_MAC = {0x%02X, 0x%02X, 0x%02X, 0x%02X, 0x%02X, 0x%02X}", s_gw[0], s_gw[1],
            s_gw[2], s_gw[3], s_gw[4], s_gw[5]);
      }
    }
    PingMsg r = p.msg;
    r.msg_type = MSG_PONG;
    r.node_id  = NODE_ID;
    rawSend(&r, sizeof(r), K_PONG);
  }
  // 1b) Beklemede telemetri yok: Node 3 bizi ONLINE gorsun ve MAC'imizi
  //     ogrensin diye 1 s'de bir istenmemis PONG (seq 0, t 0: gecikme
  //     olcumune karismaz, Node 3 eslesmeyen PONG'u sadece "canli" sayar).
  static uint32_t lastHello = 0;
  if (s_locked && s_unicast && !s_sysRun && now - lastHello >= 1000) {
    lastHello = now;
    PingMsg h{MSG_PONG, NODE_ID, 0, 0};
    rawSend(&h, sizeof(h), K_PONG);
  }
  // 2) Gonderim sonuclari
  uint8_t ok;
  while (xQueueReceive(s_resQ, &ok, 0) == pdTRUE) onResult(ok != 0);
  // 3) Siradaki olay (bir seferde tek olay ucusta). Park edilmis olaylar
  //    kuyrugun sonuna dondurulur ki arkalarindaki yeni olaylar beklemesin.
  if (!s_evWaiting && s_evCount) {
    for (uint8_t i = 0; i < s_evCount && s_evq[s_evHead].parked; i++) {
      EvSlot tmp = s_evq[s_evHead];
      s_evHead = (uint8_t)((s_evHead + 1) % EVENT_QUEUE_LEN);
      s_evq[(s_evHead + s_evCount - 1) % EVENT_QUEUE_LEN] = tmp;
    }
    EvSlot& head = s_evq[s_evHead];
    if (!head.parked && (int32_t)(millis() - s_evNextTry) >= 0) {
      if (rawSend(&head.msg, sizeof(head.msg), K_EVT)) {
        head.attempts++;
        s_evWaiting = true;
      } else {
        s_evNextTry = millis() + EVENT_RETRY_MS;
      }
    }
  }
}

bool transportLinked() { return s_ready && s_locked; }
bool transportSystemRun() { return s_ready && s_locked && s_sysRun; }

bool transport_send(const uint8_t* data, uint8_t len) {
  if (!data || !len) return false;
  if (data[0] == MSG_TELEMETRY && len == sizeof(TelemetryMsg)) {
    if (!s_ready || !s_locked) return false;
    // Ucusta cok paket varsa (radyo mesgul) bayat telemetri gonderilmez
    if (s_inCount >= 2) return false;
    return rawSend(data, len, K_TEL);
  }
  if (data[0] == MSG_EVENT && len == sizeof(EventMsg)) {
    if (s_evCount >= EVENT_QUEUE_LEN) {      // dolu: en eskiyi at
      if (s_evWaiting) s_evWaiting = false;  // gecikmis sonucu yok say
      s_evHead = (uint8_t)((s_evHead + 1) % EVENT_QUEUE_LEN);
      s_evCount--;
      s_evDropped++;
      LOG("TX", "Olay kuyrugu dolu, en eski olay atildi (toplam %lu)", (unsigned long)s_evDropped);
    }
    EvSlot& s = s_evq[(s_evHead + s_evCount) % EVENT_QUEUE_LEN];
    memcpy(&s.msg, data, sizeof(EventMsg));
    s.attempts = 0;
    s.parked   = false;
    s_evCount++;
    return true;   // kabul edildi; teslim/tekrar transportService'te
  }
  LOG("TX", "Bilinmeyen paket type=0x%02X len=%u", data[0], len);
  return false;
}

#endif  // ESPNOW_ENABLED
