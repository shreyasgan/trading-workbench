from __future__ import annotations

from dataclasses import dataclass
import numpy as np

from .data_gen import L2TickBatch


@dataclass
class MicrostructureFeatures:
    ofi: np.ndarray             # Order Flow Imbalance (Cont, Kukanov, Stoikov 2014)
    book_imbalance: np.ndarray  # (bid_qty - ask_qty) / (bid_qty + ask_qty)
    micro_price: np.ndarray     # Volume-weighted micro-price
    micro_alpha: np.ndarray     # (micro_price - mid_px) / mid_px in bps
    spread_bps: np.ndarray      # (ask_px - bid_px) / mid_px in bps
    matrix: np.ndarray          # Feature matrix (N, 4)


def compute_microstructure_features(batch: L2TickBatch) -> MicrostructureFeatures:
    """Compute OFI, book imbalance, micro-price, micro-alpha, and spread in bps."""
    bid_px = batch.bid_px
    ask_px = batch.ask_px
    bid_q = batch.bid_qty.astype(np.float64)
    ask_q = batch.ask_qty.astype(np.float64)
    mid = batch.mid_px

    # Book imbalance in [-1, 1]
    denom = np.maximum(bid_q + ask_q, 1.0)
    book_imbalance = (bid_q - ask_q) / denom

    # Micro-price: (bid_px * ask_qty + ask_px * bid_qty) / (bid_qty + ask_qty)
    micro_price = (bid_px * ask_q + ask_px * bid_q) / denom
    micro_alpha = ((micro_price - mid) / np.maximum(mid, 1e-9)) * 10_000.0
    spread_bps = ((ask_px - bid_px) / np.maximum(mid, 1e-9)) * 10_000.0

    # Order Flow Imbalance (OFI)
    n = len(bid_px)
    ofi = np.zeros(n, dtype=np.float64)
    if n > 1:
        db = np.diff(bid_px)
        da = np.diff(ask_px)
        e_bid = np.where(db > 0, bid_q[1:], np.where(db == 0, bid_q[1:] - bid_q[:-1], -bid_q[:-1]))
        e_ask = np.where(da < 0, ask_q[1:], np.where(da == 0, ask_q[1:] - ask_q[:-1], -ask_q[:-1]))
        ofi[1:] = e_bid - e_ask

    # Normalize OFI by rolling std for numerical stability
    ofi_std = np.std(ofi) if np.std(ofi) > 1e-9 else 1.0
    ofi_z = ofi / ofi_std

    matrix = np.column_stack([ofi_z, book_imbalance, micro_alpha, spread_bps])
    return MicrostructureFeatures(
        ofi=ofi,
        book_imbalance=book_imbalance,
        micro_price=micro_price,
        micro_alpha=micro_alpha,
        spread_bps=spread_bps,
        matrix=matrix,
    )
