from __future__ import annotations

import asyncio
import json
import math
import random
import time
from typing import Any

from fastapi import FastAPI, WebSocket, WebSocketDisconnect
from fastapi.middleware.cors import CORSMiddleware
from pydantic import BaseModel

app = FastAPI(title="JPMC Electronic Trading & Alpha Execution Gateway")
app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_methods=["*"],
    allow_headers=["*"],
)


class RfqRequest(BaseModel):
    symbol: str = "JPM-US"
    side: str = "BUY"
    qty: int = 1000


class DeskState:
    def __init__(self) -> None:
        self.mid = 214.50
        self.position = 2500
        self.realized_pnl = 18_420.50
        self.unrealized_pnl = 3_150.00
        self.avg_slippage_bps = 0.42
        self.tick_count = 0

    def step(self) -> dict[str, Any]:
        self.tick_count += 1
        drift = random.gauss(0.0, 0.04)
        self.mid = round(max(10.0, self.mid + drift), 2)
        imbalance = max(-1.0, min(1.0, random.gauss(0.08, 0.35)))
        alpha_bps = round(imbalance * 3.4 + random.gauss(0, 0.4), 2)

        bids = [
            {"price": round(self.mid - 0.01 * (i + 1), 2), "qty": random.randint(200, 4500), "orders": random.randint(2, 18)}
            for i in range(8)
        ]
        asks = [
            {"price": round(self.mid + 0.01 * (i + 1), 2), "qty": random.randint(200, 4500), "orders": random.randint(2, 18)}
            for i in range(8)
        ]

        self.unrealized_pnl = round(self.unrealized_pnl + drift * self.position * 0.1, 2)
        anomaly = None
        if abs(imbalance) > 0.78 or self.tick_count % 25 == 0:
            anomaly = {
                "severity": "HIGH" if abs(imbalance) > 0.85 else "WARN",
                "title": "Microstructure Liquidity Sweep Detected",
                "detail": f"L2 book imbalance {imbalance:+.2f} with alpha signal {alpha_bps:+.2f} bps — widening RFQ quote collar.",
                "timestamp": time.strftime("%H:%M:%S"),
            }

        return {
            "symbol": "JPM-US",
            "timestamp": time.strftime("%H:%M:%S"),
            "mid": self.mid,
            "spread_bps": round(((asks[0]["price"] - bids[0]["price"]) / self.mid) * 10_000, 2),
            "imbalance": round(imbalance, 3),
            "alpha_bps": alpha_bps,
            "bids": bids,
            "asks": asks,
            "telemetry": {
                "position": self.position,
                "realized_pnl": self.realized_pnl,
                "unrealized_pnl": self.unrealized_pnl,
                "total_pnl": round(self.realized_pnl + self.unrealized_pnl, 2),
                "avg_slippage_bps": self.avg_slippage_bps,
                "p99_latency_ns": random.randint(580, 740),
                "risk_utilization_pct": round(min(100.0, abs(self.position) / 50_000 * 100.0), 1),
            },
            "anomaly": anomaly,
        }


state = DeskState()


@app.get("/health")
def health() -> dict[str, str]:
    return {"status": "ok"}


@app.post("/api/rfq/execute")
def execute_rfq(req: RfqRequest) -> dict[str, Any]:
    skew = 0.01 * math.ceil(req.qty / 2000)
    fill_px = round(state.mid + (skew if req.side.upper() == "BUY" else -skew), 2)
    signed = req.qty if req.side.upper() == "BUY" else -req.qty
    state.position += signed
    state.realized_pnl = round(state.realized_pnl + random.uniform(-120, 420), 2)
    return {
        "status": "FILLED",
        "symbol": req.symbol,
        "side": req.side.upper(),
        "qty": req.qty,
        "fill_price": fill_px,
        "risk_check": "PASS (27ns)",
        "new_position": state.position,
    }


@app.websocket("/ws/market")
async def ws_market(websocket: WebSocket) -> None:
    await websocket.accept()
    try:
        while True:
            await websocket.send_text(json.dumps(state.step()))
            await asyncio.sleep(0.5)
    except WebSocketDisconnect:
        return
