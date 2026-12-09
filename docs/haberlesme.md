# MedChain · Haberleşme Referansı

Sistemde üç katman var: düğümler arasında ikili (binary) **CAN** çerçeveleri ve **ESP-NOW** paketleri, Node 3'ten sonra **MQTT** üzerinde JSON. Bu sayfa üç katmanın da biçimini anlatır. Kaynak dosyalar firmware klasörlerindeki `main/can_protocol.h` ve `main/espnow_protocol.h`'tır.

| Katman | Biçim | Örnek |
|---|---|---|
| Node 1, 2 → Node 3 | CAN çerçevesi, 8 byte, little-endian | `0x010` `02 11 01 00 00 00 00 09` |
| Node 4 ↔ Node 3 | ESP-NOW paketi, `#pragma pack(1)` C struct | `EventMsg { event=DROP, peak_mg=8700, … }` |
| Node 3 → Pi → arayüz | MQTT, JSON | `medchain/alarm` → `{"node":2,"code":"FORCED_OPEN","active":true,…}` |

---

## 1. CAN bus

**Ortak ayarlar:** 500 kbit/s · 11-bit standart ID · DLC her zaman 8 · çok byte'lı alanlar little-endian · kullanılmayan byte'lar 0 · TX = GPIO17, RX = GPIO16 · zincir topoloji, 100 Ω sonlandırma yalnızca uçlarda (Node 1 ve Node 3).

### 1.1 ID haritası (küçük ID = yüksek öncelik)

| ID | Mesaj | Gönderen | Periyot |
|---|---|---|---|
| `0x010` | ALARM | Node 1, Node 2 | Olay anında; aktif alarm 10 s'de bir tekrar |
| `0x100` | Sıcaklık + nem | Node 1 | 1 s |
| `0x200` | Erişim olayı | Node 2 | Olay anında |
| `0x301` / `0x302` / `0x303` | Heartbeat | Node 1 / 2 / 3 | 500 ms |
| `0x700` | PING (gecikme ölçümü) | Node 3 | 1 s |
| `0x711` / `0x712` | PONG | Node 1 / Node 2 | PING'e cevap |

### 1.2 Byte formatları

| ID | Byte düzeni |
|---|---|
| `0x010` ALARM | 0: node_id · 1: alarm kodu · 2: active (1 başladı / 0 bitti) · 3–6: detay (Node 1: sıcaklık ×100, int16 · Node 2: kart UID'nin ilk 4 byte'ı) · 7: seq |
| `0x100` ortam | 0–1: sıcaklık ×100 (int16) · 2–3: nem ×100 (uint16) · 4: bayraklar · 7: seq |
| `0x200` erişim | 0: olay · 1–4: kart UID · 5: kullanıcı sırası (`0xFF` = bilinmiyor) · 6: kapı (0 kapalı / 1 açık) · 7: seq |
| `0x30n` heartbeat | 0: node_id · 1: bayraklar · 2–5: çalışma süresi, s (uint32) · 6: CAN TX hata sayacı · 7: seq |
| `0x700` PING | 0: hedef düğüm · 1–4: gönderim zamanı, µs (uint32) · 7: ping_seq |
| `0x71n` PONG | PING'in 8 byte'ı aynen geri gönderilir; gecikme Node 3'te hesaplanır |

**Alarm kodları (`0x010` byte 1):** `0x01` TEMP_HIGH · `0x02` TEMP_LOW · `0x0F` SENSOR_FAULT (Node 1) · `0x10` UNKNOWN_CARD · `0x11` FORCED_OPEN · `0x12` DOOR_LEFT_OPEN (Node 2)

**Erişim olayları (`0x200` byte 0):** 1 CARD_OK · 2 CARD_DENIED · 3 DOOR_OPEN_AUTH · 4 DOOR_CLOSED · 5 GRANT_TIMEOUT · 6 DOOR_OPEN_FORCED · 7 ALARM_ACK

**Heartbeat bayrakları:**

| Düğüm | bit0 | bit1 | bit2 | bit3 |
|---|---|---|---|---|
| Node 1 (`0x301`) | sıcaklık alarmı | SD hatası | sensör hatası | – |
| Node 2 (`0x302`) | kapı açık | alarm | yetki penceresi açık | RFID hatası |
| Node 3 (`0x303`) | Wi-Fi bağlı | MQTT bağlı | ESP-NOW açık | **RUN**: sistem çalışıyor |

Node 3'ün `0x303` heartbeat'indeki **RUN** biti Başlat/Durdur bilgisini taşır. Bit 0 iken Node 1 ve 2 ölçüm yapmaz, veri ve alarm göndermez; yalnızca heartbeat ve PONG gönderir. Bit değişince Node 3 `0x303`'ü 500 ms'yi beklemeden hemen yollar.

---

## 2. ESP-NOW (Node 4 ↔ Node 3)

İlk byte her zaman `msg_type`. Paketler `#pragma pack(1)`, little-endian.

| Paket | `msg_type` | Boyut | Yön | Ne zaman |
|---|---|---|---|---|
| `TelemetryMsg` | `0x01` | 15 B | Node 4 → 3 | 1 s'de bir |
| `EventMsg` | `0x02` | 20 B | Node 4 → 3 | Olay anında; başarısızsa 50 ms arayla en fazla 3 tekrar |
| `PingMsg` | `0x10` | 8 B | Node 3 → 4 | 1 s'de bir |
| `PongMsg` | `0x11` | 8 B | Node 4 → 3 | PING'e cevap |
| `BeaconMsg` | `0x12` | 4 B | Node 3 → herkese (broadcast) | 100 ms'de bir |

