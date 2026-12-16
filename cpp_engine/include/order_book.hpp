#pragma once

#include "types.hpp"

#include <algorithm>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <unordered_map>
#include <vector>

namespace jpmc::trading {

class LimitOrderBook {
public:
    LimitOrderBook() {
        order_index_.reserve(65536);
    }

    // Add and match an incoming order. Returns executed trades.
    std::vector<Trade> add_order(Order incoming) {
        std::vector<Trade> trades;
        if (incoming.qty <= 0 || incoming.price <= 0) {
            return trades;
        }

        if (incoming.side == Side::Buy) {
            match_against_asks(incoming, trades);
            if (incoming.remaining() > 0 && incoming.type == OrderType::Limit) {
                insert_resting(incoming);
            }
        } else {
            match_against_bids(incoming, trades);
            if (incoming.remaining() > 0 && incoming.type == OrderType::Limit) {
                insert_resting(incoming);
            }
        }
        return trades;
    }

    bool cancel_order(OrderId id) {
        auto idx_it = order_index_.find(id);
        if (idx_it == order_index_.end()) {
            return false;
        }

        const Side side = idx_it->second.side;
        const Price price = idx_it->second.price;
        order_index_.erase(idx_it);

        if (side == Side::Buy) {
            auto lvl_it = bids_.find(price);
            if (lvl_it != bids_.end()) {
                remove_from_level(lvl_it->second, id);
                if (lvl_it->second.orders.empty()) {
                    bids_.erase(lvl_it);
                }
            }
        } else {
            auto lvl_it = asks_.find(price);
            if (lvl_it != asks_.end()) {
                remove_from_level(lvl_it->second, id);
                if (lvl_it->second.orders.empty()) {
                    asks_.erase(lvl_it);
                }
            }
        }
        return true;
    }

    [[nodiscard]] std::optional<Price> best_bid() const noexcept {
        if (bids_.empty()) return std::nullopt;
        return bids_.begin()->first;
    }

    [[nodiscard]] std::optional<Price> best_ask() const noexcept {
        if (asks_.empty()) return std::nullopt;
        return asks_.begin()->first;
    }

    [[nodiscard]] std::optional<double> mid_price() const noexcept {
        if (bids_.empty() || asks_.empty()) return std::nullopt;
        return 0.5 * (static_cast<double>(bids_.begin()->first) + static_cast<double>(asks_.begin()->first));
    }

    [[nodiscard]] size_t active_order_count() const noexcept {
        return order_index_.size();
    }

    [[nodiscard]] L2Snapshot snapshot(size_t depth = 5) const {
        L2Snapshot snap;
        snap.bids.reserve(depth);
        snap.asks.reserve(depth);

        size_t count = 0;
        for (const auto& [price, level] : bids_) {
            if (count++ >= depth) break;
            snap.bids.push_back({price, level.total_qty, static_cast<uint32_t>(level.orders.size())});
        }

        count = 0;
        for (const auto& [price, level] : asks_) {
            if (count++ >= depth) break;
            snap.asks.push_back({price, level.total_qty, static_cast<uint32_t>(level.orders.size())});
        }

        if (!snap.bids.empty()) snap.best_bid = snap.bids.front().price;
        if (!snap.asks.empty()) snap.best_ask = snap.asks.front().price;
        if (snap.best_bid > 0 && snap.best_ask > 0) {
            snap.mid_price = 0.5 * (static_cast<double>(snap.best_bid) + static_cast<double>(snap.best_ask));
            snap.spread_bps = (static_cast<double>(snap.best_ask - snap.best_bid) / snap.mid_price) * 10'000.0;
        }
        return snap;
    }

private:
    struct PriceLevel {
        Qty total_qty{0};
        std::deque<Order> orders;
    };

    struct OrderLocation {
        Side side{Side::Buy};
        Price price{0};
    };

    std::map<Price, PriceLevel, std::greater<Price>> bids_;
    std::map<Price, PriceLevel, std::less<Price>> asks_;
    std::unordered_map<OrderId, OrderLocation> order_index_;

    void insert_resting(const Order& order) {
        if (order.side == Side::Buy) {
            auto& level = bids_[order.price];
            level.total_qty += order.remaining();
            level.orders.push_back(order);
        } else {
            auto& level = asks_[order.price];
            level.total_qty += order.remaining();
            level.orders.push_back(order);
        }
        order_index_[order.id] = {order.side, order.price};
    }

    void match_against_asks(Order& taker, std::vector<Trade>& trades) {
        while (taker.remaining() > 0 && !asks_.empty()) {
            auto best_it = asks_.begin();
            if (best_it->first > taker.price) {
                break;
            }
            auto& level = best_it->second;
            while (taker.remaining() > 0 && !level.orders.empty()) {
                auto& maker = level.orders.front();
                const Qty fill_qty = std::min(taker.remaining(), maker.remaining());
                taker.filled_qty += fill_qty;
                maker.filled_qty += fill_qty;
                level.total_qty -= fill_qty;

                trades.push_back(Trade{
                    maker.id,
                    taker.id,
                    taker.side,
                    maker.price,
                    fill_qty,
                    taker.timestamp_ns
                });

                if (maker.remaining() == 0) {
                    order_index_.erase(maker.id);
                    level.orders.pop_front();
                }
            }
            if (level.orders.empty()) {
                asks_.erase(best_it);
            }
        }
    }

    void match_against_bids(Order& taker, std::vector<Trade>& trades) {
        while (taker.remaining() > 0 && !bids_.empty()) {
            auto best_it = bids_.begin();
            if (best_it->first < taker.price) {
                break;
            }
            auto& level = best_it->second;
            while (taker.remaining() > 0 && !level.orders.empty()) {
                auto& maker = level.orders.front();
                const Qty fill_qty = std::min(taker.remaining(), maker.remaining());
                taker.filled_qty += fill_qty;
                maker.filled_qty += fill_qty;
                level.total_qty -= fill_qty;

                trades.push_back(Trade{
                    maker.id,
                    taker.id,
                    taker.side,
                    maker.price,
                    fill_qty,
                    taker.timestamp_ns
                });

                if (maker.remaining() == 0) {
                    order_index_.erase(maker.id);
                    level.orders.pop_front();
                }
            }
            if (level.orders.empty()) {
                bids_.erase(best_it);
            }
        }
    }

    static void remove_from_level(PriceLevel& level, OrderId id) {
        for (auto it = level.orders.begin(); it != level.orders.end(); ++it) {
            if (it->id == id) {
                level.total_qty -= it->remaining();
                level.orders.erase(it);
                return;
            }
        }
    }
};

} // namespace jpmc::trading
