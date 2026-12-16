from __future__ import annotations

import duckdb
import numpy as np

from .data_gen import L2TickBatch
from .features import MicrostructureFeatures


class DuckDBMarketStore:
    """Embedded DuckDB analytical store for L2 ticks, microstructure features, and alpha signals."""

    def __init__(self, db_path: str = ":memory:") -> None:
        self.con = duckdb.connect(db_path)
        self.con.execute(
            """
            CREATE TABLE IF NOT EXISTS l2_signals (
                ts_ms BIGINT,
                symbol VARCHAR,
                bid_px DOUBLE,
                ask_px DOUBLE,
                bid_qty BIGINT,
                ask_qty BIGINT,
                mid_px DOUBLE,
                ofi DOUBLE,
                book_imbalance DOUBLE,
                micro_price DOUBLE,
                alpha_signal DOUBLE
            )
            """
        )

    def insert_batch(
        self,
        symbol: str,
        batch: L2TickBatch,
        features: MicrostructureFeatures,
        signals: np.ndarray,
    ) -> int:
        rows = [
            (
                int(batch.timestamps_ms[i]),
                symbol,
                float(batch.bid_px[i]),
                float(batch.ask_px[i]),
                int(batch.bid_qty[i]),
                int(batch.ask_qty[i]),
                float(batch.mid_px[i]),
                float(features.ofi[i]),
                float(features.book_imbalance[i]),
                float(features.micro_price[i]),
                float(signals[i]),
            )
            for i in range(len(batch.timestamps_ms))
        ]
        self.con.executemany(
            "INSERT INTO l2_signals VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
            rows,
        )
        return len(rows)

    def query_summary(self, symbol: str) -> dict[str, float | int]:
        row = self.con.execute(
            """
            SELECT
                COUNT(*),
                AVG(mid_px),
                AVG(book_imbalance),
                AVG(alpha_signal)
            FROM l2_signals
            WHERE symbol = ?
            """,
            [symbol],
        ).fetchone()
        assert row is not None
        return {
            "count": int(row[0]),
            "avg_mid_px": float(row[1] or 0.0),
            "avg_imbalance": float(row[2] or 0.0),
            "avg_alpha_signal": float(row[3] or 0.0),
        }

    def close(self) -> None:
        self.con.close()
