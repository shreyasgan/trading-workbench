"""Airflow-compatible DAG for nightly L2 ingestion, alpha retraining, and backtest validation."""
from __future__ import annotations

from datetime import datetime, timedelta
import numpy as np

from alpha_engine.backtester import run_vectorized_backtest
from alpha_engine.data_gen import generate_synthetic_l2
from alpha_engine.features import compute_microstructure_features
from alpha_engine.model import AlphaSignalModel
from alpha_engine.store import DuckDBMarketStore

try:
    from airflow import DAG
    from airflow.operators.python import PythonOperator
except ImportError:  # Lightweight fallback so DAG can be validated without Airflow installed
    class DAG:  # type: ignore[no-redef]
        def __init__(self, dag_id: str, **kwargs):
            self.dag_id = dag_id
            self.kwargs = kwargs
            self.tasks: list = []

        def __enter__(self):
            return self

        def __exit__(self, *args):
            return False

    class PythonOperator:  # type: ignore[no-redef]
        def __init__(self, task_id: str, python_callable, dag=None):
            self.task_id = task_id
            self.python_callable = python_callable
            self.downstream: list = []
            if dag is not None:
                dag.tasks.append(self)

        def __rshift__(self, other):
            self.downstream.append(other)
            return other


def run_end_to_end_alpha_job(n_ticks: int = 2000) -> dict[str, float | int]:
    batch = generate_synthetic_l2(n_ticks=n_ticks, seed=7)
    feats = compute_microstructure_features(batch)

    # Target: next-tick mid-price return
    fwd_ret = np.zeros(n_ticks, dtype=np.float64)
    fwd_ret[:-1] = (batch.mid_px[1:] - batch.mid_px[:-1]) / batch.mid_px[:-1]

    split = int(0.7 * n_ticks)
    model = AlphaSignalModel(l2_reg=1e-2).fit(feats.matrix[:split], fwd_ret[:split])
    oos_signals = model.predict(feats.matrix[split:])

    report = run_vectorized_backtest(batch.mid_px[split:], oos_signals, threshold=0.00005)
    store = DuckDBMarketStore(":memory:")
    inserted = store.insert_batch("JPM-US", batch, feats, model.predict(feats.matrix))
    store.close()

    return {
        "rows_stored": inserted,
        "oos_sharpe": report.sharpe_ratio,
        "oos_max_drawdown": report.max_drawdown,
        "oos_n_trades": report.n_trades,
    }


default_args = {
    "owner": "qtr-systematic-quant",
    "retries": 2,
    "retry_delay": timedelta(minutes=5),
}

with DAG(
    dag_id="jpmc_alpha_research_to_prod",
    default_args=default_args,
    description="Nightly L2 microstructure feature engineering, alpha retraining, and DuckDB store refresh",
    schedule_interval="0 22 * * 1-5",
    start_date=datetime(2026, 1, 1),
    catchup=False,
) as dag:
    ingest_and_train = PythonOperator(
        task_id="ingest_features_train_and_backtest",
        python_callable=run_end_to_end_alpha_job,
        dag=dag,
    )
