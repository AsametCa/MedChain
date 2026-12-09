# Node 4 · Taşıma Kutusu

Bölümler arasında taşınan ilaç kutusunun içindedir. Darbe, serbest düşme ve ters dönmeyi algılar, kutunun içindeki sıcaklığı ölçer. Verileri kablosuz olarak ESP-NOW ile Node 3'e gönderir.

| | |
|---|---|
| Kart | ESP32 DevKit V1, powerbank ile beslenir |
| Sensörler | MPU6050 ivmeölçer/jiroskop (0x68) + BMP280 sıcaklık (0x76), ortak I²C hattı 400 kHz (GPIO21 SDA, GPIO22 SCL) |
| Gösterge | Dahili LED, GPIO2 |
| Haberleşme | ESP-NOW (dahili anten) |

MPU6050 kutuya sıkı sabitlenmelidir; gevşek montaj sahte darbe ölçümüne yol açar.

## Darbe ve düşme algılama

İvme 500 Hz'de okunur (±16 g).

| Olay | Koşul |
|---|---|
| **Serbest düşme** | Toplam ivme en az 80 ms boyunca 0,35 g'nin altında kalır |
| **Darbe (SHOCK)** | Toplam ivme 2,5 g'yi geçer; şiddet 5 g ve 10 g eşiklerine göre 1–3 arasında belirlenir |
| **Düşme (DROP)** | Serbest düşmeden sonra 300 ms içinde darbe gelir. Düşme süresinden yaklaşık düşme yüksekliği hesaplanır |
| **Ters dönme (FLIP)** | Kutu, açılıştaki duruşuna göre ters döner (yerçekimi yönü < −0,5 g); düzelince olay biter |
| **Sıcaklık** | 2–8 °C dışı → `TEMP_HIGH` / `TEMP_LOW` (0,5 °C histerezis) |

Açılışta kutu düz ve hareketsizken 2 s kalibrasyon yapılır. İki darbe arasında 1 s bekleme süresi uygulanır.

## Haberleşme

- Açılışta **BEKLEMEDE** durumundadır. Node 3'ün beacon'ındaki `run` byte'ı 1 olunca ölçüme başlar.
- **Kanal bulma:** Node 3'ün hangi kanalda olduğunu bilmez. 1–13 kanallarını tarar ve Node 3'ün beacon'ını duyduğu kanala geçer. Node 3'ün MAC adresini beacon'dan öğrenir. 1,5 s beacon gelmezse taramayı yeniler.
- Saniyede bir `TelemetryMsg` gönderir: sıcaklık, son 1 s'deki en yüksek ivme ve bayraklar.
- Olaylar `EventMsg` ile hemen gönderilir. Gönderim başarısızsa 50 ms arayla en fazla 3 kez tekrarlanır; bağlantı yoksa 10 olaylık kuyrukta bekletilir.
- Node 3'ün PING'ine PONG ile cevap verir; gecikme ölçümü bununla yapılır.

| LED | Anlamı |
|---|---|
| 10 Hz | Kalibrasyon |
| 2 s'de bir çift yanıp sönme | Beklemede |
| 2 s'de bir kısa yanıp sönme | Çalışıyor |
| 1 Hz | Sıcaklık alarmı |
| Sabit | Sensör hatası |

## Dosyalar

| Dosya | Görev |
|---|---|
| `main/main.cpp` | Ana döngü: Başlat/Durdur, ölçüm, telemetri |
| `main/imu.cpp`, `main/impact.cpp` | MPU6050 sürücüsü, kalibrasyon, darbe / düşme / ters dönme algoritması |
| `main/env.cpp` | BME280 / BMP280 sürücüsü (çip kimliğine göre otomatik) |
| `main/espnow_tx.cpp` | ESP-NOW, kanal tarama, beacon, olay tekrarı, PONG |
| `../components/medchain_protocol/espnow_protocol.h` | ESP-NOW paket sözleşmesi (Node 3 ile ortak) |
| `main/report.cpp`, `main/led.cpp` | Seri port çıktısı, LED desenleri |
| `main/config.h` | Pinler, eşikler, süreler |

Derleme: `idf.py -p /dev/ttyUSBx flash` (ESP-IDF v6.1)
