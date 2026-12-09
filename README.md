# MedChain · İlaçlar için Kablosuz Soğuk Zincir İzleme Sistemi

**YTÜ Bilgisayar Mühendisliği · BLM4021 Gömülü Sistemler · 2026–2027 Güz · Grup 15**

Hastane ilaç deposunda soğuk zincirin korunması için üç şeyin tek bir ekrandan izlenmesi gerekir: soğuk dolabın sıcaklığı, dolaba kimin eriştiği ve taşınan ilaç kutusunun maruz kaldığı darbeler. MedChain bu işi dört ESP32 düğümü, bir Raspberry Pi 2 ve bir web arayüzüyle yapar.

- **Node 1 · Soğuk dolap:** dolabın sıcaklığını ve nemini ölçer, 2–8 °C dışına çıkınca alarm verir.
- **Node 2 · Erişim kontrol:** RFID kartla yetkili ve yetkisiz erişimi ayırır. Kapıyı izler; kart okutulmadan açılırsa siren çalar.
- **Node 3 · Ağ geçidi:** CAN ve ESP-NOW'dan gelen veriyi toplar, JSON'a çevirip MQTT ile yayınlar.
- **Node 4 · Taşıma kutusu:** darbe, serbest düşme ve ters dönmeyi algılar, kutunun içindeki sıcaklığı ölçer.
- **Raspberry Pi 2:** gelen bütün mesajları silinemez şekilde SQLite'a kaydeder ve web arayüzünü sunar.
- **Web arayüzü:** canlı sıcaklık grafikleri, alarmlar, erişim kayıtları, taşıma olayları ve ağ istatistiklerini gösterir. Sistem buradaki **Başlat / Durdur** düğmesiyle çalıştırılıp durdurulur.

🎥 **Demo videosu:** https://www.youtube.com/watch?v=igUeTKJg1bU

![Çalışan sistemin arayüzü](docs/gorseller/arayuz.png)

---

## Sistem mimarisi

![Sistem mimarisi](docs/gorseller/sistem_mimarisi.png)

