#include "normalizer.hpp"
#include "order_book.hpp"
#include "risk_engine.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
#include <vector>

using namespace jpmc::trading;

struct LatencyStats {
    double p50_ns{0};
    double p95_ns{0};
    double p99_ns{0};
    double p999_ns{0};
    double max_ns{0};
    double throughput_ops_sec{0};
};

LatencyStats compute_stats(std::vector<int64_t>& samples_ns, double total_sec) {
    std::sort(samples_ns.begin(), samples_ns.end());
    const size_t n = samples_ns.size();
    auto pct = [&](double p) -> double {
        size_t idx = static_cast<size_t>(p * static_cast<double>(n - 1));
        return static_cast<double>(samples_ns[idx]);
    };
    return LatencyStats{
        pct(0.50),
        pct(0.95),
        pct(0.99),
        pct(0.999),
        static_cast<double>(samples_ns.back()),
        static_cast<double>(n) / total_sec
    };
}

void print_stats(const std::string& label, const LatencyStats& s) {
    std::cout << std::left << std::setw(32) << label
              << " | p50: " << std::setw(7) << std::fixed << std::setprecision(0) << s.p50_ns << " ns"
              << " | p99: " << std::setw(7) << s.p99_ns << " ns"
              << " | p99.9: " << std::setw(7) << s.p999_ns << " ns"
              << " | throughput: " << std::setw(10) << std::setprecision(0) << s.throughput_ops_sec << " ops/s\n";
}

int main() {
    constexpr size_t N = 100'000;
    std::mt19937_64 rng(42);
    std::uniform_int_distribution<Price> px_dist(9980, 10020);
    std::uniform_int_distribution<Qty> qty_dist(10, 500);

    // 1. Market Data Normalizer benchmark
    {
        MarketDataNormalizer norm;
        std::vector<std::string> frames;
        frames.reserve(N);
        for (size_t i = 0; i < N; ++i) {
            frames.push_back(std::to_string(i + 1) + "|A|" + std::to_string(100000 + i) + "|B|10005|250|1700000000000000");
        }
        std::vector<int64_t> latencies;
        latencies.reserve(N);

        auto t_start = std::chrono::steady_clock::now();
        uint64_t sink = 0;
        for (size_t i = 0; i < N; ++i) {
            auto t0 = std::chrono::steady_clock::now();
            auto msg = norm.parse(frames[i]);
            auto t1 = std::chrono::steady_clock::now();
            if (msg) sink += msg->price;
            latencies.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        }
        auto t_end = std::chrono::steady_clock::now();
        double total_sec = std::chrono::duration<double>(t_end - t_start).count();
        (void)sink;
        print_stats("MarketDataNormalizer::parse", compute_stats(latencies, total_sec));
    }

    // 2. Pre-Trade Risk Engine benchmark
    {
        PreTradeRiskEngine risk;
        std::vector<int64_t> latencies;
        latencies.reserve(N);
        auto t_start = std::chrono::steady_clock::now();
        uint64_t approved_count = 0;
        for (size_t i = 0; i < N; ++i) {
            Order o{i + 1, (i & 1) ? Side::Buy : Side::Sell, OrderType::Limit, px_dist(rng), qty_dist(rng), 0, i};
            auto t0 = std::chrono::steady_clock::now();
            auto res = risk.check_order(o, 10000.0);
            auto t1 = std::chrono::steady_clock::now();
            if (res.approved) ++approved_count;
            latencies.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        }
        auto t_end = std::chrono::steady_clock::now();
        double total_sec = std::chrono::duration<double>(t_end - t_start).count();
        (void)approved_count;
        print_stats("PreTradeRiskEngine::check_order", compute_stats(latencies, total_sec));
    }

    // 3. LimitOrderBook add/match benchmark
    {
        LimitOrderBook book;
        // Seed initial depth
        for (size_t i = 0; i < 1000; ++i) {
            book.add_order(Order{i + 1, Side::Buy, OrderType::Limit, 9980 + static_cast<Price>(i % 20), 100, 0, i});
            book.add_order(Order{i + 2001, Side::Sell, OrderType::Limit, 10001 + static_cast<Price>(i % 20), 100, 0, i});
        }

        std::vector<int64_t> latencies;
        latencies.reserve(N);
        auto t_start = std::chrono::steady_clock::now();
        size_t total_trades = 0;
        for (size_t i = 0; i < N; ++i) {
            Side side = (i & 1) ? Side::Buy : Side::Sell;
            Order o{10000 + i, side, OrderType::Limit, px_dist(rng), qty_dist(rng), 0, i};
            auto t0 = std::chrono::steady_clock::now();
            auto trades = book.add_order(o);
            auto t1 = std::chrono::steady_clock::now();
            total_trades += trades.size();
            latencies.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        }
        auto t_end = std::chrono::steady_clock::now();
        double total_sec = std::chrono::duration<double>(t_end - t_start).count();
        print_stats("LimitOrderBook::add_order", compute_stats(latencies, total_sec));
        std::cout << "Total matched trades during 100k order benchmark: " << total_trades << "\n";
    }

    return 0;
}
