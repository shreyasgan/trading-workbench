#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace jpmc::trading {

using OrderId = uint64_t;
using Price = int64_t;   // Fixed-point ticks (e.g., 1 tick = $0.01 -> $100.25 = 10025)
using Qty = int64_t;
using TimestampNs = uint64_t;

enum class Side : uint8_t {
    Buy = 0,
    Sell = 1
};

enum class OrderType : uint8_t {
    Limit = 0,
    IOC = 1
};

struct Order {
    OrderId id{0};
    Side side{Side::Buy};
    OrderType type{OrderType::Limit};
    Price price{0};
    Qty qty{0};
    Qty filled_qty{0};
    TimestampNs timestamp_ns{0};

    [[nodiscard]] Qty remaining() const noexcept { return qty - filled_qty; }
};

struct Trade {
    OrderId maker_order_id{0};
    OrderId taker_order_id{0};
    Side taker_side{Side::Buy};
    Price price{0};
    Qty qty{0};
    TimestampNs timestamp_ns{0};
};

struct PriceLevelSnapshot {
    Price price{0};
    Qty total_qty{0};
    uint32_t order_count{0};
};

struct L2Snapshot {
    std::vector<PriceLevelSnapshot> bids;
    std::vector<PriceLevelSnapshot> asks;
    Price best_bid{0};
    Price best_ask{0};
    double mid_price{0.0};
    double spread_bps{0.0};
};

enum class RiskRejectReason : uint8_t {
    None = 0,
    KillSwitchActive,
    InvalidQuantity,
    MaxOrderSizeExceeded,
    MaxNotionalExceeded,
    PositionLimitExceeded,
    FatFingerPriceCollar
};

struct RiskCheckResult {
    bool approved{true};
    RiskRejectReason reason{RiskRejectReason::None};
    const char* message{"OK"};
};

struct RiskLimits {
    Qty max_order_qty{10'000};
    int64_t max_order_notional_ticks{100'000'000}; // e.g., $1,000,000 in cents
    Qty max_net_position{50'000};
    double fat_finger_collar_bps{250.0};           // 2.50% collar around reference mid
};

enum class FeedMsgType : uint8_t {
    Add = 'A',
    Cancel = 'X',
    Trade = 'T',
    Unknown = 0
};

struct MarketDataMsg {
    uint64_t seq_num{0};
    FeedMsgType type{FeedMsgType::Unknown};
    OrderId order_id{0};
    Side side{Side::Buy};
    Price price{0};
    Qty qty{0};
    TimestampNs exchange_ts_ns{0};
    bool seq_gap_detected{false};
};

} // namespace jpmc::trading
