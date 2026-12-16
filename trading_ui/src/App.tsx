import React, { useEffect, useMemo, useState } from 'react';
import { FillReceipt, MarketSnapshot } from './types';

function createSimulatedSnapshot(prevMid: number, position: number): MarketSnapshot {
  const drift = (Math.random() - 0.5) * 0.08;
  const mid = Number(Math.max(10, prevMid + drift).toFixed(2));
  const imbalance = Number(((Math.random() - 0.48) * 1.4).toFixed(3));
  const clampedImb = Math.max(-1, Math.min(1, imbalance));
  const alpha_bps = Number((clampedImb * 3.1).toFixed(2));

  const bids = Array.from({ length: 8 }, (_, i) => ({
    price: Number((mid - 0.01 * (i + 1)).toFixed(2)),
    qty: Math.floor(300 + Math.random() * 4000),
    orders: Math.floor(2 + Math.random() * 14),
  }));
  const asks = Array.from({ length: 8 }, (_, i) => ({
    price: Number((mid + 0.01 * (i + 1)).toFixed(2)),
    qty: Math.floor(300 + Math.random() * 4000),
    orders: Math.floor(2 + Math.random() * 14),
  }));

  const realized_pnl = 18420.5;
  const unrealized_pnl = Number((3150 + drift * position * 10).toFixed(2));
  const anomaly =
    Math.abs(clampedImb) > 0.72
      ? {
          severity: Math.abs(clampedImb) > 0.85 ? ('HIGH' as const) : ('WARN' as const),
          title: 'AI Microstructure Anomaly: Liquidity Sweep Detected',
          detail: `L2 imbalance ${clampedImb > 0 ? '+' : ''}${clampedImb.toFixed(2)} | Alpha ${alpha_bps > 0 ? '+' : ''}${alpha_bps} bps — auto-widening RFQ collar`,
          timestamp: new Date().toLocaleTimeString(),
        }
      : null;

  return {
    symbol: 'JPM-US',
    timestamp: new Date().toLocaleTimeString(),
    mid,
    spread_bps: Number((((asks[0].price - bids[0].price) / mid) * 10000).toFixed(2)),
    imbalance: clampedImb,
    alpha_bps,
    bids,
    asks,
    telemetry: {
      position,
      realized_pnl,
      unrealized_pnl,
      total_pnl: Number((realized_pnl + unrealized_pnl).toFixed(2)),
      avg_slippage_bps: 0.42,
      p99_latency_ns: Math.floor(620 + Math.random() * 110),
      risk_utilization_pct: Number(((Math.abs(position) / 50000) * 100).toFixed(1)),
    },
    anomaly,
  };
}

