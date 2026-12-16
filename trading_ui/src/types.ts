export interface BookLevel {
  price: number;
  qty: number;
  orders: number;
}

export interface Telemetry {
  position: number;
  realized_pnl: number;
  unrealized_pnl: number;
  total_pnl: number;
  avg_slippage_bps: number;
  p99_latency_ns: number;
  risk_utilization_pct: number;
}

export interface AnomalyAlert {
  severity: 'HIGH' | 'WARN';
  title: string;
  detail: string;
  timestamp: string;
}

export interface MarketSnapshot {
  symbol: string;
  timestamp: string;
  mid: number;
  spread_bps: number;
  imbalance: number;
  alpha_bps: number;
  bids: BookLevel[];
  asks: BookLevel[];
  telemetry: Telemetry;
  anomaly: AnomalyAlert | null;
}

export interface FillReceipt {
  status: string;
  symbol: string;
  side: 'BUY' | 'SELL';
  qty: number;
  fill_price: number;
  risk_check: string;
}
