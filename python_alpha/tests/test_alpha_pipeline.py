from __future__ import annotations

import numpy as np

from alpha_engine.backtester import run_vectorized_backtest
from alpha_engine.data_gen import generate_synthetic_l2
from alpha_engine.features import compute_microstructure_features
from alpha_engine.model import AlphaSignalModel
from alpha_engine.store import DuckDBMarketStore
from dags.alpha_pipeline_dag import dag, run_end_to_end_alpha_job


def test_synthetic_l2_generator():
    batch = generate_synthetic_l2(n_ticks=500, seed=42)
    assert len(batch.mid_px) == 500
    assert np.all(batch.ask_px > batch.bid_px)
    assert np.all(batch.bid_qty > 0) and np.all(batch.ask_qty > 0)


def test_microstructure_features():
    batch = generate_synthetic_l2(n_ticks=300, seed=123)
    feats = compute_microstructure_features(batch)
    assert feats.matrix.shape == (300, 4)
    assert np.all(feats.book_imbalance >= -1.0) and np.all(feats.book_imbalance <= 1.0)
    assert np.all(feats.micro_price >= batch.bid_px - 1e-9)
    assert np.all(feats.micro_price <= batch.ask_px + 1e-9)
    assert np.all(feats.spread_bps > 0)


def test_alpha_model_and_backtester():
    batch = generate_synthetic_l2(n_ticks=1500, seed=42)
    feats = compute_microstructure_features(batch)
    fwd_ret = np.zeros(1500, dtype=np.float64)
    fwd_ret[:-1] = (batch.mid_px[1:] - batch.mid_px[:-1]) / batch.mid_px[:-1]

    model = AlphaSignalModel(l2_reg=1e-2).fit(feats.matrix[:1000], fwd_ret[:1000])
    preds = model.predict(feats.matrix[1000:])
    assert preds.shape == (500,)
    assert np.isfinite(preds).all()

    report = run_vectorized_backtest(batch.mid_px[1000:], preds, threshold=0.00005)
    assert np.isfinite(report.sharpe_ratio)
    assert report.max_drawdown >= 0.0
    assert report.total_turnover >= 0.0
    assert report.total_slippage_bps >= 0.0


def test_duckdb_market_store():
    batch = generate_synthetic_l2(n_ticks=200, seed=9)
    feats = compute_microstructure_features(batch)
    signals = np.zeros(200, dtype=np.float64)

    store = DuckDBMarketStore(":memory:")
    inserted = store.insert_batch("JPM-US", batch, feats, signals)
    assert inserted == 200
    summary = store.query_summary("JPM-US")
    assert summary["count"] == 200
    assert summary["avg_mid_px"] > 0
    store.close()


def test_airflow_dag_execution():
    assert dag.dag_id == "jpmc_alpha_research_to_prod"
    res = run_end_to_end_alpha_job(n_ticks=600)
    assert res["rows_stored"] == 600
    assert np.isfinite(res["oos_sharpe"])
