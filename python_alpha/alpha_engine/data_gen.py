from __future__ import annotations

from dataclasses import dataclass
import numpy as np


@dataclass
class L2TickBatch:
    timestamps_ms: np.ndarray
    bid_px: np.ndarray
    ask_px: np.ndarray
    bid_qty: np.ndarray
    ask_qty: np.ndarray
    mid_px: np.ndarray


def generate_synthetic_l2(
    n_ticks: int = 2000,
    start_price: float = 100.0,
    tick_size: float = 0.01,
    seed: int = 42,
) -> L2TickBatch:
    """Generate synthetic L2 top-of-book ticks with microstructure autocorrelation."""
    rng = np.random.default_rng(seed)
    timestamps_ms = np.arange(n_ticks, dtype=np.int64) * 100 + 1_700_000_000_000

    # Latent order-flow pressure drives short-horizon price drift
    pressure = np.zeros(n_ticks, dtype=np.float64)
    for i in range(1, n_ticks):
        pressure[i] = 0.72 * pressure[i - 1] + rng.normal(0.0, 0.35)

    bid_qty = np.clip(np.round(500 + 250 * pressure + rng.normal(0, 80, n_ticks)), 20, 5000).astype(np.int64)
    ask_qty = np.clip(np.round(500 - 250 * pressure + rng.normal(0, 80, n_ticks)), 20, 5000).astype(np.int64)

    returns = 0.00018 * pressure + rng.normal(0.0, 0.00025, n_ticks)
    mid_raw = start_price * np.exp(np.cumsum(returns))

    half_spread = tick_size * rng.choice([0.5, 1.0, 1.5], size=n_ticks, p=[0.6, 0.3, 0.1])
    bid_px = np.round((mid_raw - half_spread) / tick_size) * tick_size
    ask_px = np.maximum(bid_px + tick_size, np.round((mid_raw + half_spread) / tick_size) * tick_size)
    mid_px = 0.5 * (bid_px + ask_px)

    return L2TickBatch(
        timestamps_ms=timestamps_ms,
        bid_px=bid_px,
        ask_px=ask_px,
        bid_qty=bid_qty,
        ask_qty=ask_qty,
        mid_px=mid_px,
    )
