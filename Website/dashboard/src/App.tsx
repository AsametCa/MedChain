import { useEffect, useMemo, useRef, useState } from 'react';
import { CONFIG } from './config';
import type { DataSource } from './data/DataSource';
import { MockDataSource } from './data/MockDataSource';
import { MqttDataSource } from './data/MqttDataSource';
import { pendingAlarms, useStore } from './store/useStore';
import { beep } from './utils/sound';
import Header from './components/Header';
import AlarmBanner from './components/AlarmBanner';
import NodeCards from './components/NodeCard';
import TempChart from './components/TempChart';
import AlarmList from './components/AlarmList';
import AccessLog from './components/AccessLog';
import TransportEvents from './components/TransportEvents';
import NetStats from './components/NetStats';
import DemoPanel from './components/DemoPanel';
import ErrorBoundary from './components/ErrorBoundary';
import type { InboundMessage } from './types';

export type Theme = 'light' | 'dark';

function readTheme(): Theme {
  try { return localStorage.getItem('medchain.theme') === 'dark' ? 'dark' : 'light'; } catch { return 'light'; }
}

function faviconHref(color: string) {
  const svg = `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 32 32"><circle cx="16" cy="16" r="14" fill="${color}"/><path d="M13 8h6v5h5v6h-5v5h-6v-5H8v-6h5z" fill="#fff"/></svg>`;
  return 'data:image/svg+xml,' + encodeURIComponent(svg);
}

/** Yeni alarm → ses; onay bekleyen alarm → sekme başlığı + (arka plandaysa) kırmızı favicon */
function useAlarmSideEffects() {
  const signal = useStore((s) => s.alarmSignal);
  const pending = useStore((s) => pendingAlarms(s.alarms).length);
  const [hidden, setHidden] = useState(() => document.hidden);
  const lastBeep = useRef(0);

  useEffect(() => {
    if (signal.n === 0) return;
    // Arka arkaya gelen alarmlar ses seline dönmesin
    if (Date.now() - lastBeep.current < CONFIG.BEEP_MIN_GAP_MS) return;
    lastBeep.current = Date.now();
    beep(signal.level === 'critical' ? 3 : 1, signal.level === 'critical' ? 880 : 660);
  }, [signal]);

  useEffect(() => {
    const onVis = () => setHidden(document.hidden);
    document.addEventListener('visibilitychange', onVis);
    return () => document.removeEventListener('visibilitychange', onVis);
  }, []);

  useEffect(() => {
    document.title = pending > 0 ? '(!) MedChain' : 'MedChain';
    const link = document.getElementById('favicon') as HTMLLinkElement | null;
    if (link) link.href = faviconHref(pending > 0 && hidden ? '#d0191f' : '#158a3e');
  }, [pending, hidden]);
}

export default function App() {
  const source: DataSource = useMemo(
    () => (CONFIG.DATA_SOURCE === 'mock' ? new MockDataSource() : new MqttDataSource()),
    [],
  );
  const [theme, setTheme] = useState<Theme>(readTheme);

  useEffect(() => {
    document.documentElement.dataset.theme = theme;
    try { localStorage.setItem('medchain.theme', theme); } catch { /* yok say */ }
  }, [theme]);

  useEffect(() => {
    const st = useStore.getState();
    // Mesajlar kuyrukta toplanir ve UI_FLUSH_MS'de bir topluca islenir: React
    // ayni turdaki tum guncellemeleri TEK render'da birlestirir. Mesaj seli
    // (alarm firtinasi vb.) sayfayi kilitlemez, ekran en fazla 4 Hz yenilenir.
    let queue: InboundMessage[] = [];
    const offMsg = source.onMessage((m) => { queue.push(m); });
    const offConn = source.onConnection((c) => st.setConnection(c));
    source.start();
    const flush = setInterval(() => {
      const batch = queue;
      queue = [];
      const s = useStore.getState();
      for (const m of batch) {
        try { s.ingest(m); } catch (e) { console.error('[ingest] mesaj işlenemedi, atlandı', m.topic, e); }
      }
      s.tick(Date.now());
    }, CONFIG.UI_FLUSH_MS);
    return () => { offMsg(); offConn(); source.stop(); clearInterval(flush); };
  }, [source]);

  useAlarmSideEffects();

  return (
    <div className="app">
      <ErrorBoundary name="Üst çubuk">
        <Header
          theme={theme}
          onToggleTheme={() => setTheme((t) => (t === 'light' ? 'dark' : 'light'))}
          onRun={(run) => source.sendRun(run)}
        />
      </ErrorBoundary>
      <ErrorBoundary name="Durum şeridi"><AlarmBanner /></ErrorBoundary>
      <ErrorBoundary name="Düğüm kartları"><NodeCards /></ErrorBoundary>
      <div className="grid2">
        <ErrorBoundary name="Dolap sıcaklığı"><TempChart node={1} title="Dolap sıcaklığı" theme={theme} /></ErrorBoundary>
        <ErrorBoundary name="Taşıma kutusu sıcaklığı"><TempChart node={4} title="Taşıma kutusu sıcaklığı" theme={theme} /></ErrorBoundary>
      </div>
      <div className="grid2">
        <ErrorBoundary name="Alarmlar"><AlarmList /></ErrorBoundary>
        <ErrorBoundary name="Erişim kayıtları"><AccessLog /></ErrorBoundary>
      </div>
      <div className="grid2">
        <ErrorBoundary name="Taşıma olayları"><TransportEvents /></ErrorBoundary>
        <ErrorBoundary name="Ağ istatistikleri"><NetStats /></ErrorBoundary>
      </div>
      {source instanceof MockDataSource && <DemoPanel mock={source} />}
    </div>
  );
}
