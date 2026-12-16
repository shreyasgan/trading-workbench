#include "normalizer.hpp"
#include "order_book.hpp"
#include "risk_engine.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>

#define REQUIRE(cond)                                                                      \
    do {                                                                                   \
        if (!(cond)) {                                                                     \
            std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " (" #cond ")\n";     \
            std::exit(1);                                                                  \
        }                                                                                  \
    } while (0)

using namespace jpmc::trading;

void test_order_book_matching_and_priority() {
    LimitOrderBook book;

    // Resting asks
    auto t1 = book.add_order(Order{1, Side::Sell, OrderType::Limit, 10010, 100, 0, 1});
    auto t2 = book.add_order(Order{2, Side::Sell, OrderType::Limit, 10010, 150, 0, 2});
    auto t3 = book.add_order(Order{3, Side::Sell, OrderType::Limit, 10020, 200, 0, 3});
    REQUIRE(t1.empty() && t2.empty() && t3.empty());
    REQUIRE(book.best_ask().value() == 10010);

    // Incoming aggressive buy sweeps 10010 (100 + 150) and 50 of 10020
    auto trades = book.add_order(Order{4, Side::Buy, OrderType::Limit, 10020, 300, 0, 4});
    REQUIRE(trades.size() == 3);
    REQUIRE(trades[0].maker_order_id == 1 && trades[0].qty == 100 && trades[0].price == 10010);
    REQUIRE(trades[1].maker_order_id == 2 && trades[1].qty == 150 && trades[1].price == 10010);
    REQUIRE(trades[2].maker_order_id == 3 && trades[2].qty == 50 && trades[2].price == 10020);
    REQUIRE(book.best_ask().value() == 10020);
    REQUIRE(book.active_order_count() == 1);

    // Cancel remaining resting order
    REQUIRE(book.cancel_order(3));
    REQUIRE(!book.cancel_order(3));
    REQUIRE(!book.best_ask().has_value());
    REQUIRE(book.active_order_count() == 0);
}

void test_order_book_snapshot() {
    LimitOrderBook book;
    book.add_order(Order{10, Side::Buy, OrderType::Limit, 9995, 200, 0, 1});
    book.add_order(Order{11, Side::Buy, OrderType::Limit, 9990, 300, 0, 2});
    book.add_order(Order{12, Side::Sell, OrderType::Limit, 10005, 150, 0, 3});
    book.add_order(Order{13, Side::Sell, OrderType::Limit, 10010, 400, 0, 4});

    auto snap = book.snapshot(5);
    REQUIRE(snap.best_bid == 9995);
    REQUIRE(snap.best_ask == 10005);
    REQUIRE(std::abs(snap.mid_price - 10000.0) < 1e-9);
    REQUIRE(std::abs(snap.spread_bps - 10.0) < 1e-6);
    REQUIRE(snap.bids.size() == 2 && snap.asks.size() == 2);
}

void test_market_data_normalizer() {
    MarketDataNormalizer norm;

    auto m1 = norm.parse("1001|A|50001|B|10025|500|1700000000123456");
    REQUIRE(m1.has_value());
    REQUIRE(m1->seq_num == 1001);
    REQUIRE(m1->type == FeedMsgType::Add);
    REQUIRE(m1->order_id == 50001);
    REQUIRE(m1->side == Side::Buy);
    REQUIRE(m1->price == 10025);
    REQUIRE(m1->qty == 500);
    REQUIRE(!m1->seq_gap_detected);

    // Sequence gap (1002 skipped)
    auto m2 = norm.parse("1003|X|50001|B|10025|0|1700000000123999");
    REQUIRE(m2.has_value());
    REQUIRE(m2->type == FeedMsgType::Cancel);
    REQUIRE(m2->seq_gap_detected);
    REQUIRE(norm.gap_count() == 1);

    // Malformed frame
    auto bad = norm.parse("bad|frame");
    REQUIRE(!bad.has_value());
}

void test_pre_trade_risk_engine() {
    RiskLimits limits;
    limits.max_order_qty = 1000;
    limits.max_order_notional_ticks = 5'000'000; // $50,000
    limits.max_net_position = 1500;
    limits.fat_finger_collar_bps = 100.0; // 1.00%

    PreTradeRiskEngine risk(limits);
    const double ref_mid = 10000.0; // $100.00

    // Valid order
    auto ok = risk.check_order(Order{1, Side::Buy, OrderType::Limit, 10050, 400, 0, 1}, ref_mid);
    REQUIRE(ok.approved);

    // Max order size exceeded
    auto r_size = risk.check_order(Order{2, Side::Buy, OrderType::Limit, 10000, 1001, 0, 2}, ref_mid);
    REQUIRE(!r_size.approved && r_size.reason == RiskRejectReason::MaxOrderSizeExceeded);

    // Max notional exceeded (600 * 10000 = 6,000,000 > 5,000,000)
    auto r_notional = risk.check_order(Order{3, Side::Buy, OrderType::Limit, 10000, 600, 0, 3}, ref_mid);
    REQUIRE(!r_notional.approved && r_notional.reason == RiskRejectReason::MaxNotionalExceeded);

    // Fat-finger price collar (10200 is +200 bps > 100 bps)
    auto r_collar = risk.check_order(Order{4, Side::Buy, OrderType::Limit, 10200, 100, 0, 4}, ref_mid);
    REQUIRE(!r_collar.approved && r_collar.reason == RiskRejectReason::FatFingerPriceCollar);

    // Position limit exceeded after fills
    risk.on_fill(Side::Buy, 1200);
    auto r_pos = risk.check_order(Order{5, Side::Buy, OrderType::Limit, 10000, 400, 0, 5}, ref_mid);
    REQUIRE(!r_pos.approved && r_pos.reason == RiskRejectReason::PositionLimitExceeded);

    // Reducing order should still pass
    auto r_reduce = risk.check_order(Order{6, Side::Sell, OrderType::Limit, 10000, 400, 0, 6}, ref_mid);
    REQUIRE(r_reduce.approved);

    // Kill switch
    risk.set_kill_switch(true);
    auto r_kill = risk.check_order(Order{7, Side::Sell, OrderType::Limit, 10000, 10, 0, 7}, ref_mid);
    REQUIRE(!r_kill.approved && r_kill.reason == RiskRejectReason::KillSwitchActive);
}

int main() {
    test_order_book_matching_and_priority();
    test_order_book_snapshot();
    test_market_data_normalizer();
    test_pre_trade_risk_engine();
    std::cout << "[PASS] All C++20 LOB Engine, Normalizer, and Pre-Trade Risk unit tests passed (4/4 suites).\n";
    return 0;
}
