import type { ReactNode } from 'react';
import { CAN_BUS_TEXT, CONNECTION_TEXT, DOOR_TEXT, NODE_NAMES, accessEventInfo, transportEventInfo } from '../catalog';
import { CONFIG } from '../config';
import { useStore, type EffectiveState } from '../store/useStore';
import { fmtAgo, fmtRh, fmtTemp, fmtTime, fmtUptime, isOutOfRange } from '../utils/format';
import { useNow } from '../utils/useNow';

const STATE_UI: Record<EffectiveState, { text: string; cls: string }> = {
  ONLINE: { text: 'ONLINE', cls: 'lv-ok' },
  OFFLINE: { text: 'OFFLINE', cls: 'lv-critical' },
  UNKNOWN: { text: 'Bilinmiyor', cls: 'lv-muted' },
};

interface CardProps {
  title: string;
  subtitle: string;
  state: EffectiveState;
  lastSeen: number | null;
  children: ReactNode;
}

function Card({ title, subtitle, state, lastSeen, children }: CardProps) {
  const ui = STATE_UI[state];
  // Sistem beklemedeyken (Başlat'a basılmadı) çevrimiçi düğüm ölçüm yapmaz
  const idle = useStore((s) => s.system.running === false);
  return (
    <div className={`card ${state === 'OFFLINE' ? 'offline' : state === 'UNKNOWN' ? 'unknown' : ''} ${idle && state === 'ONLINE' ? 'idle' : ''}`}>
      <div className="title"><b>{title}</b><small>{subtitle}</small></div>
      <div>
        <span className={`badge ${ui.cls}`}><span className="dot" />{ui.text}</span>
        {idle && state === 'ONLINE' && <span className="badge lv-warning" style={{ marginLeft: 6 }}>⏸ Bekliyor</span>}
      </div>
      {children}
      {state === 'OFFLINE' && (
        <div className="row"><span>Son görülme</span><b className="num">{lastSeen ? fmtTime(lastSeen) : '–'}</b></div>
      )}
    </div>
  );
}

const Row = ({ k, v, cls }: { k: string; v: ReactNode; cls?: string }) => (
  <div className="row"><span>{k}</span><b className={`num ${cls ?? ''}`}>{v}</b></div>
);

const { TEMP_MIN_C: lo, TEMP_MAX_C: hi } = CONFIG;
const userName = (idx: number | null) => (idx === null ? '–' : CONFIG.USERS[idx] ?? `#${idx}`);

// Her kart kendi parçasını dinler: başka düğümün mesajı bu kartı yeniden çizdirmez.
function Node1Card() {
  const now = useNow(1000);
  const node = useStore((s) => s.nodes[1]);
  const n1 = useStore((s) => s.n1);
  return (
    <Card title="Node 1" subtitle={NODE_NAMES[1]} state={node.effective} lastSeen={node.lastSeen}>
      <div className={`big num ${isOutOfRange(n1?.temp, lo, hi) && node.effective === 'ONLINE' ? 'bad' : ''}`}>
        {fmtTemp(n1?.temp)}
      </div>
      <Row k="Nem" v={fmtRh(n1?.rh)} />
      <Row k="Güncelleme" v={n1 ? fmtAgo(n1.receivedAt, now) : '–'} />
    </Card>
  );
}

function Node2Card() {
  const node = useStore((s) => s.nodes[2]);
  const door = useStore((s) => s.door);
  const lastAccess = useStore((s) => s.access[0]);
  return (
    <Card title="Node 2" subtitle={NODE_NAMES[2]} state={node.effective} lastSeen={node.lastSeen}>
      <div className={`big ${door === 'OPEN' ? 'warn' : ''}`}>Kapı: {door ? DOOR_TEXT[door] : '–'}</div>
      <Row
        k="Son erişim"
        v={lastAccess ? `${userName(lastAccess.user_idx)} · ${fmtTime(lastAccess.receivedAt)}` : '–'}
      />
      <Row k="Son olay" v={lastAccess ? `${accessEventInfo(lastAccess.event).icon} ${accessEventInfo(lastAccess.event).text}` : '–'} />
      <Row
        k="RFID"
        v={node.flags.rfid_fault ? 'HATA' : node.reported ? 'OK' : '–'}
        cls={node.flags.rfid_fault ? 'bad' : ''}
      />
    </Card>
  );
}

function Node3Card() {
  const now = useNow(1000);
  const node = useStore((s) => s.nodes[3]);
  const gateway = useStore((s) => s.gateway);
  const busState = useStore((s) => s.stats?.can.bus_state ?? null);
  const uptime = gateway.uptime_s !== null && gateway.uptimeAt !== null && node.effective === 'ONLINE'
    ? gateway.uptime_s + (now - gateway.uptimeAt) / 1000 : null;
  const can = busState ? CAN_BUS_TEXT[busState] : null;
  return (
    <Card title="Node 3" subtitle={NODE_NAMES[3]} state={node.effective} lastSeen={node.lastSeen}>
      <div className="big num">{gateway.wifi_rssi !== null ? `${gateway.wifi_rssi} dBm` : '–'} <small style={{ fontSize: 13, fontWeight: 500, color: 'var(--text-2)' }}>Wi-Fi RSSI</small></div>
      <Row k="Uptime" v={uptime !== null ? fmtUptime(uptime) : '–'} />
      <Row
        k="CAN bus"
        v={can ? can.text : '–'}
        cls={can?.level === 'critical' ? 'bad' : can?.level === 'warning' ? 'warn' : ''}
      />
    </Card>
  );
}

function Node4Card() {
  const node = useStore((s) => s.nodes[4]);
  const n4 = useStore((s) => s.n4);
  const lastTransport = useStore((s) => s.transport[0]);
  return (
    <Card title="Node 4" subtitle={NODE_NAMES[4]} state={node.effective} lastSeen={node.lastSeen}>
      <div className={`big num ${isOutOfRange(n4?.temp, lo, hi) && node.effective === 'ONLINE' ? 'bad' : ''}`}>
        {fmtTemp(n4?.temp)}
      </div>
      <Row k="Nem" v={fmtRh(n4?.rh)} />
      <Row k="Yön" v={n4 ? (n4.flipped ? 'TERS' : 'Düz') : '–'} cls={n4?.flipped ? 'bad' : ''} />
      <Row
        k="Son olay"
        v={lastTransport
          ? `${transportEventInfo(lastTransport.event, lastTransport.active).icon} ${transportEventInfo(lastTransport.event, lastTransport.active).text} · ${fmtTime(lastTransport.receivedAt)}`
          : '–'}
      />
    </Card>
  );
}

function BrokerCard() {
  const connection = useStore((s) => s.connection);
  const conn = CONNECTION_TEXT[connection];
  return (
    <div className="card">
      <div className="title"><b>Raspberry Pi</b><small>Broker</small></div>
      <div><span className={`badge lv-${conn.level}`}><span className="dot" />{conn.text}</span></div>
      <Row k="Kaynak" v={CONFIG.DATA_SOURCE === 'mock' ? 'Sahte veri (mock)' : 'MQTT / WebSocket'} />
      <Row k="Adres" v={CONFIG.DATA_SOURCE === 'mock' ? '–' : CONFIG.MQTT_URL} />
    </div>
  );
}

export default function NodeCards() {
  return (
    <div className="cards">
      <Node1Card />
      <Node2Card />
      <Node3Card />
      <Node4Card />
      <BrokerCard />
    </div>
  );
}
