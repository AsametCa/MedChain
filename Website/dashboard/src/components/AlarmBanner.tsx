import { useEffect } from 'react';
import { pendingAlarms, useStore } from '../store/useStore';

/**
 * Sayfanın üstündeki durum şeridi. HER ZAMAN aynı yükseklikte durur: alarm
 * gelip gidince sayfa aşağı yukarı kaymaz. Öncelik: onay bekleyen alarm >
 * sistem beklemede > her şey normal.
 */
export default function AlarmBanner() {
  const alarms = useStore((s) => s.alarms);
  const signal = useStore((s) => s.alarmSignal);
  const running = useStore((s) => s.system.running);
  const acknowledge = useStore((s) => s.acknowledge);
  const acknowledgeAll = useStore((s) => s.acknowledgeAll);
  const report = useStore((s) => s.reportBannerLatency);

  const pending = pendingAlarms(alarms);
  const top = pending[0];

  // Ölçüm: mesajın DataSource'a ulaşması (receivedAt) → banner'ın boyanması (şart: < 200 ms)
  useEffect(() => {
    if (signal.n === 0) return;
    const raf = requestAnimationFrame(() => report(Date.now() - signal.at));
    return () => cancelAnimationFrame(raf);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [signal.n]);

  if (top) {
    const nodeLabel = top.node === 3 ? 'Gateway' : `Node ${top.node}`;
    return (
      <div className={`banner ${top.level}`} role="alert">
        <span>🚨</span>
        <span className="grow">
          {nodeLabel} · {top.text}
          {top.count > 1 && ` ×${top.count}`}
          {pending.length > 1 && <span className="more"> &nbsp;+{pending.length - 1} alarm daha</span>}
        </span>
        <button className="btn" onClick={() => acknowledge(top.id)}>Onayla</button>
        {pending.length > 1 && <button className="btn" onClick={acknowledgeAll}>Tümünü onayla</button>}
      </div>
    );
  }
  if (running === false) {
    return (
      <div className="banner idle" role="status">
        <span>⏸</span>
        <span className="grow">Sistem beklemede · kartlar ölçüm yapmıyor. Başlamak için üstteki <b>▶ Başlat</b> düğmesine basın.</span>
      </div>
    );
  }
  return (
    <div className={`banner ${running ? 'calm' : 'unknown'}`} role="status">
      <span>{running ? '✅' : '…'}</span>
      <span className="grow">{running ? 'Sistem çalışıyor · aktif alarm yok' : 'Sistem durumu bekleniyor…'}</span>
    </div>
  );
}