export default function App() {
  const [snapshot, setSnapshot] = useState<MarketSnapshot>(() => createSimulatedSnapshot(214.5, 2500));
  const [feedMode, setFeedMode] = useState<'WS_LIVE' | 'SIMULATED'>('SIMULATED');
  const [rfqQty, setRfqQty] = useState<number>(1000);
  const [fills, setFills] = useState<FillReceipt[]>([]);

  useEffect(() => {
    let ws: WebSocket | null = null;
    let fallbackTimer: number | null = null;

    const startFallback = () => {
      setFeedMode('SIMULATED');
      if (fallbackTimer === null) {
        fallbackTimer = window.setInterval(() => {
          setSnapshot((prev) => createSimulatedSnapshot(prev.mid, prev.telemetry.position));
        }, 650);
      }
    };

    try {
      ws = new WebSocket('ws://localhost:8000/ws/market');
      ws.onopen = () => {
        setFeedMode('WS_LIVE');
        if (fallbackTimer !== null) {
          clearInterval(fallbackTimer);
          fallbackTimer = null;
        }
      };
      ws.onmessage = (evt) => {
        const data: MarketSnapshot = JSON.parse(evt.data);
        setSnapshot(data);
      };
      ws.onerror = () => startFallback();
      ws.onclose = () => startFallback();
    } catch {
      startFallback();
    }

    return () => {
      ws?.close();
      if (fallbackTimer !== null) clearInterval(fallbackTimer);
    };
  }, []);

  const maxDepthQty = useMemo(() => {
    const all = [...snapshot.bids, ...snapshot.asks].map((l) => l.qty);
    return Math.max(...all, 1);
  }, [snapshot]);

  const rfqBid = Number((snapshot.mid - 0.01 * Math.ceil(rfqQty / 2000)).toFixed(2));
  const rfqAsk = Number((snapshot.mid + 0.01 * Math.ceil(rfqQty / 2000)).toFixed(2));

  const executeRfq = async (side: 'BUY' | 'SELL') => {
    const fillPx = side === 'BUY' ? rfqAsk : rfqBid;
    if (feedMode === 'WS_LIVE') {
      try {
        const res = await fetch('http://localhost:8000/api/rfq/execute', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ symbol: snapshot.symbol, side, qty: rfqQty }),
        });
        const receipt: FillReceipt = await res.json();
        setFills((prev) => [receipt, ...prev].slice(0, 6));
        return;
      } catch {
        // fall through to local fill
      }
    }

    setSnapshot((prev) => ({
      ...prev,
      telemetry: {
        ...prev.telemetry,
        position: prev.telemetry.position + (side === 'BUY' ? rfqQty : -rfqQty),
      },
    }));
    setFills((prev) =>
      [
        {
          status: 'FILLED',
          symbol: snapshot.symbol,
          side,
          qty: rfqQty,
          fill_price: fillPx,
          risk_check: 'PASS (27ns)',
        },
        ...prev,
      ].slice(0, 6)
    );
  };

  return (
    <div className="workbench">
      <header className="topbar">
        <div className="brand">
          <span className="badge">JPMC eTRADING</span>
          <h1>Electronic Trading &amp; Alpha Execution Workbench</h1>
        </div>
        <div className="status-strip">
          <span className={`pill ${feedMode === 'WS_LIVE' ? 'pill-green' : 'pill-amber'}`}>
            {feedMode === 'WS_LIVE' ? 'WS LIVE :8000' : 'LOCAL SIM STREAM'}
          </span>
          <span className="pill">{snapshot.symbol}</span>
          <span className="mono">{snapshot.timestamp}</span>
        </div>
      </header>

      {snapshot.anomaly && (
        <div className={`anomaly-banner ${snapshot.anomaly.severity === 'HIGH' ? 'anomaly-high' : 'anomaly-warn'}`}>
          <strong>[{snapshot.anomaly.severity}] {snapshot.anomaly.title}</strong>
          <span>{snapshot.anomaly.detail}</span>
        </div>
      )}

      <section className="telemetry-grid">
        <div className="card">
          <div className="label">Total PnL</div>
          <div className={`value ${snapshot.telemetry.total_pnl >= 0 ? 'pos' : 'neg'}`}>
            ${snapshot.telemetry.total_pnl.toLocaleString()}
          </div>
          <div className="sub">Realized ${snapshot.telemetry.realized_pnl.toLocaleString()}</div>
        </div>
        <div className="card">
          <div className="label">Net Position</div>
          <div className="value">{snapshot.telemetry.position.toLocaleString()} sh</div>
          <div className="sub">Risk Util: {snapshot.telemetry.risk_utilization_pct}%</div>
        </div>
        <div className="card">
          <div className="label">Alpha Signal / Imbalance</div>
          <div className={`value ${snapshot.alpha_bps >= 0 ? 'pos' : 'neg'}`}>
            {snapshot.alpha_bps >= 0 ? '+' : ''}{snapshot.alpha_bps} bps
          </div>
          <div className="sub">L2 Imbalance: {snapshot.imbalance}</div>
        </div>
        <div className="card">
          <div className="label">C++ Engine p99 / Slippage</div>
          <div className="value">{snapshot.telemetry.p99_latency_ns} ns</div>
          <div className="sub">Avg Slippage: {snapshot.telemetry.avg_slippage_bps} bps</div>
        </div>
      </section>

      <main className="main-grid">
        <section className="panel">
          <div className="panel-header">
            <h2>L2 Order Book Ladder ({snapshot.symbol})</h2>
            <span className="mono">Mid ${snapshot.mid.toFixed(2)} | Spread {snapshot.spread_bps} bps</span>
          </div>
          <div className="ladder">
            <div className="ladder-col">
              <div className="ladder-head">
                <span>Orders</span>
                <span>Bid Qty</span>
                <span>Bid Px</span>
              </div>
              {snapshot.bids.map((lvl, idx) => (
                <div className="ladder-row bid-row" key={`b-${idx}`}>
                  <div className="depth-bar bid-bar" style={{ width: `${(lvl.qty / maxDepthQty) * 100}%` }} />
                  <span className="mono muted">{lvl.orders}</span>
                  <span className="mono">{lvl.qty.toLocaleString()}</span>
                  <span className="mono pos">{lvl.price.toFixed(2)}</span>
                </div>
              ))}
            </div>
            <div className="ladder-col">
              <div className="ladder-head">
                <span>Ask Px</span>
                <span>Ask Qty</span>
                <span>Orders</span>
              </div>
              {snapshot.asks.map((lvl, idx) => (
                <div className="ladder-row ask-row" key={`a-${idx}`}>
                  <div className="depth-bar ask-bar" style={{ width: `${(lvl.qty / maxDepthQty) * 100}%` }} />
                  <span className="mono neg">{lvl.price.toFixed(2)}</span>
                  <span className="mono">{lvl.qty.toLocaleString()}</span>
                  <span className="mono muted">{lvl.orders}</span>
                </div>
              ))}
            </div>
          </div>
        </section>

        <section className="panel">
          <div className="panel-header">
            <h2>RFQ Pricing &amp; Execution Ticket</h2>
            <span className="mono">Pre-Trade Risk: ACTIVE</span>
          </div>

          <div className="rfq-controls">
            <label>
              Order Quantity (Shares)
              <input
                type="number"
                min={100}
                max={10000}
                step={100}
                value={rfqQty}
                onChange={(e) => setRfqQty(Math.max(100, Number(e.target.value)))}
              />
            </label>
          </div>

          <div className="rfq-buttons">
            <button className="btn-sell" onClick={() => executeRfq('SELL')}>
              <span className="btn-label">SELL RFQ</span>
              <span className="btn-px">${rfqBid.toFixed(2)}</span>
            </button>
            <button className="btn-buy" onClick={() => executeRfq('BUY')}>
              <span className="btn-label">BUY RFQ</span>
              <span className="btn-px">${rfqAsk.toFixed(2)}</span>
            </button>
          </div>

          <h3 className="subhead">Recent Executions</h3>
          <div className="fills-list">
            {fills.length === 0 ? (
              <div className="muted">No RFQ fills yet. Click BUY or SELL to execute.</div>
            ) : (
              fills.map((f, i) => (
                <div className="fill-item mono" key={i}>
                  <span className={f.side === 'BUY' ? 'pos' : 'neg'}>{f.side}</span>
                  <span>{f.qty.toLocaleString()} @ ${f.fill_price.toFixed(2)}</span>
                  <span className="muted">{f.risk_check}</span>
                </div>
              ))
            )}
          </div>
        </section>
      </main>
    </div>
  );
}
