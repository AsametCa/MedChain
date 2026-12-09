# Raspberry Pi · Sunucu

Raspberry Pi 2 sistemin sunucusudur. Sensör bağlı değildir. Ethernet kablosuyla PC'ye bağlıdır (PC `10.42.0.1`, Pi `10.42.0.168`) ve üç iş yapar:

1. **Mosquitto köprüsü:** Pi'de Wi-Fi olmadığı için Node 3 verisini PC'deki broker'a gönderir. Pi bu broker'a köprü kurar, `medchain/#` trafiğini kendi broker'ına çeker ve arayüzden gelen `medchain/cmd/#` komutlarını (Başlat/Durdur) PC'ye, oradan Node 3'e iletir.
2. **Logger:** Gelen her mesajı SQLite veritabanına yazar.
3. **Web sunucu:** nginx, React arayüzünü 8080 portundan sunar. Arayüz canlı veriyi Pi'deki Mosquitto'nun WebSocket portundan (9001) alır.

## Kurulum

```bash
cd raspberry_pi && sudo ./kurulum.sh            # Mosquitto + köprü + logger + nginx
sudo ./kurulum.sh --chrony                      # isteğe bağlı: yerel zaman sunucusu
```

Betik bir kez internet gerektirir (apt) ve tekrar çalıştırılması zararsızdır. Arayüzün derlenip `/var/www/medchain` klasörüne kopyalanması: [`docs/kurulum.md`](../docs/kurulum.md#3-web-arayüzü)

## Kayıt (logger)

- `medchain/#` altındaki bütün mesajlar `/var/lib/medchain/medchain.db` dosyasındaki `messages` tablosuna yazılır: alınma zamanı, topic, JSON içeriği, düğüm ve tür (telemetry, access, event, alarm, status, stats, gateway).
- Kayıtlar **silinemez ve değiştirilemez**. SQLite tetikleyicileri `UPDATE` ve `DELETE` komutlarını reddeder (`Kayitlar silinemez`).
- Yazma toplu yapılır: 50 kayıtta bir veya 2 s'de bir commit edilir. `stats` mesajlarının yalnızca dakikada biri saklanır. Veritabanı WAL modunda çalışır. Yazmalar kilitle korunur, böylece MQTT iş parçacığıyla ana döngü çakışmaz.
- Broker bağlantısı koparsa 5 s'de bir yeniden bağlanır. Dakikada bir `journalctl -u medchain-logger` çıktısına özet satırı yazar.

**CSV dışa aktarma:**

```bash
python3 /opt/medchain/logger/export_csv.py --kind alarm --from 2026-12-09 > alarmlar.csv
```

`--kind`, `--from`, `--to` ve `--node` ile süzülebilir. Çıktı `;` ile ayrılmış ve UTF-8 BOM'ludur; Excel'de Türkçe karakterlerle açılır.

## Dosyalar

| Dosya | Görev |
|---|---|
| `kurulum.sh` | Paketleri kurar, ayarları yerleştirir, servisleri başlatır |
| `conf/medchain.conf` | Mosquitto: 1883 (MQTT) ve 9001 (WebSocket) dinleyicileri |
| `conf/bridge_pc.conf` | Mosquitto köprüsü: PC broker'ı (`10.42.0.1`) ↔ Pi |
| `conf/nginx_medchain` | nginx: arayüz, port 8080, `/var/www/medchain` |
| `conf/chrony_medchain.conf` | İsteğe bağlı yerel zaman sunucusu |
| `logger/logger.py` | MQTT → SQLite kayıt servisi |
| `logger/export_csv.py` | Kayıtları CSV'ye aktarma |
| `logger/config.py` | Broker, veritabanı yolu, kayıt politikası |
| `logger/medchain-logger.service` | systemd servisi |
