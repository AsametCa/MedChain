# Node 2 · Erişim Kontrol

Soğuk dolabın kapısını denetler. RFID kartla yetkili ve yetkisiz erişimi ayırır, kapının durumunu izler, kart okutulmadan açılırsa siren çalar ve alarm verir. Tüm olayları CAN üzerinden Node 3'e gönderir.

| | |
|---|---|
| Kart | ESP32 DevKit V1 |
| RFID | RC522 · SPI (SS GPIO5, SCK 18, MOSI 23, MISO 19, RST 27) · **3,3 V** ile beslenir |
| Kapı | Reed switch · GPIO21 (dahili pull-up) ↔ GND · mıknatıs yakın = kapı kapalı = LOW |
| Ses | Pasif buzzer · GPIO4 (100 Ω, PWM) |
| LED'ler | G1 GPIO25 · G2 GPIO26 · R1 GPIO14 · R2 GPIO33 (her biri 220 Ω) |
| Haberleşme | MCP2551 · CAN 500 kbit/s · TX GPIO17, RX GPIO16 · hattın ortası (sonlandırma direnci yok) |

## Çalışma

Kart ve kapı mantığı bir durum makinesiyle çalışır:

| Durum | Ne olur |
|---|---|
| Yetkili kart | Kısa onay sesi, G2 yanar ve kapıyı açmak için **10 s** süre başlar (`CARD_OK`) |
| Süre içinde kapı açılır | Yetkili açılış (`DOOR_OPEN_AUTH`); kapanınca `DOOR_CLOSED` |
| Süre dolar, kapı açılmaz | `GRANT_TIMEOUT` |
| Yetkisiz kart | Ret sesi, R2 yanıp söner (`CARD_DENIED` + `UNKNOWN_CARD` alarmı) |
| Kart okutulmadan kapı açılır | Siren (en fazla 15 s), R2 yanar, **`FORCED_OPEN`** kritik alarmı. Yetkili kart okutulunca alarm kapanır (`ALARM_ACK`) |
| Kapı 30 s'den uzun açık kalır | `DOOR_LEFT_OPEN` alarmı, 5 s'de bir uyarı sesi |

- Açılışta **BEKLEMEDE** durumundadır. Kart okumaz ve olay göndermez; yalnızca heartbeat gönderir ve PONG cevabı verir. Node 3'ten RUN biti gelince çalışmaya başlar.
- 500 ms'de bir `0x302` heartbeat gönderir. Bayrakları: kapı açık, alarm, yetki penceresi açık, RFID hatası.
- RC522 5 s'de bir kontrol edilir; cevap vermezse yeniden başlatılır.

| LED | Anlamı |
|---|---|
| G1 sabit | Sistem hazır |
| G1 2 s'de bir kısa | Beklemede |
| G1 1 Hz | CAN bağlantısı yok |
| G2 | Erişim onaylandı (sürenin son 3 s'sinde hızlı yanıp söner) |
| R1 | Kapı açık |
| R2 | Alarm / ret |

## Yetkili kartlar

Yetkili kartlar `main/config.h` içindeki `AUTHORIZED_CARDS` listesinde UID'leriyle tanımlıdır (en fazla 16 kart). Listedeki sıra, CAN mesajında `user_idx` olarak gider. Arayüz kullanıcı adını bu sıraya göre gösterir (`dashboard/src/config.ts` → `USERS`).

## Dosyalar

| Dosya | Görev |
|---|---|
| `main/main.cpp` | Ana döngü, Başlat/Durdur, LED durumları |
| `main/access_fsm.cpp` | Kart / kapı durum makinesi, olay ve alarm üretimi |
| `main/rfid.cpp`, `main/mfrc522.cpp` | RC522 sürücüsü ve kart okuma |
| `main/door.cpp` | Reed switch, debounce |
| `main/buzzer.cpp`, `main/leds.cpp` | Ses ve LED desenleri |
| `main/can_bus.cpp` | TWAI (CAN) sürücüsü, heartbeat, PONG, bus-off kurtarma |
| `../components/medchain_protocol/can_protocol.h` | CAN mesaj sözleşmesi (tüm CAN düğümleriyle ortak) |
| `main/config.h` | Pinler, süreler, yetkili kartlar |

Derleme: `idf.py -p /dev/ttyUSBx flash` (ESP-IDF v6.1)