- **TelemetryMsg:** node_id, seq (16 bit), uptime_ms, sıcaklık ×100, nem ×100, son 1 s'deki en yüksek ivme (mg), bayraklar (sıcaklık alarmı, ters, IMU hatası, sıcaklık sensörü hatası).
- **EventMsg:** olay (`0x20` SHOCK · `0x21` DROP · `0x22` FLIP · `0x23` TEMP_HIGH · `0x24` TEMP_LOW · `0x2F` SENSOR_FAULT), başladı/bitti, şiddet (0–3), ±16 g tavanına ulaşıldı mı, tepe ivme, serbest düşme süresi, tahmini düşme yüksekliği, sıcaklık.
- **BeaconMsg:** Node 3'ün radyosunun o anki kanalı ve **run** byte'ı (1 = çalış, 0 = bekle).

**Kanal bulma:** Node 3, hotspot'a bağlanınca hotspot'un kanalında çalışır. Node 4 açılışta 1–13 kanallarını kanal başına 250 ms dinleyerek tarar ve beacon'ı duyduğu kanala geçer. Gateway'in MAC adresini de beacon'dan öğrenir ve ondan sonra unicast gönderir. 1,5 s boyunca beacon gelmezse taramaya baştan başlar.

---

## 3. MQTT

Broker'lar: PC'de ve Pi'de Mosquitto, `1883` (MQTT) ve `9001` (WebSocket). Pi, `medchain/#` trafiğini PC'den içeri çeker, `medchain/cmd/#` komutlarını PC'ye geri gönderir (`raspberry_pi/conf/bridge_pc.conf`).

| Topic | Yayınlayan | QoS / retain | İçerik |
|---|---|---|---|
| `medchain/gateway/status` | Node 3 (LWT dahil) | 1 / retained | Gateway çevrimiçi mi, çalışma süresi |
| `medchain/node/{1,2,4}/status` | Node 3 | 1 / retained | ONLINE / OFFLINE, son görülme, bayraklar |
| `medchain/node/1/telemetry` | Node 3 | 0 | Dolap sıcaklığı ve nemi |
| `medchain/node/4/telemetry` | Node 3 | 0 | Kutu sıcaklığı, ivme tepe değeri, bayraklar |
| `medchain/node/2/access` | Node 3 | 1 | Kart ve kapı olayları |
| `medchain/node/4/event` | Node 3 | 1 | Darbe, düşme, ters dönme |
| `medchain/alarm` | Node 3 | 1 | Tüm alarmlar |
| `medchain/stats` | Node 3 | 0 | Düğüm başına alınan/kayıp mesaj, gecikme, RSSI, CAN hata sayaçları (5 s) |
| `medchain/system/state` | Node 3 | 1 / retained | Sistem çalışıyor mu, ne zamandan beri, kim başlattı |
| `medchain/cmd/run` | Arayüz | 1 | `{"run":true}` = Başlat · `{"run":false}` = Durdur |

**Alarm kodları (`medchain/alarm` → `code`):** `TEMP_HIGH`, `TEMP_LOW`, `SENSOR_FAULT` (Node 1) · `UNKNOWN_CARD`, `FORCED_OPEN`, `DOOR_LEFT_OPEN` (Node 2) · `CAN_BUS_OFF` (Node 3) · `TRANSPORT_SHOCK`, `TRANSPORT_DROP`, `TRANSPORT_FLIP`, `TRANSPORT_TEMP_HIGH`, `TRANSPORT_TEMP_LOW` (Node 4). Arayüz bunlara düğümün OFFLINE olmasını da ekler.

### Örnek JSON'lar

```json
// medchain/node/1/telemetry
{"node":1,"temp_c":4.62,"rh":41.3,"seq":118,"ts":1765303980123}

// medchain/node/2/access
{"node":2,"event":"CARD_OK","uid":"13C04A06","user_idx":0,"door":"CLOSED","seq":42,"ts":1765303981000}

// medchain/node/4/event
{"node":4,"event":"DROP","active":true,"severity":2,"saturated":false,"peak_g":8.7,
 "freefall_ms":240,"est_height_cm":28,"temp_c":5.1,"seq":77,"ts":1765303982000}

// medchain/alarm
{"node":2,"code":"FORCED_OPEN","active":true,"uid":null,"value":null,"seq":9,"ts":1765303983000}

// medchain/system/state
{"running":true,"since_s":12,"source":"dashboard","ts":1765303984000}

// medchain/stats (kısaltılmış)
{"per_node":{"1":{"link":"CAN","rx":350,"lost":0,"latency_ms_avg":0.4,"latency_ms_max":2.1},
             "4":{"link":"ESP-NOW","rx":81,"lost":0,"latency_ms_avg":5.4,"latency_ms_max":16,"rssi":-52}},
 "can":{"bus_state":"OK","tx_err":0,"rx_err":0},"running":true,"ts":1765303985000}
```

`ts`, gateway'in saati SNTP ile senkronsa milisaniye cinsinden Unix zamanıdır; değilse `null`.
