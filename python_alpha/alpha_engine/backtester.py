from __future__ import annotations

from dataclasses import dataclass
import numpy as np


@dataclass
class BacktestReport:
    sharpe_ratio: float
    max_drawdown: float
    total_return_bps: float
    total_turnover: float
    total_slippage_bps: float
    hit_rate: float
    n_trades: int


def run_vectorized_backtest(
    mid_px: np.ndarray,
    signals: np.ndarray,
    threshold: float = 0.0001,
    fee_bps: float = 0.2,
    slippage_bps: float = 0.5,
    periods_per_year: float = 252 * 6.5 * 3600 * 10,  # 100ms ticks
) -> BacktestReport:
    """Transaction-cost-aware vectorized backtester."""
    n = len(mid_px)
    if n < 2:
        return BacktestReport(0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0)

    # Discretize signal into target position {-1, 0, +1}
    pos = np.where(signals > threshold, 1.0, np.where(signals < -threshold, -1.0, 0.0))
    # Shift position by 1 tick to avoid look-ahead bias
    held_pos = np.zeros(n, dtype=np.float64)
    held_pos[1:] = pos[:-1]

    # Simple returns
    fwd_ret = np.zeros(n, dtype=np.float64)
    fwd_ret[1:] = (mid_px[1:] - mid_px[:-1]) / np.maximum(mid_px[:-1], 1e-9)

    # Turnover & transaction costs
    delta_pos = np.abs(np.diff(held_pos, prepend=0.0))
    cost_rate = (fee_bps + slippage_bps) / 10_000.0
    tc = delta_pos * cost_rate
    slippage_only = delta_pos * (slippage_bps / 10_000.0)

    net_ret = held_pos * fwd_ret - tc
    cum_ret = np.cumsum(net_ret)
    running_max = np.maximum.accumulate(np.maximum(cum_ret, 0.0))
    drawdowns = running_max - cum_ret
    max_dd = float(np.max(drawdowns)) if len(drawdowns) else 0.0

    std = float(np.std(net_ret))
    mean = float(np.mean(net_ret))
    sharpe = (mean / std) * np.sqrt(periods_per_year) if std > 1e-12 else 0.0

    active_mask = held_pos != 0
    hit_rate = float(np.mean(net_ret[active_mask] > 0)) if np.any(active_mask) else 0.0

    return BacktestReport(
        sharpe_ratio=float(sharpe),
        max_drawdown=max_dd,
        total_return_bps=float(cum_ret[-1] * 10_000.0),
        total_turnover=float(np.sum(delta_pos)),
        total_slippage_bps=float(np.sum(slippage_only) * 10_000.0),
        hit_rate=hit_rate,
        n_trades=int(np.sum(delta_pos > 0)),
    )
