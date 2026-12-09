# MedChain · Kurulum ve Çalıştırma

Bu sayfa, sistemi sıfırdan kurup çalıştırmak için gereken adımları anlatır. Bağlantılar için önce [ana README'deki donanım şekline](../README.md#donanım) bakın.

## Gerekenler

| Ne | Not |
|---|---|
| 4 × ESP32 DevKit V1, 3 × MCP2551, sensörler | Liste ve pinler: ana README → Donanım |
| ESP-IDF **v6.1** | Firmware'leri derlemek ve yüklemek için |
| Node.js 18+ | Arayüzü derlemek için |
| Raspberry Pi 2 + Raspberry Pi OS Lite | Ethernet kablosuyla PC'ye bağlı |
| PC (Linux) | Mosquitto broker; Pi'ye Ethernet üzerinden ağ paylaşımı |
| Telefon hotspot'u (2,4 GHz) | Node 3 ve PC aynı hotspot'a bağlanır |

## Ağ düzeni

```
Node 3 ──Wi-Fi──► Telefon hotspot'u ◄──Wi-Fi── PC (Mosquitto :1883 / :9001)
                                                │ Ethernet (PC 10.42.0.1)
                                                ▼
                                      Raspberry Pi 2 (10.42.0.168)
                                      Mosquitto köprüsü · logger · nginx :8080
```

## 1. PC

1. PC'yi telefon hotspot'una bağlayın ve hotspot'taki IP adresini not edin (`ip -4 addr`). Node 3 bu adrese bağlanacak.
2. Pi'nin bağlı olduğu Ethernet bağlantısını NetworkManager'da **"Diğer bilgisayarlarla paylaş"** (shared) moduna alın. PC bu arayüzde `10.42.0.1` adresini alır, Pi de DHCP ile `10.42.0.x` adresini.
3. Mosquitto'yu kurun ve dış bağlantılara açın:
   ```bash
   sudo apt install mosquitto mosquitto-clients
   sudo tee /etc/mosquitto/conf.d/medchain.conf >/dev/null <<'EOF'
   listener 1883
   protocol mqtt
   listener 9001
   protocol websockets
   allow_anonymous true
   EOF
   sudo systemctl restart mosquitto
   ```

## 2. Raspberry Pi

```bash
scp -r raspberry_pi pi@10.42.0.168:~/
ssh pi@10.42.0.168
cd ~/raspberry_pi && sudo ./kurulum.sh
```

Betik Mosquitto'yu (yerel broker + PC'ye köprü), logger servisini ve nginx'i kurar. Ayrıntı: [`raspberry_pi/README.md`](../raspberry_pi/README.md)

## 3. Web arayüzü

```bash
cd dashboard
npm install
npm run build
scp -r dist/* pi@10.42.0.168:/tmp/medchain/
ssh pi@10.42.0.168 'sudo mkdir -p /var/www/medchain && sudo cp -r /tmp/medchain/* /var/www/medchain/'
```

Arayüz, MQTT'ye sayfayı sunan makinenin 9001 portundan bağlanır; adres ayarı gerekmez. `src/config.ts` içindeki `USERS` listesi, Node 2'deki yetkili kart sırasıyla aynı olmalıdır.

## 4. Firmware'ler

```bash
source ~/.espressif/tools/activate_idf_v6.1.sh

cd node1_soguk_dolap    && idf.py -p /dev/ttyUSB0 flash
cd node2_erisim_kontrol && idf.py -p /dev/ttyUSB1 flash
cd node3_gateway        && idf.py -p /dev/ttyUSB2 flash
cd node4_tasima_kutusu  && idf.py -p /dev/ttyUSB3 flash
```

**Node 3 Wi-Fi bilgileri:** Derlemeden önce `node3_gateway/main/wifi_secrets.example.h` dosyasını `wifi_secrets.h` adıyla kopyalayıp hotspot adını, şifresini ve PC'nin hotspot'taki IP adresini girin. Bu dosya git'e girmez.

İlk derlemede Node 3, `espressif/mqtt` bileşenini bir kez indirir; internet bağlantısı gerekir.

## 5. Çalıştırma

1. PC'yi ve telefon hotspot'unu açın, Pi'yi çalıştırın.
2. Düğümleri besleyin. CAN düğümleri (Node 1, 2, 3) **aynı güç kaynağından** beslenmeli ve GND'leri ortak olmalıdır. Node 4 powerbank ile çalışır. Açılışta **kutu düz ve hareketsiz** durmalıdır, çünkü Node 4 ilk 2 saniyede kalibrasyon yapar.
3. Tarayıcıda `http://10.42.0.168:8080` adresini açın. Üst çubukta **Bağlı** yazmalı ve düğüm kartları ONLINE olmalıdır.
4. **Başlat**'a basın. Durum **ÇALIŞIYOR** olur, sıcaklık grafikleri ve kayıtlar akmaya başlar. **Durdur** ile bütün düğümler yeniden beklemeye geçer.

Kayıtları dışa aktarmak için arayüzdeki **CSV** düğmeleri kullanılabilir. Pi'deki kalıcı kayıtları dışa aktarmak için: `python3 /opt/medchain/logger/export_csv.py --kind alarm > alarmlar.csv`
