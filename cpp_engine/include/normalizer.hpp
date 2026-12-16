#pragma once

#include "types.hpp"

#include <charconv>
#include <optional>
#include <string_view>

namespace jpmc::trading {

// Zero-allocation wire-frame market data normalizer.
// Wire format (pipe-delimited ITCH-inspired):
//   SEQ|TYPE|ORDER_ID|SIDE|PRICE_TICKS|QTY|EXCHANGE_TS_NS
//   e.g. "1001|A|50001|B|10025|500|1700000000123456"
class MarketDataNormalizer {
public:
    std::optional<MarketDataMsg> parse(std::string_view wire_frame) noexcept {
        MarketDataMsg msg{};

        size_t pos = 0;
        auto next_field = [&](std::string_view& out) -> bool {
            if (pos > wire_frame.size()) return false;
            const size_t sep = wire_frame.find('|', pos);
            if (sep == std::string_view::npos) {
                out = wire_frame.substr(pos);
                pos = wire_frame.size() + 1;
            } else {
                out = wire_frame.substr(pos, sep - pos);
                pos = sep + 1;
            }
            return !out.empty();
        };

        std::string_view f_seq, f_type, f_oid, f_side, f_px, f_qty, f_ts;
        if (!next_field(f_seq) || !next_field(f_type) || !next_field(f_oid) ||
            !next_field(f_side) || !next_field(f_px) || !next_field(f_qty) ||
            !next_field(f_ts)) {
            return std::nullopt;
        }

        if (!parse_u64(f_seq, msg.seq_num) ||
            !parse_u64(f_oid, msg.order_id) ||
            !parse_i64(f_px, msg.price) ||
            !parse_i64(f_qty, msg.qty) ||
            !parse_u64(f_ts, msg.exchange_ts_ns)) {
            return std::nullopt;
        }

        switch (f_type[0]) {
            case 'A': msg.type = FeedMsgType::Add; break;
            case 'X': msg.type = FeedMsgType::Cancel; break;
            case 'T': msg.type = FeedMsgType::Trade; break;
            default: return std::nullopt;
        }

        if (f_side[0] == 'B') {
            msg.side = Side::Buy;
        } else if (f_side[0] == 'S') {
            msg.side = Side::Sell;
        } else {
            return std::nullopt;
        }

        if (expected_seq_ != 0 && msg.seq_num != expected_seq_) {
            msg.seq_gap_detected = true;
            ++gap_count_;
        }
        expected_seq_ = msg.seq_num + 1;
        ++parsed_count_;
        return msg;
    }

    [[nodiscard]] uint64_t parsed_count() const noexcept { return parsed_count_; }
    [[nodiscard]] uint64_t gap_count() const noexcept { return gap_count_; }

private:
    uint64_t expected_seq_{0};
    uint64_t parsed_count_{0};
    uint64_t gap_count_{0};

    static bool parse_u64(std::string_view sv, uint64_t& out) noexcept {
        auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), out);
        return ec == std::errc{} && ptr == sv.data() + sv.size();
    }

    static bool parse_i64(std::string_view sv, int64_t& out) noexcept {
        auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), out);
        return ec == std::errc{} && ptr == sv.data() + sv.size();
    }
};

} // namespace jpmc::trading
