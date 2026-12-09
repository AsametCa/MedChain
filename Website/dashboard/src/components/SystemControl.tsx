import { useStore } from '../store/useStore';

/**
 * Başlat / Durdur. Komut medchain/cmd/run ile Node 3'e gider; Node 3 CAN
 * heartbeat'i (Node 1/2) ve ESP-NOW beacon'ı (Node 4) ile kartlara duyurur.
 * Düğme, Node 3 medchain/system/state ile durumu doğrulayana kadar bekler.
 */
export default function SystemControl({ onRun }: { onRun: (run: boolean) => boolean }) {
  const running = useStore((s) => s.system.running);
  const request = useStore((s) => s.runRequest);
  const error = useStore((s) => s.runError);
  const connected = useStore((s) => s.connection === 'connected' || s.connection === 'mock');
  const gwOnline = useStore((s) => s.nodes[3].effective === 'ONLINE');
  const setRequest = useStore((s) => s.setRunRequest);

  const want = !running;              // null (bilinmiyor) -> Başlat göster
  const canSend = connected && gwOnline && !request;

  const click = () => {
    if (!want && !window.confirm('Sistem durdurulsun mu? Kartlar ölçümü ve veri gönderimini bırakır.')) return;
    if (!onRun(want)) { setRequest(null, 'Broker bağlantısı yok, komut gönderilemedi'); return; }
    setRequest({ want, at: Date.now() });
  };

  const state = running === null
    ? { text: 'Durum bilinmiyor', cls: 'lv-muted' }
    : running ? { text: 'ÇALIŞIYOR', cls: 'lv-ok' } : { text: 'BEKLEMEDE', cls: 'lv-warning' };

  const label = request
    ? (request.want ? 'Başlatılıyor…' : 'Durduruluyor…')
    : want ? '▶ Başlat' : '■ Durdur';

  const title = !connected ? 'Broker bağlantısı yok'
    : !gwOnline ? 'Node 3 (gateway) çevrimdışı'
    : want ? 'Tüm kartlara başla komutu gönder' : 'Tüm kartları beklemeye al';

  return (
    <div className="sysctl">
      <span className={`badge ${state.cls}`} title="Sistem durumu (Node 3)"><span className="dot" />{state.text}</span>
      <button className={`btn run ${want ? 'start' : 'stop'}`} onClick={click} disabled={!canSend} title={title}>
        {label}
      </button>
      {error && <span className="sysctl-err" title={error}>⚠ {error}</span>}
    </div>
  );
}
