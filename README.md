# Real-Time Electronic Trading & Alpha Execution Workbench

A monorepo implementing the three core layers of an electronic trading desk:
1. **`cpp_engine/`** — C++20 limit order book, wire-frame market data normalizer, pre-trade risk engine, unit tests, and nanosecond latency benchmark.
2. **`python_alpha/`** — Synthetic L2 tick generator, microstructure feature engineering (OFI, book imbalance, micro-price), alpha signal model (PyTorch MLP with NumPy Ridge fallback), transaction-cost-aware vectorized backtester, DuckDB store, FastAPI/WebSocket gateway, and Airflow-compatible DAG.
3. **`trading_ui/`** — React + TypeScript + Vite desk interface with a live WebSocket-fed L2 order book ladder, RFQ pricing and execution ticket, PnL/risk/slippage telemetry, and microstructure anomaly alert banner.

## Architecture

```mermaid
flowchart LR
    Feed["Wire Market Data (ITCH-style)"] --> Norm["C++20 MarketDataNormalizer"]
    Norm --> LOB["C++20 LimitOrderBook (Price-Time)"]
    LOB --> Risk["C++20 PreTradeRiskEngine"]
    LOB --> PyGen["Python L2 Feature & Alpha Pipeline"]
    PyGen --> Duck["DuckDB Analytical Store"]
    PyGen --> DAG["Airflow Nightly Retrain DAG"]
    PyGen --> WS["FastAPI WebSocket Gateway (:8000)"]
    WS --> UI["React/TS eTrading Desk UI (:5173)"]
```

## Measured Performance & Verification

All components were compiled and verified on Linux (Ubuntu 24.04, `g++ 13.3.0 -O3`, Python 3.12, Node 22):

### C++20 Engine Latency Benchmark (`./cpp_engine/build/lob_bench`, 100,000 ops each)

| Component | p50 | p99 | p99.9 | Throughput |
| :--- | ---: | ---: | ---: | ---: |
| `MarketDataNormalizer::parse` | 150 ns | 265 ns | 530 ns | 4.86M ops/s |
| `PreTradeRiskEngine::check_order` | 27 ns | 29 ns | 33 ns | 15.54M ops/s |
| `LimitOrderBook::add_order` | 183 ns | 685 ns | 1,414 ns | 3.51M ops/s |

- **C++ Unit Tests (`ctest`):** 4/4 suites passed (price-time matching & partial fills, L2 snapshot & spread bps, normalizer sequence-gap detection & malformed frame rejection, pre-trade risk checks: max size, max notional, net position, fat-finger collar, kill switch).
- **Python Pipeline Tests (`pytest`):** 5/5 tests passed (L2 generator invariants, OFI/imbalance/micro-price bounds, Ridge alpha fit & OOS vectorized backtest, DuckDB batch insert & aggregation, Airflow DAG execution).
- **Trading UI (`npm run build`):** Zero TypeScript or Vite bundling errors.

## Known Trade-Offs & Limits

- **`std::map` vs. flat array price levels:** `LimitOrderBook` uses `std::map<Price, PriceLevel>` with `std::deque<Order>` and an `unordered_map` order index. This keeps code simple and handles arbitrary price ranges without pre-allocating a fixed tick array, at the cost of pointer-chasing on deep sweeps (visible in the 1.41 µs p99.9 tail). Production matching engines for bounded tick grids typically replace `std::map` with a flat ring buffer or intrusive linked list.
- **Cancel complexity:** `cancel_order` locates the price level in O(1) via `order_index_`, then scans the `std::deque` at that level linearly. For levels with thousands of resting orders, an intrusive doubly-linked list gives O(1) cancel.
- **Vectorized backtester assumptions:** The backtester shifts signals by 1 tick to prevent look-ahead bias and charges explicit fee + slippage bps per unit of turnover, but does not model queue-position priority or partial fills on passive limit orders.
- **UI WebSocket fallback:** If the FastAPI WebSocket server on `:8000` is unavailable, `trading_ui` degrades gracefully to a local simulated stream so the UI remains inspectable standalone.

## Quickstart

```bash
# 1. C++20 Engine: build, test, and benchmark
cmake -S cpp_engine -B cpp_engine/build -DCMAKE_BUILD_TYPE=Release
cmake --build cpp_engine/build -j
ctest --test-dir cpp_engine/build --output-on-failure
./cpp_engine/build/lob_bench

# 2. Python Alpha Pipeline & WebSocket Gateway
python3 -m venv python_alpha/.venv
python_alpha/.venv/bin/pip install -r python_alpha/requirements.txt
PYTHONPATH=python_alpha python_alpha/.venv/bin/pytest -v python_alpha/tests
PYTHONPATH=python_alpha python_alpha/.venv/bin/uvicorn alpha_engine.ws_server:app --port 8000

# 3. React/TS Trading Desk UI
cd trading_ui && npm install && npm run dev
```

## Resume Bullets (Tailored to Electronic Trading & Quant Dev Roles)

- Engineered a C++20 price-time limit order book, zero-allocation wire-frame normalizer, and pre-trade risk engine (size, notional, net position, fat-finger collar, kill switch) achieving 183 ns p50 / 685 ns p99 order matching (3.51M ops/s) and 27 ns p50 risk checks.
- Built a Python microstructure alpha pipeline computing Order Flow Imbalance (OFI), L2 book imbalance, and micro-price with a look-ahead-free, transaction-cost-aware vectorized backtester, DuckDB analytical store, and Airflow-compatible nightly retraining DAG.
- Developed a React + TypeScript low-latency trading desk UI fed by a FastAPI WebSocket gateway, featuring an L2 depth ladder, RFQ pricing/execution ticket, real-time PnL/slippage/p99 latency telemetry, and liquidity-sweep anomaly alerts.