| Bağlantı | Teknoloji | Neden |
|---|---|---|
| Node 1, Node 2 → Node 3 | **CAN bus**, 500 kbit/s, MCP2551 | Sabit düğümler. Kablolu, gürültüye dayanıklı; mesaj önceliği ve hata yönetimi donanımda |
| Node 4 → Node 3 | **ESP-NOW** | Hareketli kutu. Bağlantı kurmadan, router gerektirmeden düşük gecikme |
| Node 3 → PC | **Wi-Fi + MQTT** (telefon hotspot'u) | Node 3 ve PC aynı hotspot'a bağlı; PC'de Mosquitto broker çalışır |
| PC ↔ Raspberry Pi | **Ethernet**, Mosquitto köprüsü | Raspberry Pi 2'de Wi-Fi yok. Pi, PC'deki broker'a köprü kurup `medchain/#` trafiğini kendine çeker; Başlat/Durdur komutunu da geri gönderir |
| Pi → tarayıcı | HTTP (nginx :8080) + MQTT over WebSocket (:9001) | Arayüz Pi'den yüklenir, canlı veriyi WebSocket'ten alır |

**Bir alarmın yolculuğu:** Kapı kart okutulmadan açılır → Node 2 sireni çalar ve CAN'e `0x010 ALARM` çerçevesini yollar → Node 3 çerçeveyi çözüp `medchain/alarm` topic'ine JSON olarak yayınlar → PC'deki broker mesajı köprü üzerinden Pi'ye iletir → logger SQLite'a yazar, arayüz kırmızı alarm banner'ını açar.

---

## Donanım

![Pin bağlantıları ve CAN hattı](docs/gorseller/donanim_baglantilari.png)

| Düğüm | Kart ve bileşenler |
|---|---|
| Node 1 | ESP32 DevKit · BME280 (I²C, GPIO21/22) · durum LED'i (GPIO25) · MCP2551 |
| Node 2 | ESP32 DevKit · RC522 RFID (SPI) · reed kapı sensörü (GPIO21) · pasif buzzer (GPIO4) · 2 yeşil + 2 kırmızı LED · MCP2551 |
| Node 3 | ESP32 DevKit · MCP2551 · dahili Wi-Fi / ESP-NOW radyosu |
| Node 4 | ESP32 DevKit · MPU6050 ivmeölçer + BMP280 sıcaklık (ortak I²C hattı) · powerbank |
| Sunucu | Raspberry Pi 2 (sensör yok, Ethernet ile PC'ye bağlı) · PC (broker, ekran) |

- Node 1, 2 ve 3 bükümlü çift (CANH/CANL) ve **ortak GND** ile zincir şeklinde bağlıdır. 100 Ω sonlandırma direnci yalnızca hattın iki ucunda (Node 1 ve Node 3) bulunur.
- Tüm CAN düğümlerinde TX = GPIO17, RX = GPIO16. MCP2551 5 V ile beslendiği için RXD çıkışı 1 kΩ + 2 kΩ gerilim bölücüyle 3,3 V'a indirilir.

---

## Yazılım

![Yazılım akışı](docs/gorseller/yazilim_akisi.png)

- Firmware'ler **ESP-IDF v6.1** ile C++ dilinde yazıldı. CAN ID'leri ve paket yapıları tüm düğümlerin paylaştığı [`components/medchain_protocol/`](components/medchain_protocol/) klasöründeki başlık dosyalarında (`can_protocol.h`, `espnow_protocol.h`) tanımlıdır.
- **Başlat / Durdur:** Tüm düğümler açılışta **BEKLEMEDE** durumundadır; yalnızca heartbeat gönderir ve PING'e cevap verir. Arayüzdeki düğme `medchain/cmd/run` mesajını yayınlar (Pi → PC → Node 3). Node 3 bu bilgiyi CAN heartbeat'indeki (`0x303`) **RUN** bitiyle Node 1 ve 2'ye, ESP-NOW beacon'ıyla Node 4'e iletir. Sistem durumu `medchain/system/state` topic'inde tutulur.
- **Node 3** CAN mesajlarını ayrı bir görevde zaman damgasıyla, ESP-NOW paketlerini callback'ten kuyruğa alır. `gw_core` mesajı çözer, sıra numarasıyla (`seq`) kaybı sayar, zaman aşımına göre düğümleri ONLINE/OFFLINE işaretler, PING/PONG ile gecikmeyi ölçer ve JSON'u MQTT'ye yazar.
- **ESP-NOW kanal bulma:** Node 3 hotspot'a bağlanınca radyosu hotspot'un kanalına geçer. Node 3 100 ms'de bir beacon yayınlar; Node 4 açılışta 1–13 kanallarını tarar ve beacon'ı duyduğu kanala geçer. Bağlantı koparsa taramayı yeniler.
- **Raspberry Pi'de** bir Python logger bütün mesajları SQLite'a yazar. Kayıtlar tetikleyicilerle korunur, silinemez ve değiştirilemez. CSV dışa aktarma da vardır. nginx, React arayüzünü sunar.

Mesaj formatlarının tamamı: [`docs/haberlesme.md`](docs/haberlesme.md)

---

## Klasörler

| Klasör | İçerik |
|---|---|
| [`node1_soguk_dolap/`](node1_soguk_dolap/) | Node 1 firmware'i (ESP-IDF) |
| [`node2_erisim_kontrol/`](node2_erisim_kontrol/) | Node 2 firmware'i (ESP-IDF) |
| [`node3_gateway/`](node3_gateway/) | Node 3 firmware'i (ESP-IDF) |
| [`node4_tasima_kutusu/`](node4_tasima_kutusu/) | Node 4 firmware'i (ESP-IDF) |
| [`components/`](components/) | Düğümlerin ortak kullandığı CAN / ESP-NOW mesaj tanımları |
| [`raspberry_pi/`](raspberry_pi/) | Pi kurulum betiği, Mosquitto / nginx ayarları, logger |
| [`dashboard/`](dashboard/) | Web arayüzü (React + TypeScript + Vite) |
| [`docs/`](docs/) | Haberleşme referansı, kurulum ve çalıştırma, şekiller |

Sistemi sıfırdan kurmak ve çalıştırmak için: [`docs/kurulum.md`](docs/kurulum.md)

---

## Ekip

| Ad Soyad | Başlıca katkı |
|---|---|
| Fatih Alaybeyoğlu (grup sorumlusu) | Soğutucu kutu ve sıcaklık sensörlerinin ayarlanması |
| Abdülsamet Çetinkaya | ESP32'lerin birbiriyle haberleşmesi |
| Yusuf Başar Gündüz | Raspberry Pi'nin ve web arayüzünün hazırlanması |
