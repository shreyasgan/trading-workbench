# Architecture Decision Record (ADR)

## ADR-001: Fixed-Point Integer Ticks for C++20 Order Book Pricing
- **Decision:** Represent prices as `int64_t` fixed-point ticks (1 tick = $0.01) rather than `double`.
- **Rationale:** Floating-point rounding breaks exact price-level equality in map keys (`100.10 + 0.20 != 100.30`). Fixed-point `int64_t` guarantees deterministic matching and exact notional arithmetic.
- **Failure Mode / Limit:** Overflow if `qty * price` exceeds `INT64_MAX` (~9.22e18). Guarded by `max_order_qty` and `max_order_notional_ticks` in `PreTradeRiskEngine` before orders reach the book.

## ADR-002: Zero-Allocation Wire-Frame Parsing with `std::from_chars`
- **Decision:** Parse pipe-delimited ITCH-inspired market data frames using `std::string_view` slicing and `std::from_chars` instead of `std::stringstream` or `std::stoi`.
- **Rationale:** Avoids heap allocations and locale overhead on the hot path, keeping `MarketDataNormalizer::parse` at 150 ns p50 / 265 ns p99.
- **Edge Cases Handled:** Missing fields, non-numeric tokens, unknown message types/sides return `std::nullopt`. Sequence number jumps set `seq_gap_detected = true` and increment `gap_count_` so downstream consumers can trigger a snapshot recovery.

## ADR-003: Pre-Trade Risk Checks Before Order Book Entry
- **Decision:** Enforce five synchronous checks in `PreTradeRiskEngine::check_order`: kill switch, positive qty/price, max order size, max notional, projected net position, and fat-finger price collar around reference mid.
- **Trade-off:** Adds ~27 ns p50 latency per order, which is negligible relative to matching and network RTT, while preventing runaway inventory or fat-finger sweeps.
- **Edge Case:** Risk-reducing orders (e.g., selling when net long near the position limit) are explicitly permitted because `std::abs(net_position + signed_qty)` decreases.

## ADR-004: Dual-Backend Alpha Model (PyTorch MLP + NumPy Ridge Fallback)
- **Decision:** Default to PyTorch when installed, falling back transparently to closed-form L2-regularized Ridge regression in pure NumPy.
- **Rationale:** Keeps CI fast and deterministic in minimal containers without a 2 GB PyTorch wheel, while preserving the exact `fit`/`predict` interface for GPU research environments.
- **Limit:** Ridge regression captures linear microstructure relationships (OFI, imbalance, micro-alpha) but cannot model non-linear regime interactions without feature crosses or the MLP backend.

## ADR-005: DuckDB Embedded Analytical Store & WebSocket UI Fallback
- **Decision:** Store L2 ticks, features, and signals in DuckDB rather than a standalone RDBMS; serve live UI updates over FastAPI WebSockets with an automatic client-side simulation fallback.
- **Rationale:** DuckDB provides columnar aggregation speed in-process with zero daemon management. The UI fallback ensures the React/TS workbench degrades cleanly if the backend WebSocket drops.
