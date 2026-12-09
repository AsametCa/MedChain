# Node 3 · Ağ Geçidi (Gateway)

Sistemin merkezidir. Node 1 ve Node 2'den CAN çerçevelerini, Node 4'ten ESP-NOW paketlerini alır, çözer ve JSON'a çevirip MQTT ile yayınlar. Düğümlerin ONLINE/OFFLINE durumunu, mesaj kaybını ve gecikmeyi ölçer. Başlat/Durdur komutunu bütün düğümlere iletir.

| | |
|---|---|
| Kart | ESP32 DevKit V1, USB'den beslenir |
| CAN | MCP2551 · 500 kbit/s · TX GPIO17, RX GPIO16 · hattın diğer ucu (100 Ω sonlandırma burada) |
| Radyo | Dahili Wi-Fi (telefon hotspot'u, MQTT) + ESP-NOW (Node 4), aynı kanalda |
| Gösterge | Dahili LED, GPIO2 |

## Çalışma

```
CAN RX görevi (zaman damgalı) ─┐
                               ├─► kuyruk ─► gw_core: çöz · seq ile kayıp say · ONLINE/OFFLINE · alarm tablosu ─► JSON ─► MQTT
ESP-NOW callback ──────────────┘
```

- **Açılış sırası:** CAN → Wi-Fi → ESP-NOW → MQTT. Wi-Fi bağlanınca radyo hotspot'un kanalına geçer, ESP-NOW da aynı kanalda çalışır.
- **ONLINE / OFFLINE:** Bir CAN düğümünden 2 s, Node 4'ten 3 s boyunca mesaj gelmezse düğüm OFFLINE yayınlanır. Mesaj gelince yeniden ONLINE olur.
- **Kayıp sayımı:** Her mesajdaki sıra numarasındaki (`seq`) atlamalar kayıp olarak sayılır. ACK kaybı yüzünden aynı ESP-NOW paketi ikinci kez gelirse atılır.
- **Gecikme:** 1 s'de bir her düğüme PING gönderir (CAN `0x700`, ESP-NOW `PingMsg`). PONG geldiğinde gidiş-dönüş süresini ölçer. Sonuçlar 5 s'de bir `medchain/stats` topic'ine yayınlanır.
- **Başlat / Durdur:** `medchain/cmd/run` komutunu dinler. Durumu CAN heartbeat'inin (`0x303`, 500 ms) RUN bitiyle ve 100 ms'de bir yayınlanan ESP-NOW beacon'ıyla düğümlere iletir. Sistem durumunu `medchain/system/state` topic'ine retained olarak yazar. Beklemedeyken gelen veri atılır.
- **Bağlantı koparsa:** MQTT bağlantısı yokken alarm, erişim ve taşıma olayları 50 mesajlık bir kuyrukta bekletilir, bağlantı gelince gönderilir. Broker, Node 3'ün beklenmedik kopuşunu LWT ile `medchain/gateway/status` topic'ine yazar.
- Her MQTT yayını seri porta da `@MQ <topic> <json>` satırı olarak yazılır.

Topic'ler ve JSON alanları: [`docs/haberlesme.md`](../docs/haberlesme.md)

## Wi-Fi ayarı

`main/wifi_secrets.example.h` dosyasını `main/wifi_secrets.h` adıyla kopyalayın; hotspot adını, şifresini ve broker'ın (PC) IP adresini girin. Bu dosya git'e girmez.

## Dosyalar

| Dosya | Görev |
|---|---|
| `main/main.cpp` | Açılış ve ana döngü |
| `main/gw_core.cpp` | Donanımdan bağımsız çekirdek: çözme, JSON, durum, kayıp, gecikme, alarm tablosu, Başlat/Durdur |
| `main/can_bus.cpp` | TWAI (CAN) alımı ayrı görevde, `0x303` heartbeat, bus-off → `CAN_BUS_OFF` alarmı |
| `main/espnow_rx.cpp` | ESP-NOW alımı, PING ve beacon gönderimi |
| `main/mqtt_bridge.cpp` | Wi-Fi, MQTT (QoS 1, LWT, retained durumlar), çevrimdışı kuyruk, SNTP, komut alma |
| `main/oled.cpp` | İsteğe bağlı SSD1306 ekran (takılı değilse kendini kapatır) |
| `../components/medchain_protocol/` | Ortak mesaj sözleşmeleri (`can_protocol.h`, `espnow_protocol.h`) |
| `main/config.h` | Süreler, bayraklar, ağ ayarları |

Derleme: `idf.py -p /dev/ttyUSBx flash` (ESP-IDF v6.1). İlk derleme `espressif/mqtt` bileşenini indirir.
