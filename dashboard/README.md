# Web Arayüzü (Dashboard)

Sistemin canlı izleme ekranı. Raspberry Pi'deki nginx tarafından sunulur (`http://10.42.0.168:8080`). MQTT mesajlarını tarayıcıda WebSocket üzerinden alır (`ws://<sayfayı sunan makine>:9001`).

![Arayüz](../docs/gorseller/arayuz.png)

## Ekran

| Bölüm | İçerik |
|---|---|
| Üst çubuk | Broker bağlantısı, sistem durumu (BEKLEMEDE / ÇALIŞIYOR), **Başlat / Durdur** düğmesi, aktif alarm sayısı, alarm sesi, açık/koyu tema, saat |
| Alarm banner'ı | Aktif en kritik alarm; alarm yoksa "Sistem çalışıyor · aktif alarm yok" |
| Düğüm kartları | Node 1–4 ve Raspberry Pi: ONLINE/OFFLINE, son değerler (sıcaklık, kapı, Wi-Fi RSSI, son olay) |
| Sıcaklık grafikleri | Dolap (Node 1) ve taşıma kutusu (Node 4) için son 10 dakika; 2–8 °C bandı yeşil, taşıma olayları dikey çizgiyle işaretli |
| Alarmlar | Aktif / tüm alarmlar: seviye, başlangıç, bitiş, süre, düğüm, detay |
| Erişim kayıtları | Kart ve kapı olayları: saat, olay, kişi, kart UID, kapı durumu |
| Taşıma olayları | Darbe, düşme, ters dönme: şiddet, tepe ivme, tahmini yükseklik |
| Ağ istatistikleri | Düğüm başına alınan / kayıp mesaj, ortalama ve en yüksek gecikme, RSSI, CAN hata sayaçları |

Her tablo **CSV** olarak indirilebilir.

**Başlat / Durdur:** Düğme `medchain/cmd/run` mesajını yayınlar ve Node 3'ün `medchain/system/state` ile onay vermesini bekler. 6 s içinde onay gelmezse hata gösterir.

## Teknoloji

React 18 + TypeScript + Vite · Zustand (durum) · Chart.js (grafikler) · mqtt.js (WebSocket). Gelen mesajlar ekrana en fazla 4 Hz hızında yansıtılır.

## Derleme

```bash
npm install
npm run build        # çıktı: dist/  →  Pi'de /var/www/medchain
npm run dev          # geliştirme sunucusu
```

Ayarlar `src/config.ts` dosyasındadır: sıcaklık aralığı, zaman aşımları ve kullanıcı adları (`USERS`, Node 2'deki yetkili kart sırasıyla aynı).

`DATA_SOURCE: 'mock'` yapılırsa arayüz donanım olmadan sahte veriyle çalışır; ekranda alarm senaryolarını oynatan bir demo paneli açılır.

## Klasörler

| Yol | İçerik |
|---|---|
| `src/components/` | Ekran bileşenleri (Header, SystemControl, NodeCard, TempChart, AlarmList, AccessLog, TransportEvents, NetStats …) |
| `src/data/` | MQTT ve sahte (mock) veri kaynakları, mesaj ayrıştırma (`parse.ts`) |
| `src/store/` | Uygulama durumu, alarm mantığı |
| `src/catalog.ts` | Alarm ve olay kodlarının Türkçe metinleri ve seviyeleri |
