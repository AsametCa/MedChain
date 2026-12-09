# Node 1 · Soğuk Dolap

Soğuk dolabın sıcaklığını ve nemini ölçer, 2–8 °C aralığının dışına çıkıldığında alarm verir. Verileri CAN hattı üzerinden Node 3'e gönderir.

| | |
|---|---|
| Kart | ESP32 DevKit V1 |
| Sensör | BME280 sıcaklık / nem · I²C 100 kHz (GPIO21 SDA, GPIO22 SCL), adres 0x76. Sensör dolabın içinde, ESP32 dışında durur |
| Gösterge | Durum LED'i, GPIO25 (220 Ω) |
| Haberleşme | MCP2551 · CAN 500 kbit/s · TX GPIO17, RX GPIO16 · hattın bir ucu (100 Ω sonlandırma burada) |

## Çalışma

- Açılışta **BEKLEMEDE** durumundadır. Node 3'ün heartbeat'indeki RUN biti 1 olunca ölçüme başlar.
- Saniyede bir ölçüm yapar ve `0x100` mesajıyla sıcaklığı ve nemi gönderir.
- Sıcaklık 2,0–8,0 °C dışına çıkınca `0x010` mesajıyla `TEMP_HIGH` / `TEMP_LOW` alarmını gönderir. Alarm sürerken 10 s'de bir tekrarlar. Alarmın sınırda açılıp kapanmaması için 0,5 °C histerezis uygulanır.
- Sensör art arda 3 kez okunamazsa `SENSOR_FAULT` alarmı verir ve 5 s'de bir sensörü yeniden başlatmayı dener.
- 500 ms'de bir `0x301` heartbeat gönderir. Node 3'ün PING'ine (`0x700`) ayrı, yüksek öncelikli bir görevde `0x711` PONG ile cevap verir.

| LED | Anlamı |
|---|---|
| 2 s'de bir çift yanıp sönme | Beklemede |
| 2 s'de bir kısa yanıp sönme | Çalışıyor, sıcaklık normal |
| Sabit yanık | Sıcaklık alarmı |
| 1 Hz yanıp sönme | Sensör hatası |

## Dosyalar

| Dosya | Görev |
|---|---|
| `main/main.cpp` | Ana döngü: Başlat/Durdur, ölçüm, alarm, CAN |
| `main/env.cpp` | BME280 sürücüsü ve hata yönetimi |
| `main/temp_alarm.h` | Histerezisli 2–8 °C alarm mantığı |
| `main/can_bus.cpp` | TWAI (CAN) sürücüsü, heartbeat, PONG, bus-off kurtarma |
| `../components/medchain_protocol/can_protocol.h` | CAN mesaj sözleşmesi (tüm CAN düğümleriyle ortak) |
| `main/led.cpp` | LED desenleri |
| `main/sdlog.cpp` | SD kart kaydı (son sürümde `SD_ENABLED 0`, kullanılmıyor) |
| `main/config.h` | Pinler, süreler, eşikler |

Derleme: `idf.py -p /dev/ttyUSBx flash` (ESP-IDF v6.1)
