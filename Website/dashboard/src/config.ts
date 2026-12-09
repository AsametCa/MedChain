export const CONFIG = {
  DATA_SOURCE: 'mqtt' as 'mock' | 'mqtt',
  // Sayfayi sunan makinenin broker'i: PC'de (localhost) ya da Pi'de (Pi IP'si)
  // acilinca kendiliginden dogru adres olur.
  MQTT_URL: `ws://${window.location.hostname}:9001`,
  MQTT_TOPIC_ROOT: 'medchain',
  MQTT_USERNAME: '',                            // STUB
  MQTT_PASSWORD: '',                            // STUB
  MQTT_RECONNECT_MS: 5000,

  TEMP_MIN_C: 2.0,
  TEMP_MAX_C: 8.0,
  CHART_WINDOW_MIN: 10,                         // grafikte gösterilen son süre
  CHART_MAX_POINTS: 600,
  NODE_TIMEOUT_MS: { 1: 2000, 2: 2000, 3: 3000, 4: 3000 } as Record<1 | 2 | 3 | 4, number>,  // bölüm 7.3
  // Gateway'in status yayın aralığı. Node 2'nin periyodik telemetrisi olmadığından
  // dashboard tarafı zaman aşımı için max(NODE_TIMEOUT_MS, 2 × STATUS_INTERVAL_MS) kullanılır.
  STATUS_INTERVAL_MS: 5000,
  MAX_LOG_ROWS: 500,                            // tablo başına bellekte tutulan kayıt
  // Aynı alarm bittikten sonra bu süre içinde tekrar gelirse YENİ satır açılmaz,
  // eski satır yeniden açılır (sayaç artar). Gidip gelen alarm tabloyu/sesi boğmasın.
  ALARM_FLAP_WINDOW_MS: 30_000,
  BEEP_MIN_GAP_MS: 5_000,                       // iki alarm sesi arası en az
  UI_FLUSH_MS: 250,                             // gelen mesajlar ekrana en fazla 4 Hz yansır
  RUN_CONFIRM_TIMEOUT_MS: 6_000,                // Başlat/Durdur'a Node 3 bu sürede cevap vermezse hata

  // Node 2 config.h'taki AUTHORIZED_CARDS sırasıyla AYNI olmalı (user_idx → isim)
  USERS: ['Fatih', 'Hemşire Ayşe', 'Dr. Mehmet'],   // STUB
} as const;
