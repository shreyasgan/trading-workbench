#pragma once

#include "types.hpp"

#include <cmath>
#include <cstdlib>

namespace jpmc::trading {

class PreTradeRiskEngine {
public:
    explicit PreTradeRiskEngine(RiskLimits limits = {}) : limits_(limits) {}

    [[nodiscard]] RiskCheckResult check_order(const Order& order, double reference_mid_price) const noexcept {
        if (kill_switch_) {
            return {false, RiskRejectReason::KillSwitchActive, "Kill switch active"};
        }
        if (order.qty <= 0 || order.price <= 0) {
            return {false, RiskRejectReason::InvalidQuantity, "Quantity and price must be positive"};
        }
        if (order.qty > limits_.max_order_qty) {
            return {false, RiskRejectReason::MaxOrderSizeExceeded, "Order quantity exceeds max order size"};
        }

        const int64_t notional = order.qty * order.price;
        if (notional > limits_.max_order_notional_ticks) {
            return {false, RiskRejectReason::MaxNotionalExceeded, "Order notional exceeds limit"};
        }

        const Qty signed_qty = (order.side == Side::Buy) ? order.qty : -order.qty;
        const Qty projected_pos = net_position_ + signed_qty;
        if (std::abs(projected_pos) > limits_.max_net_position) {
            return {false, RiskRejectReason::PositionLimitExceeded, "Projected net position exceeds limit"};
        }

        if (reference_mid_price > 0.0) {
            const double deviation_bps =
                (std::abs(static_cast<double>(order.price) - reference_mid_price) / reference_mid_price) * 10'000.0;
            if (deviation_bps > limits_.fat_finger_collar_bps) {
                return {false, RiskRejectReason::FatFingerPriceCollar, "Order price breaches fat-finger collar"};
            }
        }

        return {true, RiskRejectReason::None, "OK"};
    }

    void on_fill(Side side, Qty qty) noexcept {
        net_position_ += (side == Side::Buy) ? qty : -qty;
    }

    void set_kill_switch(bool active) noexcept { kill_switch_ = active; }
    [[nodiscard]] bool kill_switch() const noexcept { return kill_switch_; }
    [[nodiscard]] Qty net_position() const noexcept { return net_position_; }
    [[nodiscard]] const RiskLimits& limits() const noexcept { return limits_; }

private:
    RiskLimits limits_;
    Qty net_position_{0};
    bool kill_switch_{false};
};

} // namespace jpmc::trading
