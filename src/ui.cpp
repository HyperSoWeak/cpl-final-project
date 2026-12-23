#include "ui.hpp"

#include "buyer.hpp"
#include "driver.hpp"
#include "seller.hpp"
#include "storage.hpp"
#include "text.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace cpl::food {

namespace {

using text::parseInt;
using text::stripCr;
using text::toLowerAscii;
using text::trim;

// ============================================================================
// ANSI TrueColor Theme (Christmas Winter Snowfall 24-bit palette)
// ============================================================================
namespace ansi {
constexpr const char* kClear        = "\x1b[2J\x1b[H";
constexpr const char* kReset        = "\x1b[0m";
constexpr const char* kBold         = "\x1b[1m";
constexpr const char* kBorder       = "\x1b[38;2;115;145;168m";
constexpr const char* kBorderAccent = "\x1b[38;2;220;76;92m";
constexpr const char* kBorderCart   = "\x1b[38;2;74;190;120m";
constexpr const char* kBorderAmber  = "\x1b[38;2;242;196;94m";
constexpr const char* kMuted        = "\x1b[38;2;145;165;180m";
constexpr const char* kText         = "\x1b[38;2;238;244;252m";
constexpr const char* kAccent       = "\x1b[38;2;130;205;255m";
constexpr const char* kPrice        = "\x1b[38;2;250;204;90m";
constexpr const char* kGreen        = "\x1b[38;2;104;214;142m";
constexpr const char* kRed          = "\x1b[38;2;240;100;112m";
constexpr const char* kSnowBright   = "\x1b[38;2;240;248;255m";
constexpr const char* kSnowIce      = "\x1b[38;2;165;216;255m";
constexpr const char* kSnowDim      = "\x1b[38;2;115;148;178m";
constexpr const char* kXmasRed      = "\x1b[38;2;239;68;68m";
constexpr const char* kXmasGreen    = "\x1b[38;2;74;222;128m";
constexpr const char* kXmasGold     = "\x1b[38;2;250;204;21m";
constexpr const char* kBannerBg     = "\x1b[48;2;20;48;42m\x1b[38;2;248;250;252m";
constexpr const char* kBadgeBlue    = "\x1b[48;2;185;28;28m\x1b[38;2;255;255;255m";
constexpr const char* kBadgeGreen   = "\x1b[48;2;21;128;61m\x1b[38;2;255;255;255m";
constexpr const char* kBadgeAmber   = "\x1b[48;2;180;110;15m\x1b[38;2;255;255;255m";
constexpr const char* kBadgeRed     = "\x1b[48;2;153;27;27m\x1b[38;2;255;255;255m";
constexpr const char* kKeycap       = "\x1b[48;2;30;58;52m\x1b[38;2;240;248;255m";
} // namespace ansi

// Christmas Snowfall animation state (advances each screen redraw; 100% pure ANSI).
enum class SnowMode {
    Gentle,
    Blizzard,
    Off
};

std::atomic<SnowMode>& currentSnowModeAtomic() {
    static std::atomic<SnowMode> mode{SnowMode::Gentle};
    return mode;
}

SnowMode currentSnowMode() {
    return currentSnowModeAtomic().load(std::memory_order_relaxed);
}

void setSnowMode(SnowMode mode) {
    currentSnowModeAtomic().store(mode, std::memory_order_relaxed);
}

std::atomic<int>& snowTickAtomic() {
    static std::atomic<int> tick{0};
    return tick;
}

int snowTick() {
    return snowTickAtomic().load(std::memory_order_relaxed);
}

int advanceSnowTick() {
    return snowTickAtomic().fetch_add(1, std::memory_order_relaxed) + 1;
}

std::mutex& consoleMutex() {
    static std::mutex mtx;
    return mtx;
}

const char* snowModeLabel(SnowMode mode) {
    switch (mode) {
        case SnowMode::Gentle:   return "飄雪";
        case SnowMode::Blizzard: return "暴風雪";
        case SnowMode::Off:      return "關閉";
    }
    return "飄雪";
}

// Deterministic hash for natural-looking drifting snowfall without mutable RNG state.
std::uint32_t snowHash(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

// Renders strictly 1-cell ASCII snow glyphs so every terminal wraps identically.
std::string renderSnowSkyRow(int row, int width, int tick, SnowMode mode) {
    if (width <= 0) {
        return "";
    }
    if (mode == SnowMode::Off) {
        return std::string(static_cast<std::size_t>(width), ' ');
    }
    const std::uint32_t threshold = (mode == SnowMode::Blizzard) ? 24u : 11u; // out of 100
    static constexpr char kFlakes[] = {'*', '.', '+', '\'', '`', 'o'};
    static constexpr const char* kColors[] = {ansi::kSnowBright, ansi::kSnowIce, ansi::kSnowDim};

    std::ostringstream out;
    const int drift = ((tick + row) % 4 < 2) ? 1 : -1;
    for (int c = 0; c < width; ++c) {
        // Shift coordinate upward with tick so flakes visually fall downward each frame.
        const std::uint32_t sx = static_cast<std::uint32_t>((c - tick - drift + 1000) % 1000);
        const std::uint32_t sy = static_cast<std::uint32_t>((row - tick + 1000) % 1000);
        const std::uint32_t h = snowHash(sx * 73856093u ^ sy * 19349663u);
        if ((h % 100u) < threshold) {
            const char flake = kFlakes[(h >> 8) % 6u];
            const char* color = kColors[(h >> 12) % 3u];
            out << color << flake << ansi::kReset;
        } else {
            out << ' ';
        }
    }
    return out.str();
}

std::string renderSnowSky(int rows, int width) {
    const SnowMode mode = currentSnowMode();
    const int tick = snowTick();
    std::ostringstream out;
    for (int r = 0; r < rows; ++r) {
        out << renderSnowSkyRow(r, width, tick, mode) << '\n';
    }
    return out.str();
}

// Strictly single-width ASCII bulbs so column count is always exact.
std::string renderChristmasLightsRow(int width, int tick) {
    static constexpr const char* kLightColors[] = {
        ansi::kXmasRed, ansi::kXmasGold, ansi::kXmasGreen, ansi::kSnowIce
    };
    static constexpr char kBulbs[] = {'o', '*', '+', 'o'};

    std::ostringstream out;
    for (int c = 0; c < width; ++c) {
        if (c % 5 == 2) {
            const std::size_t idx = static_cast<std::size_t>((c / 5 + tick) % 4);
            out << kLightColors[idx] << kBulbs[idx] << ansi::kReset;
        } else {
            out << ansi::kBorder << "-" << ansi::kReset;
        }
    }
    return out.str();
}

std::string renderChristmasLights(int width) {
    return renderChristmasLightsRow(width, snowTick()) + '\n';
}

std::string renderSnowGround(int width) {
    const SnowMode mode = currentSnowMode();
    const int tick = snowTick();
    constexpr int gWidth = 21; // " * Merry Christmas * "
    const int side = std::max(0, (width - gWidth) / 2);
    const int rightSide = std::max(0, width - gWidth - side);

    auto makeSide = [&](int len, int offset) {
        std::ostringstream s;
        static constexpr char kFlakes[] = {'.', '*', ' ', '+', ' ', '.', ' ', '\''};
        for (int i = 0; i < len; ++i) {
            if (mode == SnowMode::Off) {
                s << ansi::kBorder << "-" << ansi::kReset;
            } else {
                const std::size_t idx = static_cast<std::size_t>((i + offset + tick) % 8);
                const char* color = (idx == 1 || idx == 3 || idx == 7) ? ansi::kSnowIce : ansi::kSnowDim;
                s << color << kFlakes[idx] << ansi::kReset;
            }
        }
        return s.str();
    };

    return makeSide(side, 0) +
           std::string(ansi::kXmasGold) + ansi::kBold + " * " + ansi::kXmasRed + "Merry " +
           ansi::kXmasGreen + "Christmas" + ansi::kXmasGold + " * " + ansi::kReset +
           makeSide(rightSide, 4) + "\n";
}

// Pure C++23 background animator that updates only the snow sky (rows 1-2) and
// twinkling lights bar (row 4) while std::getline waits for user input.
// Uses ANSI save/restore cursor so the user's typing line is never disturbed.
class ScopedSnowAnimator {
public:
    explicit ScopedSnowAnimator(int width, bool animateTree = false)
        : width_(width), animateTree_(animateTree) {
        if (currentSnowMode() == SnowMode::Off) {
            return;
        }
        worker_ = std::thread([this] { run(); });
    }

    ~ScopedSnowAnimator() {
        {
            std::lock_guard<std::mutex> lock(stateMtx_);
            stop_ = true;
        }
        cv_.notify_all();
        if (worker_.joinable()) {
            worker_.join();
        }
    }

    ScopedSnowAnimator(const ScopedSnowAnimator&) = delete;
    ScopedSnowAnimator& operator=(const ScopedSnowAnimator&) = delete;

private:
    void run() {
        std::unique_lock<std::mutex> lock(stateMtx_);
        while (!stop_) {
            const SnowMode mode = currentSnowMode();
            const auto interval = (mode == SnowMode::Blizzard)
                                      ? std::chrono::milliseconds(260)
                                      : std::chrono::milliseconds(460);
            if (cv_.wait_for(lock, interval, [this] { return stop_; })) {
                break;
            }
            const SnowMode activeMode = currentSnowMode();
            if (activeMode == SnowMode::Off) {
                continue;
            }
            const int t = advanceSnowTick();
            std::ostringstream patch;
            patch << "\x1b[?25l\x1b[s"
                  << "\x1b[1;1H" << renderSnowSkyRow(0, width_, t, activeMode)
                  << "\x1b[2;1H" << renderSnowSkyRow(1, width_, t, activeMode)
                  << "\x1b[4;1H" << renderChristmasLightsRow(width_, t);
            if (animateTree_) {
                const char* o1 = (t % 2 == 0) ? ansi::kXmasRed : ansi::kXmasGold;
                const char* o2 = (t % 2 == 0) ? ansi::kXmasGold : ansi::kSnowIce;
                const char* star = (t % 2 == 0) ? ansi::kXmasGold : ansi::kSnowBright;
                // Right box starts at col 55 (50+2 + 2 + 1), content starts at col 57.
                patch << "\x1b[15;60H" << star << ansi::kBold << "*" << ansi::kReset
                      << "\x1b[16;59H" << ansi::kXmasGreen << "/" << o1 << "o" << ansi::kXmasGreen << "\\" << ansi::kReset
                      << "\x1b[17;58H" << ansi::kXmasGreen << "/" << o2 << "*" << ansi::kXmasGreen << "+" << o1 << "o" << ansi::kXmasGreen << "\\" << ansi::kReset;
            }
            patch << "\x1b[u\x1b[?25h";
            lock.unlock();
            {
                std::lock_guard<std::mutex> ioLock(consoleMutex());
                std::cout << patch.str() << std::flush;
            }
            lock.lock();
        }
    }

    int width_;
    bool animateTree_;
    std::mutex stateMtx_;
    std::condition_variable cv_;
    bool stop_ = false;
    std::thread worker_;
};

// Layout constants (single source of truth; total width = 50+2 + 2 + 38+2 = 94 cols).
constexpr int kLeftW          = 50;
constexpr int kRightW         = 38;
constexpr int kGap            = 2;
constexpr int kTotalW         = (kLeftW + 2) + kGap + (kRightW + 2);
constexpr int kMinCols        = 80;
constexpr int kMinRows        = 22;
constexpr int kMaxQty         = 99;
constexpr int kMaxFilterWidth = 16;

// Pure C++ standard-library viewport size helper (no OS APIs).
// Reads COLUMNS / LINES environment variables when provided by the shell;
// defaults to the standard full dashboard size otherwise.
struct TerminalSize {
    int cols = kTotalW;
    int rows = 28;
};

int readEnvPositiveInt(const char* name, int fallback) {
    const char* raw = std::getenv(name);
    if (raw == nullptr || *raw == '\0') {
        return fallback;
    }
    int val = 0;
    if (!parseInt(raw, val) || val <= 0) {
        return fallback;
    }
    return val;
}

TerminalSize detectTerminalSize() {
    return TerminalSize{
        readEnvPositiveInt("COLUMNS", kTotalW),
        readEnvPositiveInt("LINES", 28)
    };
}

bool isTerminalTooSmall(const TerminalSize& sz) {
    return sz.cols < kMinCols || sz.rows < kMinRows;
}

// Alternate screen buffer guard (btop-style full-viewport mode, pure ANSI).
class ScopedAltScreen {
public:
    ScopedAltScreen() {
        std::cout << "\x1b[?1049h\x1b[2J\x1b[H" << std::flush;
    }
    ~ScopedAltScreen() {
        std::cout << "\x1b[?1049l" << std::flush;
    }
    ScopedAltScreen(const ScopedAltScreen&) = delete;
    ScopedAltScreen& operator=(const ScopedAltScreen&) = delete;
};

int previewCartDeliveryFee(const Cart& cart) {
    if (cart.empty()) {
        return 0;
    }
    Order snapshot;
    snapshot.totalPrice = cart.totalPrice();
    snapshot.items.reserve(cart.items.size());
    for (const auto& ci : cart.items) {
        snapshot.items.push_back(OrderItem{ci.productId, ci.productName, ci.quantity, ci.unitPrice, ci.note});
    }
    return calculateDeliveryFee(snapshot);
}

enum class StatusKind {
    Ok,
    Info,
    Error
};

// ============================================================================
// String, UTF-8 Display Width, Truncation & Formatting Helpers
// ============================================================================

bool isWideCodepoint(char32_t cp) {
    return (cp >= 0x1100  && cp <= 0x115F)  ||
           (cp >= 0x2E80  && cp <= 0x303E)  ||
           (cp >= 0x3040  && cp <= 0xA4CF)  ||
           (cp >= 0xAC00  && cp <= 0xD7A3)  ||
           (cp >= 0xF900  && cp <= 0xFAFF)  ||
           (cp >= 0xFE10  && cp <= 0xFE19)  ||
           (cp >= 0xFE30  && cp <= 0xFE6F)  ||
           (cp >= 0xFF00  && cp <= 0xFF60)  ||
           (cp >= 0xFFE0  && cp <= 0xFFE6)  ||
           (cp >= 0x1F300 && cp <= 0x1FAFF) ||
           (cp >= 0x20000 && cp <= 0x2FFFD) ||
           (cp >= 0x30000 && cp <= 0x3FFFD);
}

// Decodes one UTF-8 sequence starting at pos. Returns byte length consumed (>= 1).
std::size_t decodeUtf8(const std::string& s, std::size_t pos, char32_t& outCp) {
    const unsigned char c = static_cast<unsigned char>(s[pos]);
    if (c < 0x80) {
        outCp = c;
        return 1;
    }
    if ((c & 0xE0) == 0xC0 && pos + 1 < s.size()) {
        outCp = ((c & 0x1F) << 6) |
                (static_cast<unsigned char>(s[pos + 1]) & 0x3F);
        return 2;
    }
    if ((c & 0xF0) == 0xE0 && pos + 2 < s.size()) {
        outCp = ((c & 0x0F) << 12) |
                ((static_cast<unsigned char>(s[pos + 1]) & 0x3F) << 6) |
                (static_cast<unsigned char>(s[pos + 2]) & 0x3F);
        return 3;
    }
    if ((c & 0xF8) == 0xF0 && pos + 3 < s.size()) {
        outCp = ((c & 0x07) << 18) |
                ((static_cast<unsigned char>(s[pos + 1]) & 0x3F) << 12) |
                ((static_cast<unsigned char>(s[pos + 2]) & 0x3F) << 6) |
                (static_cast<unsigned char>(s[pos + 3]) & 0x3F);
        return 4;
    }
    outCp = 0xFFFD;
    return 1;
}

// Skips ANSI CSI sequence starting at pos if present; returns new index.
std::size_t skipAnsiEscape(const std::string& s, std::size_t pos) {
    if (s[pos] == '\x1b' && pos + 1 < s.size() && s[pos + 1] == '[') {
        std::size_t i = pos + 2;
        while (i < s.size() && (s[i] < '@' || s[i] > '~')) {
            ++i;
        }
        return (i < s.size()) ? i + 1 : s.size();
    }
    return pos;
}

int visibleWidth(const std::string& s) {
    int width = 0;
    for (std::size_t i = 0; i < s.size();) {
        const std::size_t afterEsc = skipAnsiEscape(s, i);
        if (afterEsc != i) {
            i = afterEsc;
            continue;
        }
        char32_t cp = 0;
        const std::size_t step = decodeUtf8(s, i, cp);
        if (cp != 0xFFFD) {
            width += isWideCodepoint(cp) ? 2 : 1;
        }
        i += step;
    }
    return width;
}

// Truncates text safely on UTF-8 boundaries without cutting ANSI CSI escapes.
// Appends "…" (width 1) when truncation occurs and closes active styling if needed.
std::string truncateToWidth(const std::string& s, int maxWidth) {
    if (maxWidth <= 0) {
        return "";
    }
    if (visibleWidth(s) <= maxWidth) {
        return s;
    }
    const int budget = maxWidth - 1;
    std::string out;
    out.reserve(s.size());
    int width = 0;
    bool sawAnsi = false;

    for (std::size_t i = 0; i < s.size();) {
        const std::size_t afterEsc = skipAnsiEscape(s, i);
        if (afterEsc != i) {
            out.append(s, i, afterEsc - i);
            sawAnsi = true;
            i = afterEsc;
            continue;
        }
        char32_t cp = 0;
        const std::size_t step = decodeUtf8(s, i, cp);
        const int cw = (cp == 0xFFFD) ? 0 : (isWideCodepoint(cp) ? 2 : 1);
        if (width + cw > budget) {
            break;
        }
        out.append(s, i, step);
        width += cw;
        i += step;
    }
    out += "…";
    if (sawAnsi) {
        out += ansi::kReset;
    }
    return out;
}

std::string padRight(const std::string& s, int targetWidth) {
    const std::string fit = truncateToWidth(s, targetWidth);
    const int pad = std::max(0, targetWidth - visibleWidth(fit));
    return fit + std::string(static_cast<std::size_t>(pad), ' ');
}

std::string padLeft(const std::string& s, int targetWidth) {
    const std::string fit = truncateToWidth(s, targetWidth);
    const int pad = std::max(0, targetWidth - visibleWidth(fit));
    return std::string(static_cast<std::size_t>(pad), ' ') + fit;
}

std::string repeatStr(const std::string& unit, int count) {
    if (count <= 0) {
        return "";
    }
    std::string out;
    out.reserve(unit.size() * static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        out += unit;
    }
    return out;
}

std::string formatMoney(int amount) {
    const bool neg = amount < 0;
    const long long absVal = neg ? -static_cast<long long>(amount) : static_cast<long long>(amount);
    const std::string digits = std::to_string(absVal);
    std::string formatted;
    formatted.reserve(digits.size() + digits.size() / 3 + 2);
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) {
            formatted += ',';
        }
        formatted += digits[i];
    }
    return neg ? ("-$" + formatted) : ("$" + formatted);
}

std::string formatIndexBracket(int idx) {
    if (idx < 10) {
        return "[ " + std::to_string(idx) + "]";
    }
    return "[" + std::to_string(idx) + "]";
}

std::string formatDietTag(const Product& product) {
    std::string tag;
    if (product.isVegetarian) {
        tag += "素";
    }
    if (product.spicyLevel == 1) {
        tag += "辣";
    } else if (product.spicyLevel >= 2) {
        tag += "辣" + std::to_string(product.spicyLevel);
    }
    return tag;
}

std::string formatDietTagColored(const Product& product) {
    std::string out;
    if (product.isVegetarian) {
        out += std::string(ansi::kGreen) + "素" + ansi::kReset;
    }
    if (product.spicyLevel == 1) {
        out += std::string(ansi::kRed) + "辣" + ansi::kReset;
    } else if (product.spicyLevel >= 2) {
        out += std::string(ansi::kRed) + "辣" + std::to_string(product.spicyLevel) + ansi::kReset;
    }
    if (out.empty()) {
        return std::string(ansi::kMuted) + "·" + ansi::kReset;
    }
    return out;
}

std::string orderStatusLabel(OrderStatus st) {
    switch (st) {
        case OrderStatus::PendingSeller:    return "待確認";
        case OrderStatus::Preparing:        return "備餐中";
        case OrderStatus::WaitingDriver:    return "待取餐";
        case OrderStatus::AcceptedByDriver: return "取餐中";
        case OrderStatus::Delivering:       return "配送中";
        case OrderStatus::Completed:        return "已完成";
        case OrderStatus::Cancelled:        return "已取消";
    }
    return "未知";
}

std::string orderStatusLabelLong(OrderStatus st) {
    switch (st) {
        case OrderStatus::PendingSeller:    return "待店家確認";
        case OrderStatus::Preparing:        return "備餐中";
        case OrderStatus::WaitingDriver:    return "等待外送員";
        case OrderStatus::AcceptedByDriver: return "外送員取餐中";
        case OrderStatus::Delivering:       return "配送中";
        case OrderStatus::Completed:        return "已完成";
        case OrderStatus::Cancelled:        return "已取消";
    }
    return "未知";
}

const char* orderStatusColor(OrderStatus st) {
    switch (st) {
        case OrderStatus::PendingSeller:    return ansi::kPrice;
        case OrderStatus::Preparing:        return ansi::kAccent;
        case OrderStatus::WaitingDriver:    return ansi::kGreen;
        case OrderStatus::AcceptedByDriver: return ansi::kAccent;
        case OrderStatus::Delivering:       return ansi::kAccent;
        case OrderStatus::Completed:        return ansi::kGreen;
        case OrderStatus::Cancelled:        return ansi::kRed;
    }
    return ansi::kMuted;
}

std::string deliveryStatusLabel(DeliveryStatus st) {
    switch (st) {
        case DeliveryStatus::Assigned:   return "已接單";
        case DeliveryStatus::PickedUp:   return "已取餐";
        case DeliveryStatus::Delivering: return "配送中";
        case DeliveryStatus::Delivered:  return "已送達";
        case DeliveryStatus::Cancelled:  return "已取消";
    }
    return "未知";
}

const char* deliveryStatusColor(DeliveryStatus st) {
    switch (st) {
        case DeliveryStatus::Assigned:   return ansi::kPrice;
        case DeliveryStatus::PickedUp:   return ansi::kAccent;
        case DeliveryStatus::Delivering: return ansi::kAccent;
        case DeliveryStatus::Delivered:  return ansi::kGreen;
        case DeliveryStatus::Cancelled:  return ansi::kRed;
    }
    return ansi::kMuted;
}

std::string roleLabel(Role role) {
    switch (role) {
        case Role::Buyer:  return "買家";
        case Role::Seller: return "賣家";
        case Role::Driver: return "外送員";
    }
    return "未知";
}

// ============================================================================
// Box Drawing Primitives (guaranteed exact width = innerWidth + 2)
// ============================================================================

std::string boxTop(const std::string& title, int innerWidth, const char* borderColor) {
    const std::string fitTitle = truncateToWidth(title, std::max(0, innerWidth - 4));
    const std::string label = " " + fitTitle + " ";
    const int rightDashes = std::max(0, innerWidth - 1 - visibleWidth(label));
    return std::string(borderColor) + "╭─" + ansi::kReset + label +
           borderColor + repeatStr("─", rightDashes) + "╮" + ansi::kReset;
}

std::string boxDivider(int innerWidth, const char* borderColor) {
    return std::string(borderColor) + "├" + repeatStr("─", innerWidth) + "┤" + ansi::kReset;
}

std::string boxBottom(int innerWidth, const char* borderColor) {
    return std::string(borderColor) + "╰" + repeatStr("─", innerWidth) + "╯" + ansi::kReset;
}

std::string boxRow(const std::string& content, int innerWidth, const char* borderColor) {
    return std::string(borderColor) + "│" + ansi::kReset + " " +
           padRight(content, std::max(0, innerWidth - 2)) + " " +
           borderColor + "│" + ansi::kReset;
}

std::string renderBanner(const std::string& subtitle, const std::string& rightMeta) {
    advanceSnowTick();
    const std::string leftPart = std::string(ansi::kSnowIce) + "  * " + ansi::kBold + ansi::kSnowBright +
                                 "NTU Food Delivery" + ansi::kReset + ansi::kBannerBg +
                                 ansi::kSnowIce + " *" + ansi::kSnowBright + "  •  " + subtitle;
    const std::string rightPart = rightMeta + "  ";
    const int maxLeft = std::max(10, kTotalW - visibleWidth(rightPart) - 2);
    const std::string fitLeft = truncateToWidth(leftPart, maxLeft);
    const int midPad = std::max(1, kTotalW - visibleWidth(fitLeft) - visibleWidth(rightPart));
    return std::string(ansi::kClear) +
           renderSnowSky(2, kTotalW) +
           ansi::kBannerBg + fitLeft + ansi::kBannerBg +
           std::string(static_cast<std::size_t>(midPad), ' ') +
           rightPart + ansi::kReset + "\n" +
           renderChristmasLights(kTotalW) + "\n";
}

std::string renderStatusBox(const std::string& status, StatusKind kind) {
    const char* color = ansi::kGreen;
    const char* icon = "✔ ";
    if (kind == StatusKind::Error) {
        color = ansi::kRed;
        icon = "✖ ";
    } else if (kind == StatusKind::Info) {
        color = ansi::kAccent;
        icon = "ℹ ";
    }
    std::ostringstream out;
    out << boxTop(std::string(ansi::kSnowIce) + "❄ " + ansi::kMuted + "狀態" + ansi::kSnowIce + " ❄" + ansi::kReset,
                  kTotalW - 2, ansi::kBorder) << '\n';
    std::size_t start = 0;
    bool firstLine = true;
    while (true) {
        const std::size_t nl = status.find('\n', start);
        const std::string part = (nl == std::string::npos)
                                     ? status.substr(start)
                                     : status.substr(start, nl - start);
        const std::string prefix = firstLine ? std::string(icon) : "  ";
        out << boxRow(std::string(color) + prefix + part + ansi::kReset, kTotalW - 2, ansi::kBorder) << '\n';
        firstLine = false;
        if (nl == std::string::npos) {
            break;
        }
        start = nl + 1;
    }
    out << boxBottom(kTotalW - 2, ansi::kBorder) << "\n\n";
    return out.str();
}

std::string keycap(const std::string& keys, const std::string& desc) {
    return std::string(ansi::kKeycap) + " " + keys + " " + ansi::kReset +
           ansi::kMuted + " " + desc + "  " + ansi::kReset;
}

std::string summarizeOrderItems(const Order& order) {
    std::ostringstream oss;
    for (std::size_t i = 0; i < order.items.size(); ++i) {
        if (i > 0) oss << "、";
        oss << order.items[i].productName << " x" << order.items[i].quantity;
        if (!order.items[i].note.empty()) {
            oss << "(" << order.items[i].note << ")";
        }
    }
    return oss.str();
}

std::string renderOrderProgressBar(OrderStatus st) {
    if (st == OrderStatus::Cancelled) {
        return std::string(ansi::kRed) + "   ✖ 訂單已取消" + ansi::kReset;
    }

    int step = 0;
    switch (st) {
        case OrderStatus::PendingSeller:    step = 0; break;
        case OrderStatus::Preparing:        step = 1; break;
        case OrderStatus::WaitingDriver:    step = 2; break;
        case OrderStatus::AcceptedByDriver: step = 2; break;
        case OrderStatus::Delivering:       step = 3; break;
        case OrderStatus::Completed:        step = 4; break;
        case OrderStatus::Cancelled:        step = -1; break;
    }

    constexpr const char* kStages[5] = {"待確認", "備餐中", "待取餐", "配送中", "已完成"};
    std::ostringstream bar;
    bar << "   ";
    for (int i = 0; i < 5; ++i) {
        if (i > 0) {
            bar << (i <= step ? ansi::kGreen : ansi::kMuted) << " ── " << ansi::kReset;
        }
        if (i < step || (i == step && st == OrderStatus::Completed)) {
            bar << ansi::kGreen << "● " << kStages[i] << ansi::kReset;
        } else if (i == step) {
            bar << ansi::kAccent << ansi::kBold << "◉ " << kStages[i] << ansi::kReset;
        } else {
            bar << ansi::kMuted << "○ " << kStages[i] << ansi::kReset;
        }
    }
    return bar.str();
}

// ============================================================================
// CSV Helpers (for loading data/raw/shops.csv & products.csv)
// ============================================================================

bool matchesFilter(const Product& p, const Shop& shop, const std::string& keyword) {
    if (keyword.empty()) {
        return true;
    }
    const std::string kw = toLowerAscii(keyword);
    if (toLowerAscii(p.name).find(kw) != std::string::npos) {
        return true;
    }
    const auto& category = p.category.empty() ? shop.category : p.category;
    if (toLowerAscii(category).find(kw) != std::string::npos) {
        return true;
    }
    if (toLowerAscii(formatDietTag(p)).find(kw) != std::string::npos) {
        return true;
    }
    if (toLowerAscii(p.allergens).find(kw) != std::string::npos) {
        return true;
    }
    return false;
}

bool isFavoriteShop(const BuyerPreferences& prefs, const std::string& shopId) {
    return std::find(prefs.favoriteShopIds.begin(), prefs.favoriteShopIds.end(), shopId) !=
           prefs.favoriteShopIds.end();
}

// Lookup mutable Order / Delivery references by orderId (since getters return copies).
Order* findMutableOrder(std::vector<Order>& orders, const std::string& orderId) {
    for (auto& o : orders) {
        if (o.orderId == orderId) {
            return &o;
        }
    }
    return nullptr;
}

Delivery* findMutableDelivery(std::vector<Delivery>& deliveries, const std::string& orderId) {
    for (auto& d : deliveries) {
        if (d.orderId == orderId) {
            return &d;
        }
    }
    return nullptr;
}

void renderSideBySide(std::ostringstream& frame,
                      const std::vector<std::string>& left,
                      const std::vector<std::string>& right) {
    const SnowMode mode = currentSnowMode();
    const int tick = snowTick();
    const std::string plainGap(static_cast<std::size_t>(kGap), ' ');
    const std::size_t maxRows = std::max(left.size(), right.size());
    const std::string leftBlank(static_cast<std::size_t>(kLeftW + 2), ' ');
    for (std::size_t i = 0; i < maxRows; ++i) {
        std::string gap = plainGap;
        if (mode != SnowMode::Off && kGap >= 2) {
            const std::uint32_t h = snowHash(static_cast<std::uint32_t>(i + 17 - tick + 1000) * 2654435761u);
            const std::uint32_t thresh = (mode == SnowMode::Blizzard) ? 55u : 28u;
            if ((h % 100u) < thresh) {
                static constexpr const char* kFlakes[] = {"❄", "·", "❅", "✧"};
                const char* flake = kFlakes[(h >> 8) % 4u];
                const char* col = ((h >> 12) % 2u == 0) ? ansi::kSnowBright : ansi::kSnowIce;
                gap = ((h >> 14) % 2u == 0)
                          ? (std::string(col) + flake + ansi::kReset + " ")
                          : (" " + std::string(col) + flake + ansi::kReset);
            }
        }
        frame << (i < left.size() ? left[i] : leftBlank)
              << gap
              << (i < right.size() ? right[i] : "")
              << '\n';
    }
}

// ============================================================================
// Dual-Panel Buyer Ordering View
// ============================================================================

struct IndexedDish {
    int menuIndex = 0; // Stable 1-based index within current shop's available menu.
    const Product* product = nullptr;
};

std::string buildOrderScreen(const User& currentUser,
                             const BuyerPreferences& prefs,
                             const Shop& currentShop,
                             std::size_t shopPos,
                             std::size_t totalOpenShops,
                             const std::vector<Product>& shopMenu,
                             const Cart& cart,
                             const std::string& status,
                             StatusKind statusKind,
                             int orderCount,
                             const std::string& filter) {
    std::ostringstream frame;

    const std::string rightMeta = "買家: " + currentUser.username + "  •  訂單: " + std::to_string(orderCount);
    frame << renderBanner("買家點餐", rightMeta);

    std::vector<IndexedDish> shown;
    shown.reserve(shopMenu.size());
    for (std::size_t i = 0; i < shopMenu.size(); ++i) {
        if (matchesFilter(shopMenu[i], currentShop, filter)) {
            shown.push_back(IndexedDish{static_cast<int>(i + 1), &shopMenu[i]});
        }
    }

    // Left Panel (Menu)
    std::vector<std::string> left;
    const std::string favMark = isFavoriteShop(prefs, currentShop.shopId)
                                    ? (std::string(ansi::kPrice) + "★ " + ansi::kReset)
                                    : "";
    const std::string shopBadge = std::string(ansi::kBadgeBlue) + ansi::kBold + " MENU " + ansi::kReset +
                                  " " + favMark + ansi::kAccent + currentShop.name +
                                  ansi::kMuted + " (" + std::to_string(shopPos + 1) + "/" +
                                  std::to_string(totalOpenShops) + ")" + ansi::kReset;
    left.push_back(boxTop(shopBadge, kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kMuted) +
                          "編號 分類   品項                  標籤      單價" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxDivider(kLeftW, ansi::kBorderAccent));

    if (shown.empty()) {
        left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
        left.push_back(boxRow(std::string(ansi::kMuted) + "      目前沒有符合條件的上架餐點" + ansi::kReset,
                              kLeftW, ansi::kBorderAccent));
        left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    } else {
        for (const auto& entry : shown) {
            const Product& p = *entry.product;
            const auto& category = p.category.empty() ? currentShop.category : p.category;
            const std::string cat = category.empty() ? "精選" : category;
            std::ostringstream row;
            row << ansi::kAccent << ansi::kBold << formatIndexBracket(entry.menuIndex) << ansi::kReset << " "
                << ansi::kMuted << padRight(cat, 6) << ansi::kReset << " "
                << ansi::kText << padRight(p.name, 21) << ansi::kReset << " "
                << padRight(formatDietTagColored(p), 5) << " "
                << ansi::kPrice << padLeft(formatMoney(p.price), 8) << ansi::kReset;
            left.push_back(boxRow(row.str(), kLeftW, ansi::kBorderAccent));
        }
    }

    left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    {
        std::ostringstream info;
        if (filter.empty()) {
            info << ansi::kMuted << "顯示全部 " << shown.size() << " 項餐點";
            if (!currentShop.address.empty()) {
                info << "  •  " << currentShop.address;
            }
            info << ansi::kReset;
        } else {
            info << ansi::kAccent << ansi::kBold << "篩選：「" << filter << "」共 "
                 << shown.size() << " / " << shopMenu.size() << " 項"
                 << ansi::kReset << ansi::kMuted << "（單獨輸入 f 清除）" << ansi::kReset;
        }
        left.push_back(boxRow(info.str(), kLeftW, ansi::kBorderAccent));
    }
    left.push_back(boxRow(std::string(ansi::kAccent) + "快速點餐：" + ansi::kText + "a 1 2 少冰" +
                          ansi::kMuted + "（編號 數量 備註）｜" + ansi::kText + "c" + ansi::kMuted + " 結帳" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kAccent) + "更多功能：" + ansi::kText + "f soy" +
                          ansi::kMuted + " 搜過敏原/素/辣｜" + ansi::kText + "h" + ansi::kMuted + " 完整教學" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));

    // Right Panel (Cart — reuses cpl::food::Cart::totalPrice())
    long long itemCount = 0;
    for (const auto& ci : cart.items) {
        itemCount += ci.quantity;
    }

    std::vector<std::string> right;
    const std::string cartTitle = std::string(ansi::kBadgeGreen) + ansi::kBold + " CART " + ansi::kReset +
                                  ansi::kGreen + " 購物車 (" + std::to_string(itemCount) + ")" + ansi::kReset;
    right.push_back(boxTop(cartTitle, kRightW, ansi::kBorderCart));

    if (cart.empty()) {
        right.push_back(boxRow("", kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string(ansi::kMuted) + "        目前購物車是空的" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string(ansi::kMuted) + "      從左側輸入編號加入餐點" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
    } else {
        std::map<std::string, int> idToIndex;
        for (std::size_t i = 0; i < shopMenu.size(); ++i) {
            idToIndex[shopMenu[i].productId] = static_cast<int>(i + 1);
        }

        for (const auto& ci : cart.items) {
            const long long subLL = static_cast<long long>(ci.unitPrice) * static_cast<long long>(ci.quantity);
            const int sub = static_cast<int>(std::min<long long>(subLL, std::numeric_limits<int>::max()));
            const auto it = idToIndex.find(ci.productId);
            const std::string idxTag = (it != idToIndex.end())
                                           ? formatIndexBracket(it->second)
                                           : "[--]";
            std::ostringstream row;
            row << ansi::kGreen << "▸ " << ansi::kReset
                << ansi::kAccent << idxTag << ansi::kReset << " "
                << ansi::kText << padRight(ci.productName, 15) << ansi::kReset << " "
                << ansi::kMuted << "x" << padLeft(std::to_string(ci.quantity), 3) << ansi::kReset << " "
                << ansi::kPrice << padLeft(formatMoney(sub), 8) << ansi::kReset;
            right.push_back(boxRow(row.str(), kRightW, ansi::kBorderCart));

            if (!ci.note.empty()) {
                right.push_back(boxRow(std::string(ansi::kMuted) + "   ↳ " + ci.note + ansi::kReset,
                                       kRightW, ansi::kBorderCart));
            }
        }
    }

    // Align bottom borders of both panels regardless of which side is taller.
    const std::size_t summaryRows = 4; // divider + subtotal + delivery fee + grand total
    const std::size_t targetBodyRows = std::max(left.size(), right.size() + summaryRows);
    while (left.size() < targetBodyRows) {
        left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    }
    left.push_back(boxBottom(kLeftW, ansi::kBorderAccent));

    while (right.size() + summaryRows < targetBodyRows) {
        right.push_back(boxRow("", kRightW, ansi::kBorderCart));
    }
    right.push_back(boxDivider(kRightW, ansi::kBorderCart));
    {
        const int subtotal = cart.totalPrice();
        const int deliveryFee = previewCartDeliveryFee(cart);
        const long long grandLL = static_cast<long long>(subtotal) + static_cast<long long>(deliveryFee);
        const int grandTotal = static_cast<int>(std::min<long long>(grandLL, std::numeric_limits<int>::max()));
        const int innerUsable = kRightW - 2;

        auto makeSummaryRow = [&](const std::string& label, const std::string& val,
                                  const char* labelColor, const char* valColor, bool bold) {
            const int spaceBetween = std::max(1, innerUsable - visibleWidth(label) - visibleWidth(val));
            std::ostringstream oss;
            if (bold) oss << ansi::kBold;
            oss << labelColor << label << ansi::kReset
                << std::string(static_cast<std::size_t>(spaceBetween), ' ');
            if (bold) oss << ansi::kBold;
            oss << valColor << val << ansi::kReset;
            return boxRow(oss.str(), kRightW, ansi::kBorderCart);
        };

        right.push_back(makeSummaryRow("餐點小計", formatMoney(subtotal), ansi::kMuted, ansi::kText, false));
        right.push_back(makeSummaryRow("預估外送費", formatMoney(deliveryFee), ansi::kMuted, ansi::kGreen, false));
        right.push_back(makeSummaryRow("應付總計", formatMoney(grandTotal), ansi::kText, ansi::kPrice, true));
    }
    right.push_back(boxBottom(kRightW, ansi::kBorderCart));

    renderSideBySide(frame, left, right);
    frame << '\n' << renderStatusBox(status, statusKind);

    frame << " "
          << keycap("a 1 2 少冰", "加入(可加備註)")
          << keycap("m 1 3", "改量")
          << keycap("r 1", "移除")
          << keycap("x", "清空")
          << keycap("i 1", "看詳情")
          << keycap("p 200", "湊單") << "\n"
          << " "
          << keycap("f 素", "篩選")
          << keycap("z", "排序")
          << keycap("s", "切店")
          << keycap("v", "收藏")
          << keycap("g", "隨機")
          << keycap("l", "再點")
          << keycap("o", "訂單")
          << keycap("c", "結帳")
          << keycap("h", "教學")
          << keycap("q", "返回") << "\n\n"
          << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

    return frame.str();
}

// Sub-view: Shop Selector (Buyer)
std::size_t runShopSelector(const std::vector<Shop>& openShops,
                            const std::vector<Product>& allProducts,
                            const BuyerPreferences& prefs,
                            std::size_t currentIdx,
                            Cart& cart,
                            std::string& outStatus,
                            StatusKind& outKind) {
    std::string msg = "請輸入店家編號（1-" + std::to_string(openShops.size()) + "），或按 Enter 返回。";
    StatusKind msgKind = StatusKind::Info;

    while (true) {
        std::ostringstream frame;
        frame << renderBanner("切換餐廳", "營業中: " + std::to_string(openShops.size()) + " 家");

        const int innerW = kTotalW - 2;
        frame << boxTop(std::string(ansi::kBadgeBlue) + ansi::kBold + " SHOPS " + ansi::kReset +
                        ansi::kAccent + " 選擇營業中店家" + ansi::kReset,
                        innerW, ansi::kBorderAccent) << '\n';
        frame << boxRow(std::string(ansi::kMuted) +
                        "編號 分類    店家名稱                   品項  地址" + ansi::kReset,
                        innerW, ansi::kBorderAccent) << '\n';
        frame << boxDivider(innerW, ansi::kBorderAccent) << '\n';

        for (std::size_t i = 0; i < openShops.size(); ++i) {
            const Shop& s = openShops[i];
            const std::size_t dishCount = getAvailableProductsByShop(allProducts, s.shopId).size();
            const std::string cat = s.category.empty() ? "餐飲" : s.category;
            const std::string marker = isFavoriteShop(prefs, s.shopId) ? "★"
                                       : (i == currentIdx ? "▸" : " ");
            const char* markerColor = isFavoriteShop(prefs, s.shopId) ? ansi::kPrice : ansi::kAccent;
            std::ostringstream row;
            row << ansi::kAccent << ansi::kBold << formatIndexBracket(static_cast<int>(i + 1)) << ansi::kReset
                << markerColor << marker << ansi::kReset
                << ansi::kMuted << padRight(cat, 6) << ansi::kReset << "  "
                << ansi::kText << padRight(s.name, 24) << ansi::kReset << "  "
                << ansi::kGreen << padLeft(std::to_string(dishCount) + "項", 5) << ansi::kReset << "  "
                << ansi::kMuted << s.address << ansi::kReset;
            frame << boxRow(row.str(), innerW, ansi::kBorderAccent) << '\n';
        }
        frame << boxBottom(innerW, ansi::kBorderAccent) << "\n\n";
        frame << renderStatusBox(msg, msgKind);
        frame << " " << keycap("1-" + std::to_string(openShops.size()), "選擇店家")
              << keycap("Enter", "返回菜單") << "\n\n"
              << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

        std::cout << frame.str() << std::flush;

        std::string line;
        if (!std::getline(std::cin, line)) {
            return currentIdx;
        }
        line = trim(stripCr(line));
        if (line.empty() || line == "b" || line == "q") {
            outStatus = "已返回「" + openShops[currentIdx].name + "」";
            outKind = StatusKind::Info;
            return currentIdx;
        }

        int choice = 0;
        if (!parseInt(line, choice) || choice < 1 || choice > static_cast<int>(openShops.size())) {
            msg = "請輸入有效的店家編號（1-" + std::to_string(openShops.size()) + "）";
            msgKind = StatusKind::Error;
            continue;
        }

        const std::size_t targetIdx = static_cast<std::size_t>(choice - 1);
        if (targetIdx == currentIdx) {
            outStatus = "目前已在「" + openShops[currentIdx].name + "」";
            outKind = StatusKind::Info;
            return currentIdx;
        }
        if (!cart.empty() && cart.shopId != openShops[targetIdx].shopId) {
            clearCart(cart);
            outStatus = "已切換至「" + openShops[targetIdx].name + "」（已清空原店家購物車）";
            outKind = StatusKind::Info;
            return targetIdx;
        }
        outStatus = "已切換至「" + openShops[targetIdx].name + "」";
        outKind = StatusKind::Ok;
        return targetIdx;
    }
}

// Sub-view: Buyer Order History (live reflects Seller status updates + supports cancelBuyerOrder)
void showOrderHistory(const User& currentUser,
                      const std::vector<Shop>& shops,
                      std::vector<Order>& orders,
                      std::vector<Delivery>& deliveries) {
    std::map<std::string, std::string> shopNames;
    for (const auto& s : shops) {
        shopNames[s.shopId] = s.name;
    }

    std::string msg = "輸入 c <序號> 可取消「待店家確認」的訂單，或按 Enter 返回點餐畫面。";
    StatusKind msgKind = StatusKind::Info;

    while (true) {
        std::vector<Order> myOrders = getOrdersByBuyer(orders, currentUser.userId);
        std::reverse(myOrders.begin(), myOrders.end()); // newest first
        const BuyerOrderStats stats = summarizeBuyerOrders(orders, currentUser.userId);
        const int spendClamped = static_cast<int>(
            std::min<long long>(stats.totalSpend, std::numeric_limits<int>::max()));

        std::ostringstream frame;
        frame << renderBanner("訂單紀錄", currentUser.username + "  •  共 " +
                              std::to_string(stats.totalOrders) + " 筆  •  消費 " +
                              formatMoney(spendClamped));

        const int innerW = kTotalW - 2;
        frame << boxTop(std::string(ansi::kBadgeAmber) + ansi::kBold + " ORDERS " + ansi::kReset +
                        ansi::kPrice + " 我的訂單" + ansi::kReset + ansi::kMuted +
                        "（進行中 " + std::to_string(stats.activeOrders) +
                        " / 完成 " + std::to_string(stats.completedOrders) +
                        " / 取消 " + std::to_string(stats.cancelledOrders) + "）" + ansi::kReset,
                        innerW, ansi::kBorderAmber) << '\n';

        if (myOrders.empty()) {
            frame << boxRow("", innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(std::string(ansi::kMuted) + "目前還沒有任何訂單紀錄，快去點餐吧！" + ansi::kReset,
                            innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow("", innerW, ansi::kBorderAmber) << '\n';
        } else {
            for (std::size_t i = 0; i < myOrders.size(); ++i) {
                const Order& o = myOrders[i];
                const std::string sName = shopNames.contains(o.shopId) ? shopNames[o.shopId] : o.shopId;
                std::ostringstream leftHeader;
                leftHeader << ansi::kAccent << ansi::kBold << formatIndexBracket(static_cast<int>(i + 1)) << ansi::kReset << " "
                           << ansi::kBold << ansi::kAccent << o.orderId << ansi::kReset << "  "
                           << ansi::kText << padRight(sName, 20) << ansi::kReset << "  "
                           << orderStatusColor(o.status) << "[" << orderStatusLabelLong(o.status) << "]" << ansi::kReset << "  "
                           << ansi::kMuted << padRight(o.createdAt, 16) << ansi::kReset;
                const std::string totalStr = formatMoney(o.totalPrice);
                const std::string leftStr = leftHeader.str();
                const int spaceBetween = std::max(1, (innerW - 2) - visibleWidth(leftStr) - visibleWidth(totalStr));
                std::ostringstream header;
                header << leftStr << std::string(static_cast<std::size_t>(spaceBetween), ' ')
                       << ansi::kBold << ansi::kPrice << totalStr << ansi::kReset;
                frame << boxRow(header.str(), innerW, ansi::kBorderAmber) << '\n';

                frame << boxRow(std::string(ansi::kMuted) + "   " + summarizeOrderItems(o) + ansi::kReset,
                                innerW, ansi::kBorderAmber) << '\n';
                frame << boxRow(renderOrderProgressBar(o.status), innerW, ansi::kBorderAmber) << '\n';
                if (i + 1 < myOrders.size()) {
                    frame << boxDivider(innerW, ansi::kBorderAmber) << '\n';
                }
            }
        }

        frame << boxBottom(innerW, ansi::kBorderAmber) << "\n\n";
        frame << renderStatusBox(msg, msgKind);
        frame << " " << keycap("c 序號", "取消待確認訂單")
              << keycap("Enter", "返回點餐畫面") << "\n\n"
              << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

        std::cout << frame.str() << std::flush;
        std::string line;
        if (!std::getline(std::cin, line)) {
            return;
        }
        line = trim(stripCr(line));
        if (line.empty() || line == "q" || line == "b") {
            return;
        }
        std::istringstream iss(line);
        std::string subCmd;
        std::string idxToken;
        std::string extra;
        iss >> subCmd >> idxToken >> extra;
        subCmd = toLowerAscii(subCmd);
        int idx = 0;
        if (subCmd != "c" || !parseInt(idxToken, idx) || !extra.empty() ||
            idx < 1 || idx > static_cast<int>(myOrders.size())) {
            msg = "格式錯誤，請輸入 c <序號> 取消待確認訂單，或按 Enter 返回。";
            msgKind = StatusKind::Error;
            continue;
        }
        const std::string targetOrderId = myOrders[static_cast<std::size_t>(idx - 1)].orderId;
        Order* mutOrder = findMutableOrder(orders, targetOrderId);
        Delivery* mutDelivery = findMutableDelivery(deliveries, targetOrderId);
        if (mutOrder == nullptr || mutDelivery == nullptr) {
            msg = "找不到訂單 " + targetOrderId + " 或其外送紀錄。";
            msgKind = StatusKind::Error;
            continue;
        }
        std::string errMsg;
        if (!cancelBuyerOrder(currentUser.userId, *mutOrder, *mutDelivery, errMsg)) {
            msg = errMsg;
            msgKind = StatusKind::Error;
        } else {
            msg = "已取消訂單 " + targetOrderId + "。";
            msgKind = StatusKind::Ok;
        }
    }
}

// ============================================================================
// Dual-Panel Seller Management View
// ============================================================================

std::string buildSellerScreen(const User& currentUser,
                              const Shop& shop,
                              std::size_t shopPos,
                              std::size_t totalOwnedShops,
                              const std::vector<Product*>& shopProducts,
                              const std::vector<Order>& allShopOrders,
                              const std::vector<Order>& visibleOrders,
                              bool activeOrdersOnly,
                              const std::string& status,
                              StatusKind statusKind) {
    std::ostringstream frame;

    int pendingCount = 0;
    for (const auto& o : allShopOrders) {
        if (o.status == OrderStatus::PendingSeller) {
            ++pendingCount;
        }
    }
    const std::string rightMeta = "賣家: " + currentUser.username + "  •  待處理: " + std::to_string(pendingCount);
    frame << renderBanner("賣家管理後台", rightMeta);

    // Left Panel (Products — all items, including off-shelf)
    std::vector<std::string> left;
    const std::string openBadge = shop.isOpen
                                      ? (std::string(ansi::kBadgeGreen) + ansi::kBold + " 營業中 " + ansi::kReset)
                                      : (std::string(ansi::kBadgeRed) + ansi::kBold + " 休息中 " + ansi::kReset);
    const std::string shopTitle = std::string(ansi::kBadgeBlue) + ansi::kBold + " SHOP " + ansi::kReset +
                                  " " + openBadge + " " + ansi::kAccent + shop.name +
                                  (totalOwnedShops > 1
                                       ? (ansi::kMuted + std::string(" (") + std::to_string(shopPos + 1) + "/" +
                                          std::to_string(totalOwnedShops) + ")" + ansi::kReset)
                                       : std::string(ansi::kReset));
    left.push_back(boxTop(shopTitle, kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kMuted) +
                          "編號 狀態 品項                              單價" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxDivider(kLeftW, ansi::kBorderAccent));

    if (shopProducts.empty()) {
        left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
        left.push_back(boxRow(std::string(ansi::kMuted) + "         尚無商品，請輸入 a 新增餐點" + ansi::kReset,
                              kLeftW, ansi::kBorderAccent));
        left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    } else {
        for (std::size_t i = 0; i < shopProducts.size(); ++i) {
            const Product& p = *shopProducts[i];
            const std::string stLabel = p.isAvailable
                                            ? (std::string(ansi::kGreen) + "上架" + ansi::kReset)
                                            : (std::string(ansi::kRed) + "下架" + ansi::kReset);
            std::ostringstream row;
            row << ansi::kAccent << ansi::kBold << formatIndexBracket(static_cast<int>(i + 1)) << ansi::kReset << " "
                << stLabel << " "
                << (p.isAvailable ? ansi::kText : ansi::kMuted) << padRight(p.name, 30) << ansi::kReset << " "
                << ansi::kPrice << padLeft(formatMoney(p.price), 7) << ansi::kReset;
            left.push_back(boxRow(row.str(), kLeftW, ansi::kBorderAccent));
        }
    }

    left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    {
        int availableCount = 0;
        for (const Product* p : shopProducts) {
            if (p->isAvailable) ++availableCount;
        }
        std::ostringstream info;
        info << ansi::kMuted << "上架 " << availableCount << " / " << shopProducts.size()
             << " 項  •  " << (shop.isOpen ? "買家可瀏覽下單" : "目前已對買家隱藏")
             << ansi::kReset;
        left.push_back(boxRow(info.str(), kLeftW, ansi::kBorderAccent));
    }
    left.push_back(boxRow(std::string(ansi::kPrice) + "處理訂單：" + ansi::kText + "y 1" +
                          ansi::kMuted + " 接單 → " + ansi::kText + "d 1" + ansi::kMuted + " 備餐完成（通知外送員）" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kPrice) + "管理商品：" + ansi::kText + "a" +
                          ansi::kMuted + " 新增｜" + ansi::kText + "e 1" + ansi::kMuted + " 改價｜" +
                          ansi::kText + "m 1" + ansi::kMuted + " 屬性｜" + ansi::kText + "h" + ansi::kMuted + " 教學" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));

    // Right Panel (Orders — newest first, index matches y/n/d/i commands)
    std::vector<std::string> right;
    const std::string filterTag = activeOrdersOnly
                                      ? (std::string(ansi::kBadgeBlue) + ansi::kBold + " 進行中 " + ansi::kReset)
                                      : (std::string(ansi::kMuted) + "全部" + ansi::kReset);
    const std::string countLabel = activeOrdersOnly
                                       ? (" (" + std::to_string(visibleOrders.size()) + "/" +
                                          std::to_string(allShopOrders.size()) + ")")
                                       : (" (" + std::to_string(allShopOrders.size()) + ")");
    const std::string ordBadge = std::string(ansi::kBadgeAmber) + ansi::kBold + " ORDERS " + ansi::kReset +
                                 ansi::kPrice + countLabel + ansi::kReset + " " + filterTag;
    right.push_back(boxTop(ordBadge, kRightW, ansi::kBorderAmber));

    if (visibleOrders.empty()) {
        right.push_back(boxRow("", kRightW, ansi::kBorderAmber));
        if (activeOrdersOnly && !allShopOrders.empty()) {
            right.push_back(boxRow(std::string(ansi::kMuted) + "     目前沒有待處理／進行中訂單" + ansi::kReset,
                                   kRightW, ansi::kBorderAmber));
            right.push_back(boxRow(std::string(ansi::kMuted) + "       輸入 f 切換顯示全部訂單" + ansi::kReset,
                                   kRightW, ansi::kBorderAmber));
        } else {
            right.push_back(boxRow(std::string(ansi::kMuted) + "           目前尚無訂單" + ansi::kReset,
                                   kRightW, ansi::kBorderAmber));
            right.push_back(boxRow(std::string(ansi::kMuted) + "     買家下單後會即時顯示於此" + ansi::kReset,
                                   kRightW, ansi::kBorderAmber));
        }
    } else {
        for (std::size_t i = 0; i < visibleOrders.size(); ++i) {
            const Order& o = visibleOrders[i];
            std::ostringstream leftPart;
            leftPart << ansi::kAccent << ansi::kBold << formatIndexBracket(static_cast<int>(i + 1)) << ansi::kReset << " "
                     << ansi::kText << o.orderId << ansi::kReset << " "
                     << orderStatusColor(o.status) << "[" << orderStatusLabel(o.status) << "]" << ansi::kReset;
            const std::string leftStr = leftPart.str();
            const std::string totalStr = formatMoney(o.totalPrice);
            const int spaceBetween = std::max(1, (kRightW - 2) - visibleWidth(leftStr) - visibleWidth(totalStr));
            std::ostringstream head;
            head << leftStr << std::string(static_cast<std::size_t>(spaceBetween), ' ')
                 << ansi::kBold << ansi::kPrice << totalStr << ansi::kReset;
            right.push_back(boxRow(head.str(), kRightW, ansi::kBorderAmber));
            right.push_back(boxRow(std::string(ansi::kMuted) + "   " + summarizeOrderItems(o) + ansi::kReset,
                                   kRightW, ansi::kBorderAmber));
        }
    }

    const std::size_t targetBodyRows = std::max(left.size(), right.size() + 2);
    while (left.size() < targetBodyRows) {
        left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    }
    left.push_back(boxBottom(kLeftW, ansi::kBorderAccent));

    while (right.size() + 2 < targetBodyRows) {
        right.push_back(boxRow("", kRightW, ansi::kBorderAmber));
    }
    right.push_back(boxDivider(kRightW, ansi::kBorderAmber));
    {
        const long long activeRevenue = calculateShopRevenueStats(allShopOrders, shop.shopId).activeRevenue;
        const int revClamped = static_cast<int>(std::min<long long>(activeRevenue, std::numeric_limits<int>::max()));
        const std::string label = "有效訂單金額";
        const std::string revStr = formatMoney(revClamped);
        const int spaceBetween = std::max(1, (kRightW - 2) - visibleWidth(label) - visibleWidth(revStr));
        std::ostringstream revRow;
        revRow << ansi::kBold << ansi::kText << label << ansi::kReset
               << std::string(static_cast<std::size_t>(spaceBetween), ' ')
               << ansi::kBold << ansi::kPrice << revStr << ansi::kReset;
        right.push_back(boxRow(revRow.str(), kRightW, ansi::kBorderAmber));
    }
    right.push_back(boxBottom(kRightW, ansi::kBorderAmber));

    renderSideBySide(frame, left, right);
    frame << '\n' << renderStatusBox(status, statusKind);

    frame << " "
          << keycap("t", "開關店")
          << keycap("a", "新增")
          << keycap("e 1", "改價")
          << keycap("m 1", "屬性")
          << keycap("u 1", "上下架")
          << keycap("x 1", "刪除")
          << keycap("p 10", "調價%")
          << keycap("w", "店資訊")
          << keycap("s", "分店") << "\n"
          << " "
          << keycap("y 1", "接單")
          << keycap("n 1", "拒單")
          << keycap("d 1", "備餐完")
          << keycap("f", activeOrdersOnly ? "全部訂單" : "只看進行中")
          << keycap("i 1", "詳情")
          << keycap("k", "營收")
          << keycap("h", "教學")
          << keycap("q", "返回") << "\n\n"
          << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

    return frame.str();
}

std::size_t runSellerShopSelector(const std::vector<Shop*>& ownedShops,
                                  const std::vector<Product>& allProducts,
                                  const std::vector<Order>& orders,
                                  std::size_t currentIdx,
                                  std::string& outStatus,
                                  StatusKind& outKind) {
    std::string msg = "請輸入分店編號（1-" + std::to_string(ownedShops.size()) + "），或按 Enter 返回。";
    StatusKind msgKind = StatusKind::Info;

    while (true) {
        std::ostringstream frame;
        frame << renderBanner("切換管理分店", "分店數: " + std::to_string(ownedShops.size()));

        const int innerW = kTotalW - 2;
        frame << boxTop(std::string(ansi::kBadgeBlue) + ansi::kBold + " SHOPS " + ansi::kReset +
                        ansi::kAccent + " 我的店家列表" + ansi::kReset,
                        innerW, ansi::kBorderAccent) << '\n';
        frame << boxRow(std::string(ansi::kMuted) +
                        "編號 狀態   店家名稱                     商品   總單  待處理" + ansi::kReset,
                        innerW, ansi::kBorderAccent) << '\n';
        frame << boxDivider(innerW, ansi::kBorderAccent) << '\n';

        for (std::size_t i = 0; i < ownedShops.size(); ++i) {
            const Shop& s = *ownedShops[i];
            int prodCount = 0;
            for (const auto& p : allProducts) {
                if (p.shopId == s.shopId) ++prodCount;
            }
            const auto sOrders = getOrdersByShop(orders, s.shopId);
            int pending = 0;
            for (const auto& o : sOrders) {
                if (o.status == OrderStatus::PendingSeller) ++pending;
            }
            const std::string stLabel = s.isOpen
                                            ? (std::string(ansi::kGreen) + "營業中" + ansi::kReset)
                                            : (std::string(ansi::kRed) + "休息中" + ansi::kReset);
            std::ostringstream row;
            row << ansi::kAccent << ansi::kBold << formatIndexBracket(static_cast<int>(i + 1)) << ansi::kReset << " "
                << stLabel << " "
                << ansi::kText << padRight(s.name, 26) << ansi::kReset << " "
                << ansi::kMuted << padLeft(std::to_string(prodCount) + "項", 5) << ansi::kReset << "  "
                << ansi::kMuted << padLeft(std::to_string(sOrders.size()) + "筆", 5) << ansi::kReset << "  "
                << (pending > 0 ? ansi::kPrice : ansi::kMuted) << padLeft(std::to_string(pending) + "筆", 5) << ansi::kReset;
            frame << boxRow(row.str(), innerW, ansi::kBorderAccent) << '\n';
        }
        frame << boxBottom(innerW, ansi::kBorderAccent) << "\n\n";
        frame << renderStatusBox(msg, msgKind);
        frame << " " << keycap("1-" + std::to_string(ownedShops.size()), "選擇分店")
              << keycap("Enter", "返回後台") << "\n\n"
              << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

        std::cout << frame.str() << std::flush;
        std::string line;
        if (!std::getline(std::cin, line)) {
            return currentIdx;
        }
        line = trim(stripCr(line));
        if (line.empty() || line == "b" || line == "q") {
            return currentIdx;
        }
        int choice = 0;
        if (!parseInt(line, choice) || choice < 1 || choice > static_cast<int>(ownedShops.size())) {
            msg = "請輸入有效的分店編號（1-" + std::to_string(ownedShops.size()) + "）";
            msgKind = StatusKind::Error;
            continue;
        }
        const std::size_t nextIdx = static_cast<std::size_t>(choice - 1);
        outStatus = "已切換管理分店至「" + ownedShops[nextIdx]->name + "」";
        outKind = StatusKind::Ok;
        return nextIdx;
    }
}

bool createShopForSeller(const User& currentUser, std::vector<Shop>& shops) {
    std::cout << renderBanner("建立新店家", currentUser.username)
              << renderStatusBox("此賣家帳號尚未建立店家，請先填寫店家資訊（直接按 Enter 可取消）。", StatusKind::Info)
              << std::flush;
    const std::string name = readLineTrimmed(std::string(ansi::kAccent) + "❯ 店家名稱: " + ansi::kReset);
    if (name.empty()) {
        return false;
    }
    const std::string address = readLineTrimmed(std::string(ansi::kAccent) + "❯ 店家地址: " + ansi::kReset);
    const std::string category = readLineTrimmed(std::string(ansi::kAccent) + "❯ 餐點分類（例：便當、麵食）: " + ansi::kReset);

    std::vector<std::string> ids;
    ids.reserve(shops.size());
    for (const auto& s : shops) {
        ids.push_back(s.shopId);
    }
    const std::string shopId = Storage::nextId("S", ids);
    shops.push_back(Shop{shopId, currentUser.userId, name, address, true, category.empty() ? "精選" : category});
    return true;
}

// ============================================================================
// Main Hub View (Buyer <-> Seller live switch + Login/Register)
// ============================================================================

const User* findDefaultUserByRole(const std::vector<User>& users, Role role) {
    for (const auto& u : users) {
        if (u.role == role) {
            return &u;
        }
    }
    return nullptr;
}

std::string buildDriverScreen(const User& currentUser,
                              const std::vector<Shop>& shops,
                              const std::vector<Order>& allOrders,
                              const std::vector<Order>& poolOrders,
                              const std::vector<Delivery>& visibleDeliveries,
                              const DriverEarningsStats& stats,
                              DriverOrderSort sortOrder,
                              bool activeOnly,
                              const std::string& status,
                              StatusKind statusKind) {
    std::map<std::string, const Shop*> shopById;
    for (const auto& s : shops) {
        shopById[s.shopId] = &s;
    }
    std::map<std::string, const Order*> orderById;
    for (const auto& o : allOrders) {
        orderById[o.orderId] = &o;
    }

    const char* sortLabel = "最早優先";
    if (sortOrder == DriverOrderSort::HighestFee) sortLabel = "外送費最高";
    if (sortOrder == DriverOrderSort::HighestOrderTotal) sortLabel = "金額最高";

    std::ostringstream frame;
    const std::string rightMeta = "外送員: " + currentUser.username +
                                  "  •  可接: " + std::to_string(poolOrders.size()) +
                                  "  •  進行中: " + std::to_string(stats.activeCount);
    frame << renderBanner("外送員派單中心", rightMeta);

    // Left Panel: Available Orders Pool
    std::vector<std::string> left;
    const std::string poolTitle = std::string(ansi::kBadgeBlue) + ansi::kBold + " POOL " + ansi::kReset +
                                  ansi::kAccent + " 可接外送訂單 (" + std::to_string(poolOrders.size()) + ")" +
                                  ansi::kMuted + " · " + sortLabel + ansi::kReset;
    left.push_back(boxTop(poolTitle, kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kMuted) +
                          "編號 單號  店家名稱              總額  外送費" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxDivider(kLeftW, ansi::kBorderAccent));

    if (poolOrders.empty()) {
        left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
        left.push_back(boxRow(std::string(ansi::kMuted) + "      目前沒有待外送員接單的訂單" + ansi::kReset,
                              kLeftW, ansi::kBorderAccent));
        left.push_back(boxRow(std::string(ansi::kMuted) + "   待賣家「備餐完成」後會顯示於此" + ansi::kReset,
                              kLeftW, ansi::kBorderAccent));
    } else {
        for (std::size_t i = 0; i < poolOrders.size(); ++i) {
            const Order& o = poolOrders[i];
            const auto sit = shopById.find(o.shopId);
            const std::string sName = (sit != shopById.end()) ? sit->second->name : o.shopId;
            const int fee = calculateDeliveryFee(o);
            std::ostringstream row;
            row << ansi::kAccent << ansi::kBold << formatIndexBracket(static_cast<int>(i + 1)) << ansi::kReset << " "
                << ansi::kText << padRight(o.orderId, 5) << ansi::kReset << " "
                << ansi::kText << padRight(sName, 18) << ansi::kReset << " "
                << ansi::kPrice << padLeft(formatMoney(o.totalPrice), 7) << ansi::kReset << " "
                << ansi::kGreen << ansi::kBold << padLeft("+" + formatMoney(fee), 8) << ansi::kReset;
            left.push_back(boxRow(row.str(), kLeftW, ansi::kBorderAccent));
        }
    }

    left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kGreen) + "操作：" + ansi::kText + "a 1" +
                          ansi::kMuted + " 接單 → " + ansi::kText + "n 1" + ansi::kMuted + " 下一步（取餐→配送→送達）" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kGreen) + "其他：" + ansi::kText + "x 1" +
                          ansi::kMuted + " 棄單｜" + ansi::kText + "i 1" + ansi::kMuted + " 詳情｜" +
                          ansi::kText + "k" + ansi::kMuted + " 收益" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));

    // Right Panel: Driver's Own Deliveries
    std::vector<std::string> right;
    const std::string taskFilterTag = activeOnly
                                          ? ("進行中 (" + std::to_string(visibleDeliveries.size()) + "/" +
                                             std::to_string(stats.totalAssigned) + ")")
                                          : ("全部 (" + std::to_string(visibleDeliveries.size()) + ")");
    const std::string taskTitle = std::string(ansi::kBadgeGreen) + ansi::kBold + " TASKS " + ansi::kReset +
                                  ansi::kGreen + " 我的任務 · " + taskFilterTag + ansi::kReset;
    right.push_back(boxTop(taskTitle, kRightW, ansi::kBorderCart));

    if (visibleDeliveries.empty()) {
        right.push_back(boxRow("", kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string(ansi::kMuted) +
                               (activeOnly ? "       目前沒有進行中的配送任務" : "         尚未接過任何配送任務") +
                               ansi::kReset,
                               kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string(ansi::kMuted) + "      輸入 a 1 從左側接取訂單" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
    } else {
        for (std::size_t i = 0; i < visibleDeliveries.size(); ++i) {
            const Delivery& d = visibleDeliveries[i];
            const auto oit = orderById.find(d.orderId);
            const Order* ord = (oit != orderById.end()) ? oit->second : nullptr;
            const int fee = (ord != nullptr) ? calculateDeliveryFee(*ord) : 0;

            std::ostringstream leftPart;
            leftPart << ansi::kAccent << ansi::kBold << formatIndexBracket(static_cast<int>(i + 1)) << ansi::kReset << " "
                     << ansi::kText << d.orderId << ansi::kReset << " "
                     << deliveryStatusColor(d.deliveryStatus) << "[" << deliveryStatusLabel(d.deliveryStatus) << "]" << ansi::kReset;
            const std::string leftStr = leftPart.str();
            const std::string feeStr = "+" + formatMoney(fee);
            const int spaceBetween = std::max(1, (kRightW - 2) - visibleWidth(leftStr) - visibleWidth(feeStr));
            std::ostringstream head;
            head << leftStr << std::string(static_cast<std::size_t>(spaceBetween), ' ')
                 << ansi::kBold << ansi::kGreen << feeStr << ansi::kReset;
            right.push_back(boxRow(head.str(), kRightW, ansi::kBorderCart));

            if (ord != nullptr) {
                const auto sit = shopById.find(ord->shopId);
                const std::string sName = (sit != shopById.end()) ? sit->second->name : ord->shopId;
                right.push_back(boxRow(std::string(ansi::kMuted) + "   " + sName + " · " +
                                       summarizeOrderItems(*ord) + ansi::kReset,
                                       kRightW, ansi::kBorderCart));
            }
        }
    }

    const std::size_t targetBodyRows = std::max(left.size(), right.size() + 2);
    while (left.size() < targetBodyRows) {
        left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    }
    left.push_back(boxBottom(kLeftW, ansi::kBorderAccent));

    while (right.size() + 2 < targetBodyRows) {
        right.push_back(boxRow("", kRightW, ansi::kBorderCart));
    }
    right.push_back(boxDivider(kRightW, ansi::kBorderCart));
    {
        const int earnClamped = static_cast<int>(
            std::min<long long>(stats.totalEarnings, std::numeric_limits<int>::max()));
        const std::string label = "已入帳外送費";
        const std::string earnStr = formatMoney(earnClamped);
        const int spaceBetween = std::max(1, (kRightW - 2) - visibleWidth(label) - visibleWidth(earnStr));
        std::ostringstream earnRow;
        earnRow << ansi::kBold << ansi::kText << label << ansi::kReset
                << std::string(static_cast<std::size_t>(spaceBetween), ' ')
                << ansi::kBold << ansi::kPrice << earnStr << ansi::kReset;
        right.push_back(boxRow(earnRow.str(), kRightW, ansi::kBorderCart));
    }
    right.push_back(boxBottom(kRightW, ansi::kBorderCart));

    renderSideBySide(frame, left, right);
    frame << '\n' << renderStatusBox(status, statusKind);

    frame << " "
          << keycap("a 1", "接單")
          << keycap("n 1", "下一步")
          << keycap("x 1", "棄單")
          << keycap("i 1", "詳情")
          << keycap("f", activeOnly ? "全部" : "進行中")
          << keycap("k", "收益")
          << keycap("h", "教學")
          << keycap("q", "返回") << "\n\n"
          << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

    return frame.str();
}

// Interactive 4-page Usage Tutorial (accessible via `h` / `help` / `?` from any menu).
void runTutorialFlow(int startPage = 0) {
    constexpr int kPageCount = 4;
    int page = std::clamp(startPage, 0, kPageCount - 1);
    const int innerW = kTotalW - 2;

    auto cmdLine = [&](const std::string& cmd, const std::string& example, const std::string& desc) {
        return std::string(ansi::kAccent) + ansi::kBold + padRight(cmd, 12) + ansi::kReset +
               ansi::kPrice + padRight(example, 18) + ansi::kReset +
               ansi::kText + desc + ansi::kReset;
    };

    while (true) {
        std::ostringstream frame;
        const std::string pageBadge = "第 " + std::to_string(page + 1) + " / " + std::to_string(kPageCount) + " 頁";
        frame << renderBanner("使用教學  •  快速上手", pageBadge);

        if (page == 0) {
            frame << boxTop(std::string(ansi::kBadgeGreen) + ansi::kBold + " GUIDE 1 " + ansi::kReset +
                            ansi::kGreen + " 系統總覽・30 秒跑完一筆訂單" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("", innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(std::string(ansi::kBold) + ansi::kText + "  完整外送生命週期（三個角色共用同一份即時資料）：" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("", innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("  " + std::string(ansi::kBadgeBlue) + ansi::kBold + " ① 買家 [1] " + ansi::kReset +
                            ansi::kMuted + " ──▶ " + ansi::kReset +
                            ansi::kBadgeAmber + ansi::kBold + " ② 賣家 [2] " + ansi::kReset +
                            ansi::kMuted + " ──▶ " + ansi::kReset +
                            ansi::kBadgeGreen + ansi::kBold + " ③ 外送員 [3] " + ansi::kReset +
                            ansi::kMuted + " ──▶ " + ansi::kReset +
                            ansi::kGreen + ansi::kBold + "✔ 已送達完成" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(std::string(ansi::kMuted) +
                            "    選餐並結帳          接單並備餐完成        接單・取餐・配送・送達        自動寫入 data/*.txt" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxDivider(innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(std::string(ansi::kBold) + ansi::kPrice + "  快速體驗 4 步驟：" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("  " + std::string(ansi::kAccent) + "Step 1" + ansi::kReset + "  主選單按 " + ansi::kBold + "1" + ansi::kReset +
                            " 進買家端 → 輸入 " + ansi::kPrice + "a 1 2 少冰" + ansi::kReset + " → 輸入 " + ansi::kPrice + "c" + ansi::kReset + " 結帳 → " + ansi::kPrice + "q" + ansi::kReset + " 返回",
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("  " + std::string(ansi::kPrice) + "Step 2" + ansi::kReset + "  主選單按 " + ansi::kBold + "2" + ansi::kReset +
                            " 進賣家端 → 輸入 " + ansi::kPrice + "y 1" + ansi::kReset + " 接單 → 輸入 " + ansi::kPrice + "d 1" + ansi::kReset + " 備餐完成 → " + ansi::kPrice + "q" + ansi::kReset + " 返回",
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("  " + std::string(ansi::kGreen) + "Step 3" + ansi::kReset + "  主選單按 " + ansi::kBold + "3" + ansi::kReset +
                            " 進外送員 → 輸入 " + ansi::kPrice + "a 1" + ansi::kReset + " 接單 → 連輸三次 " + ansi::kPrice + "n 1" + ansi::kReset + " 送到客戶手上！",
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("  " + std::string(ansi::kSnowIce) + "Step 4" + ansi::kReset + "  回買家端按 " + ansi::kPrice + "o" + ansi::kReset +
                            " 可看到進度條全滿「已完成」；重開程式資料也會自動保留！",
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxDivider(innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(std::string(ansi::kMuted) + "  預設展示帳號：" + ansi::kText + "buyer / seller / driver" +
                            ansi::kMuted + "（密碼皆為 " + ansi::kText + "1234" + ansi::kMuted + "）｜按 " +
                            ansi::kSnowIce + "*" + ansi::kMuted + " 切換聖誕雪景" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxBottom(innerW, ansi::kBorderCart) << "\n\n";
        } else if (page == 1) {
            frame << boxTop(std::string(ansi::kBadgeBlue) + ansi::kBold + " GUIDE 2 " + ansi::kReset +
                            ansi::kAccent + " 買家端教學（點餐・篩選・結帳）" + ansi::kReset,
                            innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(std::string(ansi::kMuted) + padRight("指令格式", 12) + padRight("輸入範例", 18) + "效果說明" + ansi::kReset,
                            innerW, ansi::kBorderAccent) << '\n';
            frame << boxDivider(innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("a 編號 量 備註", "a 1 2 少冰", "加入餐點到購物車（數量預設 1、備註可省略）"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("m 編號 量", "m 1 3", "修改購物車品項數量（輸入 0 代表移除）"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("r 編號", "r 1", "從購物車移除指定品項（多筆備註可加備註文字）"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("x", "x", "清空整個購物車"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("i 編號", "i 1", "查看餐點分類、素食／辣度標籤與過敏原資訊"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("f 關鍵字", "f soy / f 素", "搜尋名稱、分類、素／辣或過敏原（單獨 f 清除）"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("z", "z", "切換菜單排序（預設 → 價格低→高 → 高→低 → 名稱）"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("p 目標金額", "p 200", "計算差多少達門檻，並推薦最多 3 項湊單餐點"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("s / v / g / l", "s 2", "s 切換店家｜v 收藏｜g 隨機選店｜l 再點上次訂單"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("o", "o", "查看訂單進度條、消費統計，可輸入 c <序號> 取消待確認單"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("c", "c", "送出訂單結帳（建立後可切到賣家端 [2] 接單）"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxBottom(innerW, ansi::kBorderAccent) << "\n\n";
        } else if (page == 2) {
            frame << boxTop(std::string(ansi::kBadgeAmber) + ansi::kBold + " GUIDE 3 " + ansi::kReset +
                            ansi::kPrice + " 賣家端教學（接單・菜單管理・營收）" + ansi::kReset,
                            innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(std::string(ansi::kMuted) + padRight("指令格式", 12) + padRight("輸入範例", 18) + "效果說明" + ansi::kReset,
                            innerW, ansi::kBorderAmber) << '\n';
            frame << boxDivider(innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("y 單號", "y 1", "接受訂單（待確認 ──▶ 備餐中）"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("n 單號", "n 1", "拒絕訂單（訂單與外送紀錄同步取消）"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("d 單號", "d 1", "備餐完成（備餐中 ──▶ 等待外送員接單）"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("f / i 單號", "i 1", "f 切換「只看進行中／全部」｜i 看訂單完整明細"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxDivider(innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("a", "a", "新增商品（依序輸入名稱與單價）"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("e 編號", "e 1", "修改商品名稱與單價（按 Enter 保留原值）"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("m 編號", "m 1", "編輯商品屬性：分類、素食(y/n)、辣度與過敏原"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("u / x 編號", "u 1 / x 1", "u 切換上架／下架｜x 永久刪除商品"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("p 百分比", "p 10 / p -10", "全店批次調價（+10% 漲價、-10% 折扣）"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("t / w / s / k", "k", "t 開關店｜w 改店資訊｜s 切分店｜k 營收與熱銷報表"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxBottom(innerW, ansi::kBorderAmber) << "\n\n";
        } else {
            frame << boxTop(std::string(ansi::kBadgeGreen) + ansi::kBold + " GUIDE 4 " + ansi::kReset +
                            ansi::kGreen + " 外送員端教學（接單・循序配送・收益）" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("  " + std::string(ansi::kMuted) + "配送狀態機（嚴格依序推進，不可跳步或倒退）：" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("  " + std::string(ansi::kAccent) + "待接單" + ansi::kReset + " ─(a 1)─▶ " +
                            ansi::kPrice + "已接單" + ansi::kReset + " ─(p 1)─▶ " +
                            ansi::kAccent + "已取餐" + ansi::kReset + " ─(g 1)─▶ " +
                            ansi::kSnowIce + "配送中" + ansi::kReset + " ─(d 1)─▶ " +
                            ansi::kGreen + ansi::kBold + "已送達" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxDivider(innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(std::string(ansi::kMuted) + padRight("指令格式", 12) + padRight("輸入範例", 18) + "效果說明" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxDivider(innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(cmdLine("a 編號", "a 1", "從左側「待接訂單池」接取訂單（防重複接單）"), innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(cmdLine("n 單號", "n 1", "★ 推薦！自動推進到下一步（取餐 → 配送 → 送達）"), innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(cmdLine("p / g / d", "p 1", "手動指定狀態：p 已取餐｜g 配送中｜d 已送達"), innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(cmdLine("x 單號", "x 1", "取餐前棄單（將訂單退回待接池；取餐後不可棄單）"), innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(cmdLine("i 單號", "i 1", "查看店家名稱、取餐地址、餐點與預估外送費"), innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(cmdLine("z / f / k", "k", "z 排序待接單｜f 篩選進行中｜k 查看收益統計報表"), innerW, ansi::kBorderCart) << '\n';
            frame << boxBottom(innerW, ansi::kBorderCart) << "\n\n";
        }

        frame << renderSnowGround(kTotalW) << '\n';
        frame << " "
              << keycap("1-4", "跳頁")
              << keycap("b", "上一頁")
              << keycap("Enter / n", page + 1 < kPageCount ? "下一頁" : "完成返回")
              << keycap("q", "離開教學") << "\n\n"
              << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

        std::cout << frame.str() << std::flush;
        std::string line;
        if (!std::getline(std::cin, line)) {
            return;
        }
        const std::string cmd = toLowerAscii(trim(stripCr(line)));
        if (cmd == "q" || cmd == "quit") {
            return;
        } else if (cmd == "b" || cmd == "prev") {
            page = std::max(0, page - 1);
        } else if (cmd == "1" || cmd == "2" || cmd == "3" || cmd == "4") {
            page = (cmd[0] - '1');
        } else {
            if (page + 1 < kPageCount) {
                ++page;
            } else {
                return;
            }
        }
    }
}

std::string buildMainMenuScreen(const User& activeBuyer,
                                const User& activeSeller,
                                const User& activeDriver,
                                const std::vector<Shop>& shops,
                                const std::vector<Product>& products,
                                const std::vector<Order>& orders,
                                const std::string& status,
                                StatusKind statusKind) {
    const std::size_t openShopCount = getOpenShops(shops).size();
    std::size_t availProdCount = 0;
    for (const auto& p : products) {
        if (p.isAvailable) ++availProdCount;
    }
    int pendingOrders = 0;
    int waitingDriverOrders = 0;
    int activeOrders = 0;
    for (const auto& o : orders) {
        if (o.status == OrderStatus::PendingSeller) ++pendingOrders;
        if (o.status == OrderStatus::WaitingDriver) ++waitingDriverOrders;
        if (o.status != OrderStatus::Completed && o.status != OrderStatus::Cancelled) ++activeOrders;
    }

    std::ostringstream frame;
    frame << renderBanner("C++23 ANSI TUI  •  主選單", "訂單: " + std::to_string(orders.size()) +
                          "  •  待確認: " + std::to_string(pendingOrders) +
                          "  •  待取餐: " + std::to_string(waitingDriverOrders));

    const int innerW = kTotalW - 2;
    std::vector<std::string> left;
    left.push_back(boxTop(std::string(ansi::kBadgeBlue) + ansi::kBold + " ROLES " + ansi::kReset +
                          ansi::kAccent + " 選擇操作模式" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kAccent) + ansi::kBold + "[ 1] " + ansi::kReset +
                          ansi::kText + "買家端  " + ansi::kReset +
                          ansi::kMuted + "瀏覽菜單、購物車、結帳（" + activeBuyer.username + "）" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kPrice) + ansi::kBold + "[ 2] " + ansi::kReset +
                          ansi::kText + "賣家端  " + ansi::kReset +
                          ansi::kMuted + "開關店、管理商品與接單（" + activeSeller.username + "）" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow("", kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kSnowIce) + ansi::kBold + "[ 3] " + ansi::kReset +
                          ansi::kText + "外送員  " + ansi::kReset +
                          ansi::kMuted + "接單、取餐、配送與收益（" + activeDriver.username + "）" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxDivider(kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kGreen) + ansi::kBold + "[ 4] " + ansi::kReset +
                          ansi::kText + "帳號登入  " + ansi::kReset +
                          ansi::kMuted + "切換買家／賣家／外送員帳號" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kGreen) + ansi::kBold + "[ 5] " + ansi::kReset +
                          ansi::kText + "註冊新帳號" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kSnowIce) + ansi::kBold + "[ *] " + ansi::kReset +
                          ansi::kText + "聖誕雪景  " + ansi::kReset +
                          ansi::kMuted + "切換飄雪／暴風雪／關閉" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxRow(std::string(ansi::kGreen) + ansi::kBold + "[ h] " + ansi::kReset +
                          ansi::kText + "使用教學  " + ansi::kReset +
                          ansi::kMuted + "30秒快速上手・完整三角色流程" + ansi::kReset,
                          kLeftW, ansi::kBorderAccent));
    left.push_back(boxBottom(kLeftW, ansi::kBorderAccent));

    std::vector<std::string> right;
    right.push_back(boxTop(std::string(ansi::kBadgeGreen) + ansi::kBold + " LIVE " + ansi::kReset +
                           ansi::kGreen + " 即時系統狀態" + ansi::kReset,
                           kRightW, ansi::kBorderCart));
    right.push_back(boxRow("", kRightW, ansi::kBorderCart));
    right.push_back(boxRow(std::string(ansi::kMuted) + "營業中店家    " + ansi::kReset +
                           ansi::kGreen + ansi::kBold + std::to_string(openShopCount) +
                           ansi::kMuted + " / " + std::to_string(shops.size()) + " 家" + ansi::kReset,
                           kRightW, ansi::kBorderCart));
    right.push_back(boxRow(std::string(ansi::kMuted) + "上架餐點數    " + ansi::kReset +
                           ansi::kText + ansi::kBold + std::to_string(availProdCount) +
                           ansi::kMuted + " / " + std::to_string(products.size()) + " 項" + ansi::kReset,
                           kRightW, ansi::kBorderCart));
    right.push_back(boxRow(std::string(ansi::kMuted) + "進行中訂單    " + ansi::kReset +
                           ansi::kAccent + ansi::kBold + std::to_string(activeOrders) + " 筆" + ansi::kReset,
                           kRightW, ansi::kBorderCart));
    right.push_back(boxRow(std::string(ansi::kMuted) + "待賣家確認    " + ansi::kReset +
                           (pendingOrders > 0 ? ansi::kPrice : ansi::kMuted) + ansi::kBold +
                           std::to_string(pendingOrders) + " 筆" + ansi::kReset,
                           kRightW, ansi::kBorderCart));
    right.push_back(boxRow(std::string(ansi::kMuted) + "待外送接單    " + ansi::kReset +
                           (waitingDriverOrders > 0 ? ansi::kGreen : ansi::kMuted) + ansi::kBold +
                           std::to_string(waitingDriverOrders) + " 筆" + ansi::kReset,
                           kRightW, ansi::kBorderCart));
    right.push_back(boxRow(std::string(ansi::kMuted) + "聖誕雪景      " + ansi::kReset +
                           ansi::kSnowIce + ansi::kBold + snowModeLabel(currentSnowMode()) + ansi::kReset,
                           kRightW, ansi::kBorderCart));
    right.push_back(boxDivider(kRightW, ansi::kBorderCart));
    {
        const int t = snowTick();
        const char* o1 = (t % 2 == 0) ? ansi::kXmasRed : ansi::kXmasGold;
        const char* o2 = (t % 2 == 0) ? ansi::kXmasGold : ansi::kSnowIce;
        const char* star = (t % 2 == 0) ? ansi::kXmasGold : ansi::kSnowBright;
        // Pure 1-cell ASCII tree so alignment is strictly straight on every terminal.
        right.push_back(boxRow(std::string("   ") + star + ansi::kBold + "*" + ansi::kReset + "     " +
                               ansi::kMuted + "聖誕限定自動下雪版" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string("  ") + ansi::kXmasGreen + "/" + o1 + "o" + ansi::kXmasGreen + "\\" + ansi::kReset + "    " +
                               ansi::kMuted + "免按 Enter 自動飄雪" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string(" ") + ansi::kXmasGreen + "/" + o2 + "*" + ansi::kXmasGreen + "+" + o1 + "o" + ansi::kXmasGreen + "\\" + ansi::kReset + "   " +
                               ansi::kMuted + "輸入 * 切換飄雪／暴風雪" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
        right.push_back(boxRow(std::string("  ") + ansi::kPrice + "|#|" + ansi::kReset + "    " +
                               ansi::kMuted + "三個角色共用即時訂單資料" + ansi::kReset,
                               kRightW, ansi::kBorderCart));
    }
    right.push_back(boxBottom(kRightW, ansi::kBorderCart));

    (void)innerW;
    renderSideBySide(frame, left, right);
    frame << '\n' << renderStatusBox(status, statusKind);
    frame << renderSnowGround(kTotalW) << '\n';

    frame << " "
          << keycap("1", "買家點餐")
          << keycap("2", "賣家後台")
          << keycap("3", "外送員")
          << keycap("4", "登入")
          << keycap("5", "註冊")
          << keycap("h", "教學")
          << keycap("*", "雪景")
          << keycap("q", "離開") << "\n\n"
          << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

    return frame.str();
}

} // namespace

// ============================================================================
// Public Interface (include/ui.hpp)
// ============================================================================

std::string readLineTrimmed(const std::string& prompt) {
    std::cout << prompt << std::flush;
    std::string line;
    if (!std::getline(std::cin, line)) {
        return "";
    }
    return trim(stripCr(line));
}

bool readIntInRange(const std::string& prompt, int minVal, int maxVal, int& outVal) {
    if (minVal > maxVal) {
        return false;
    }
    constexpr int kMaxAttempts = 5;
    for (int attempt = 0; attempt < kMaxAttempts; ++attempt) {
        std::cout << prompt << std::flush;
        std::string line;
        if (!std::getline(std::cin, line)) {
            return false;
        }
        const std::string raw = trim(stripCr(line));
        const std::string lower = toLowerAscii(raw);
        if (lower == "q" || lower == "cancel") {
            return false;
        }
        int parsed = 0;
        if (parseInt(raw, parsed) && parsed >= minVal && parsed <= maxVal) {
            outVal = parsed;
            return true;
        }
        std::cout << ansi::kRed << "✖ 請輸入 " << minVal << " 到 " << maxVal
                  << " 之間的整數（或輸入 q 取消）\n" << ansi::kReset;
    }
    return false;
}

bool loginFlow(const std::vector<User>& users, User& outLoggedInUser) {
    std::cout << renderBanner("帳號登入", "Login");
    const std::string username = readLineTrimmed(std::string(ansi::kAccent) + "❯ 帳號: " + ansi::kReset);
    const std::string password = readLineTrimmed(std::string(ansi::kAccent) + "❯ 密碼: " + ansi::kReset);
    for (const auto& u : users) {
        if (u.username == username && u.password == password) {
            outLoggedInUser = u;
            return true;
        }
    }
    return false;
}

bool registerFlow(std::vector<User>& users, User& outNewUser) {
    std::cout << renderBanner("註冊帳號", "Register");
    const std::string username = readLineTrimmed(std::string(ansi::kAccent) + "❯ 新帳號: " + ansi::kReset);
    if (username.empty()) {
        return false;
    }
    for (const auto& u : users) {
        if (u.username == username) {
            return false;
        }
    }
    const std::string password = readLineTrimmed(std::string(ansi::kAccent) + "❯ 密碼: " + ansi::kReset);
    if (password.empty()) {
        return false;
    }
    int roleChoice = 1;
    if (!readIntInRange("選擇角色 [1] 買家  [2] 賣家  [3] 外送員: ", 1, 3, roleChoice)) {
        return false;
    }
    Role role = Role::Buyer;
    if (roleChoice == 2) role = Role::Seller;
    if (roleChoice == 3) role = Role::Driver;

    std::vector<std::string> ids;
    ids.reserve(users.size());
    for (const auto& u : users) {
        ids.push_back(u.userId);
    }
    outNewUser = User{Storage::nextId("U", ids), username, password, role};
    users.push_back(outNewUser);
    return true;
}

void runBuyerMenu(const User& currentUser,
                  BuyerPreferences& prefs,
                  std::vector<Shop>& shops,
                  std::vector<Product>& products,
                  std::vector<Order>& orders,
                  std::vector<Delivery>& deliveries) {
    std::vector<Shop> openShops = getOpenShops(shops);
    if (openShops.empty()) {
        std::cout << renderBanner("買家點餐", currentUser.username)
                  << renderStatusBox("目前沒有營業中的店家，請等待賣家開店。", StatusKind::Info)
                  << " " << keycap("Enter", "返回主選單") << "\n\n"
                  << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset << std::flush;
        std::string dummy;
        std::getline(std::cin, dummy);
        return;
    }

    std::size_t currentShopIdx = 0;
    Cart cart;
    std::string filter;
    int sortMode = 0; // 0: default, 1: PriceAsc, 2: PriceDesc, 3: NameAsc
    std::string status = "歡迎！先輸入 a 1 1 加入餐點，選好後輸入 c 結帳（輸入 h 看完整教學）";
    StatusKind statusKind = StatusKind::Ok;

    while (true) {
        // Refresh open shops so Seller opening/closing a shop reflects live.
        const std::string activeShopId = openShops[currentShopIdx].shopId;
        openShops = getOpenShops(shops);
        if (openShops.empty()) {
            break;
        }
        auto sit = std::find_if(openShops.begin(), openShops.end(),
                                [&](const Shop& s) { return s.shopId == activeShopId; });
        currentShopIdx = (sit != openShops.end())
                             ? static_cast<std::size_t>(std::distance(openShops.begin(), sit))
                             : 0;

        const Shop& currentShop = openShops[currentShopIdx];
        std::vector<Product> shopMenu = getAvailableProductsByShop(products, currentShop.shopId);
        if (sortMode == 1) {
            shopMenu = sortProducts(shopMenu, ProductSortOrder::PriceAsc);
        } else if (sortMode == 2) {
            shopMenu = sortProducts(shopMenu, ProductSortOrder::PriceDesc);
        } else if (sortMode == 3) {
            shopMenu = sortProducts(shopMenu, ProductSortOrder::NameAsc);
        }
        const int myOrderCount = static_cast<int>(getOrdersByBuyer(orders, currentUser.userId).size());

        {
            std::lock_guard<std::mutex> ioLock(consoleMutex());
            std::cout << buildOrderScreen(currentUser, prefs, currentShop, currentShopIdx, openShops.size(),
                                          shopMenu, cart, status, statusKind, myOrderCount, filter)
                      << std::flush;
        }

        std::string line;
        {
            ScopedSnowAnimator animator(kTotalW, false);
            if (!std::getline(std::cin, line)) {
                break;
            }
        }
        line = stripCr(line);
        std::istringstream iss(line);
        std::string cmd;
        if (!(iss >> cmd)) {
            continue;
        }
        cmd = toLowerAscii(cmd);

        statusKind = StatusKind::Ok;

        if (cmd == "q" || cmd == "quit" || cmd == "b") {
            break;
        } else if (cmd == "h" || cmd == "help" || cmd == "?") {
            runTutorialFlow(1);
            status = "已返回點餐畫面（試試看輸入 a 1 2 少冰 加入購物車）";
            statusKind = StatusKind::Info;
        } else if (cmd == "s" || cmd == "shop") {
            std::string arg;
            std::string extra;
            iss >> arg >> extra;
            if (!arg.empty()) {
                int target = 0;
                if (!extra.empty() || !parseInt(arg, target) ||
                    target < 1 || target > static_cast<int>(openShops.size())) {
                    status = "格式錯誤，請輸入 s（開啟選單）或 s <1-" +
                             std::to_string(openShops.size()) + ">";
                    statusKind = StatusKind::Error;
                    continue;
                }
                const std::size_t nextIdx = static_cast<std::size_t>(target - 1);
                if (nextIdx != currentShopIdx) {
                    const bool cleared = !cart.empty() && cart.shopId != openShops[nextIdx].shopId;
                    if (cleared) clearCart(cart);
                    currentShopIdx = nextIdx;
                    filter.clear();
                    status = "已切換至「" + openShops[currentShopIdx].name + "」" +
                             (cleared ? "（已清空原店家購物車）" : "");
                } else {
                    status = "目前已在「" + openShops[currentShopIdx].name + "」";
                    statusKind = StatusKind::Info;
                }
            } else {
                const std::size_t prevIdx = currentShopIdx;
                currentShopIdx = runShopSelector(openShops, products, prefs, currentShopIdx, cart, status, statusKind);
                if (currentShopIdx != prevIdx) {
                    filter.clear();
                }
            }
        } else if (cmd == "v" || cmd == "fav") {
            bool isNowFav = false;
            std::string errMsg;
            if (!toggleFavoriteShop(prefs, currentShop.shopId, isNowFav, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
            } else {
                status = isNowFav
                             ? ("已將「" + currentShop.name + "」加入收藏 ★")
                             : ("已取消收藏「" + currentShop.name + "」");
            }
        } else if (cmd == "g" || cmd == "random") {
            Shop picked;
            std::string errMsg;
            if (!pickRandomOpenShop(shops, picked, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
            } else {
                auto pit = std::find_if(openShops.begin(), openShops.end(),
                                        [&](const Shop& s) { return s.shopId == picked.shopId; });
                if (pit != openShops.end()) {
                    const std::size_t nextIdx = static_cast<std::size_t>(std::distance(openShops.begin(), pit));
                    const bool cleared = !cart.empty() && cart.shopId != picked.shopId;
                    if (cleared) clearCart(cart);
                    currentShopIdx = nextIdx;
                    filter.clear();
                    status = "隨機抽選到「" + picked.name + "」！" +
                             (cleared ? "（已清空原店家購物車）" : "");
                }
            }
        } else if (cmd == "l" || cmd == "reorder") {
            int added = 0;
            std::string errMsg;
            Cart nextCart = cart;
            if (!reorderLastOrder(currentUser.userId, orders, shops, products, nextCart, added, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
            } else {
                bool clamped = false;
                for (auto& ci : nextCart.items) {
                    if (ci.quantity > kMaxQty) {
                        ci.quantity = kMaxQty;
                        clamped = true;
                    }
                }
                cart = std::move(nextCart);
                auto pit = std::find_if(openShops.begin(), openShops.end(),
                                        [&](const Shop& s) { return s.shopId == cart.shopId; });
                if (pit != openShops.end()) {
                    currentShopIdx = static_cast<std::size_t>(std::distance(openShops.begin(), pit));
                    filter.clear();
                }
                status = "已照上次訂單加入 " + std::to_string(added) + " 項餐點到購物車！" +
                         (clamped ? ("（部分品項已限制為上限 " + std::to_string(kMaxQty) + " 份）") : "");
            }
        } else if (cmd == "z" || cmd == "sort") {
            sortMode = (sortMode + 1) % 4;
            const char* modeNames[] = {"預設順序", "價格由低到高", "價格由高到低", "名稱排序"};
            status = std::string("菜單排序已切換為「") + modeNames[sortMode] + "」";
            statusKind = StatusKind::Info;
        } else if (cmd == "o" || cmd == "orders") {
            showOrderHistory(currentUser, shops, orders, deliveries);
            status = "已返回點餐畫面";
            statusKind = StatusKind::Info;
        } else if (cmd == "a") {
            std::string idToken;
            std::string qtyToken;
            iss >> idToken >> qtyToken;
            std::string note;
            std::getline(iss, note);
            note = trim(note);

            int idx = 0;
            int qty = 1;
            const bool qtyOk = qtyToken.empty() || parseInt(qtyToken, qty);
            if (!parseInt(idToken, idx) || !qtyOk || qty <= 0 || qty > kMaxQty) {
                status = "格式錯誤，請輸入: a <編號> [數量 1-" + std::to_string(kMaxQty) + "] [備註]";
                statusKind = StatusKind::Error;
                continue;
            }
            if (shopMenu.empty()) {
                status = "目前此店家沒有上架餐點";
                statusKind = StatusKind::Error;
                continue;
            }
            if (idx < 1 || idx > static_cast<int>(shopMenu.size())) {
                status = "找不到編號 " + std::to_string(idx) + " 的餐點（範圍 1-" +
                         std::to_string(shopMenu.size()) + "）";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& p = shopMenu[static_cast<std::size_t>(idx - 1)];
            int existingQty = 0;
            for (const auto& ci : cart.items) {
                if (ci.productId == p.productId && ci.note == note) {
                    existingQty = ci.quantity;
                    break;
                }
            }
            if (qty > kMaxQty - existingQty) {
                status = "單品數量上限為 " + std::to_string(kMaxQty) + " 份（目前已有 " +
                         std::to_string(existingQty) + " 份）";
                statusKind = StatusKind::Error;
                continue;
            }
            std::string errMsg;
            if (!addToCart(cart, p, qty, note, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "已加入「" + p.name + "」x" + std::to_string(qty) +
                     (note.empty() ? "" : ("（備註：" + note + "）"));
        } else if (cmd == "m") {
            std::string idToken;
            std::string qtyToken;
            iss >> idToken >> qtyToken;
            std::string note;
            std::getline(iss, note);
            note = trim(note);

            int idx = 0;
            int qty = 0;
            if (!parseInt(idToken, idx) || !parseInt(qtyToken, qty) ||
                qty < 0 || qty > kMaxQty) {
                status = "格式錯誤，請輸入: m <編號> <數量 0-" + std::to_string(kMaxQty) + "> [備註]（0 = 移除）";
                statusKind = StatusKind::Error;
                continue;
            }
            if (idx < 1 || idx > static_cast<int>(shopMenu.size())) {
                status = "找不到編號 " + std::to_string(idx) + " 的餐點";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& p = shopMenu[static_cast<std::size_t>(idx - 1)];
            std::string errMsg;
            const bool ok = note.empty()
                                ? updateCartQuantity(cart, p.productId, qty, errMsg)
                                : updateCartQuantity(cart, p.productId, note, qty, errMsg);
            if (!ok) {
                int matchCount = 0;
                for (const auto& ci : cart.items) {
                    if (ci.productId == p.productId) ++matchCount;
                }
                status = errMsg;
                if (note.empty() && matchCount > 1) {
                    status += "\n提示：此品項有多筆不同備註，請輸入 m " + std::to_string(idx) + " " +
                              std::to_string(qty) + " <備註>";
                }
                statusKind = StatusKind::Error;
                continue;
            }
            const std::string noteTag = note.empty() ? "" : ("（備註：" + note + "）");
            status = (qty == 0)
                         ? ("已將「" + p.name + "」" + noteTag + "從購物車移除")
                         : ("已將「" + p.name + "」" + noteTag + "數量改為 " + std::to_string(qty));
        } else if (cmd == "r") {
            std::string idToken;
            iss >> idToken;
            std::string note;
            std::getline(iss, note);
            note = trim(note);

            int idx = 0;
            if (!parseInt(idToken, idx)) {
                status = "格式錯誤，請輸入: r <編號> [備註]";
                statusKind = StatusKind::Error;
                continue;
            }
            if (idx < 1 || idx > static_cast<int>(shopMenu.size())) {
                status = "找不到編號 " + std::to_string(idx) + " 的餐點";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& p = shopMenu[static_cast<std::size_t>(idx - 1)];
            std::string errMsg;
            const bool ok = note.empty()
                                ? removeFromCart(cart, p.productId, errMsg)
                                : removeFromCart(cart, p.productId, note, errMsg);
            if (!ok) {
                int matchCount = 0;
                for (const auto& ci : cart.items) {
                    if (ci.productId == p.productId) ++matchCount;
                }
                status = errMsg;
                if (note.empty() && matchCount > 1) {
                    status += "\n提示：此品項有多筆不同備註，請輸入 r " + std::to_string(idx) + " <備註>";
                }
                statusKind = StatusKind::Error;
                continue;
            }
            const std::string noteTag = note.empty() ? "" : ("（備註：" + note + "）");
            status = "已從購物車移除「" + p.name + "」" + noteTag;
        } else if (cmd == "i" || cmd == "info") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty()) {
                status = "格式錯誤，請輸入: i <編號>";
                statusKind = StatusKind::Error;
                continue;
            }
            if (idx < 1 || idx > static_cast<int>(shopMenu.size())) {
                status = "找不到編號 " + std::to_string(idx) + " 的餐點（範圍 1-" +
                         std::to_string(shopMenu.size()) + "）";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& p = shopMenu[static_cast<std::size_t>(idx - 1)];
            const auto& category = p.category.empty() ? currentShop.category : p.category;
            const std::string cat = category.empty() ? "精選" : category;
            const std::string vegText = p.isVegetarian ? "素食" : "素食未標示";
            const std::string spicyText = (p.spicyLevel <= 0)
                                              ? "不辣"
                                              : ("辣度 " + std::to_string(p.spicyLevel));
            const std::string allergenText = p.allergens.empty() ? "無標示" : p.allergens;
            status = "【" + p.name + "】" + formatMoney(p.price) +
                     "  ｜分類：" + cat + "  ｜" + vegText + "、" + spicyText +
                     "\n過敏原：" + allergenText + "  ｜商品編號：" + p.productId;
            statusKind = StatusKind::Info;
        } else if (cmd == "p" || cmd == "plan" || cmd == "addon") {
            std::string targetToken;
            std::string extra;
            iss >> targetToken >> extra;
            int targetThreshold = 0;
            if (!parseInt(targetToken, targetThreshold) || !extra.empty() || targetThreshold <= 0) {
                status = "格式錯誤，請輸入: p <目標金額>（例：p 200）";
                statusKind = StatusKind::Error;
                continue;
            }
            Cart queryCart = cart;
            if (queryCart.shopId.empty()) {
                queryCart.shopId = currentShop.shopId;
            }
            const AddOnRecommendation rec = suggestItemsForThreshold(queryCart, products, targetThreshold, 3);
            if (rec.thresholdReached) {
                status = "已達標！目前購物車 " + formatMoney(rec.currentTotal) +
                         " ≥ 目標 " + formatMoney(rec.targetThreshold);
                statusKind = StatusKind::Ok;
            } else {
                std::map<std::string, int> idToIndex;
                for (std::size_t mi = 0; mi < shopMenu.size(); ++mi) {
                    idToIndex[shopMenu[mi].productId] = static_cast<int>(mi + 1);
                }
                std::ostringstream msg;
                msg << "目前 " << formatMoney(rec.currentTotal)
                    << "，距離目標 " << formatMoney(rec.targetThreshold)
                    << " 還差 " << formatMoney(rec.amountNeeded) << "\n";
                if (rec.recommendedItems.empty()) {
                    msg << "目前此店家沒有可推薦的加購餐點";
                } else {
                    msg << "推薦湊單：";
                    for (std::size_t ri = 0; ri < rec.recommendedItems.size(); ++ri) {
                        if (ri > 0) msg << "、";
                        const auto& rp = rec.recommendedItems[ri];
                        const auto mit = idToIndex.find(rp.productId);
                        if (mit != idToIndex.end()) {
                            msg << "[" << mit->second << "] ";
                        }
                        msg << rp.name << " " << formatMoney(rp.price);
                    }
                }
                status = msg.str();
                statusKind = StatusKind::Info;
            }
        } else if (cmd == "x" || cmd == "clear") {
            if (cart.empty()) {
                status = "購物車已經是空的";
                statusKind = StatusKind::Info;
            } else {
                clearCart(cart);
                status = "已清空購物車";
            }
        } else if (cmd == "f") {
            std::string keyword;
            std::string extra;
            iss >> keyword >> extra;
            if (keyword.empty()) {
                filter.clear();
                status = "已清除篩選，顯示全部餐點";
                statusKind = StatusKind::Info;
            } else if (!extra.empty()) {
                status = "關鍵字請不要包含空白，例如: f 麵";
                statusKind = StatusKind::Error;
            } else if (visibleWidth(keyword) > kMaxFilterWidth) {
                status = "關鍵字太長了（最多約 " + std::to_string(kMaxFilterWidth / 2) + " 個中文字）";
                statusKind = StatusKind::Error;
            } else {
                const auto matchCount = std::count_if(
                    shopMenu.begin(), shopMenu.end(),
                    [&](const Product& p) { return matchesFilter(p, currentShop, keyword); });
                if (matchCount == 0) {
                    status = "找不到符合「" + keyword + "」的餐點，已保留原本的畫面";
                    statusKind = StatusKind::Error;
                } else {
                    filter = keyword;
                    status = "已篩選「" + keyword + "」，共 " + std::to_string(matchCount) + " 項";
                }
            }
        } else if (cmd == "c") {
            Order createdOrder;
            std::string errMsg;
            if (!checkoutCart(currentUser.userId, cart, orders, deliveries, createdOrder, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            const int fee = calculateDeliveryFee(createdOrder);
            const long long grandLL = static_cast<long long>(createdOrder.totalPrice) + static_cast<long long>(fee);
            const int grandTotal = static_cast<int>(std::min<long long>(grandLL, std::numeric_limits<int>::max()));
            status = "訂單 " + createdOrder.orderId + " 已送出！餐點 " + formatMoney(createdOrder.totalPrice) +
                     " ＋ 外送費 " + formatMoney(fee) + " ＝ 總計 " + formatMoney(grandTotal) +
                     "（按 q 回主選單 → 2 賣家接單）";
        } else {
            status = "未知指令：「" + cmd + "」，輸入 h 開啟使用教學";
            statusKind = StatusKind::Error;
        }
    }
}

void runSellerMenu(User& currentUser,
                   std::vector<Shop>& shops,
                   std::vector<Product>& products,
                   std::vector<Order>& orders,
                   std::vector<Delivery>& deliveries) {
    auto collectOwned = [&]() {
        std::vector<Shop*> owned;
        for (auto& s : shops) {
            if (s.sellerId == currentUser.userId) {
                owned.push_back(&s);
            }
        }
        return owned;
    };

    std::vector<Shop*> ownedShops = collectOwned();
    if (ownedShops.empty()) {
        if (!createShopForSeller(currentUser, shops)) {
            return;
        }
        ownedShops = collectOwned();
    }

    std::size_t currentShopIdx = 0;
    bool activeOrdersOnly = false;
    std::string status = "收到新訂單後：輸入 y 1 接單 → d 1 備餐完成（外送員即可接單）｜輸入 h 看完整教學";
    StatusKind statusKind = StatusKind::Ok;

    while (true) {
        ownedShops = collectOwned();
        if (ownedShops.empty()) {
            break;
        }
        if (currentShopIdx >= ownedShops.size()) {
            currentShopIdx = 0;
        }
        Shop& shop = *ownedShops[currentShopIdx];

        std::vector<Product*> shopProducts;
        for (auto& p : products) {
            if (p.shopId == shop.shopId) {
                shopProducts.push_back(&p);
            }
        }

        // Order list shown newest first for quick handling of incoming orders.
        std::vector<Order> allShopOrders = getOrdersByShop(orders, shop.shopId);
        std::reverse(allShopOrders.begin(), allShopOrders.end());

        std::vector<Order> visibleOrders;
        if (activeOrdersOnly) {
            for (const auto& o : allShopOrders) {
                if (o.status != OrderStatus::Completed && o.status != OrderStatus::Cancelled) {
                    visibleOrders.push_back(o);
                }
            }
        } else {
            visibleOrders = allShopOrders;
        }

        {
            std::lock_guard<std::mutex> ioLock(consoleMutex());
            std::cout << buildSellerScreen(currentUser, shop, currentShopIdx, ownedShops.size(),
                                           shopProducts, allShopOrders, visibleOrders, activeOrdersOnly,
                                           status, statusKind)
                      << std::flush;
        }

        std::string line;
        {
            ScopedSnowAnimator animator(kTotalW, false);
            if (!std::getline(std::cin, line)) {
                break;
            }
        }
        line = stripCr(line);
        std::istringstream iss(line);
        std::string cmd;
        if (!(iss >> cmd)) {
            continue;
        }
        cmd = toLowerAscii(cmd);
        statusKind = StatusKind::Ok;

        if (cmd == "q" || cmd == "quit" || cmd == "b") {
            break;
        } else if (cmd == "h" || cmd == "help" || cmd == "?") {
            runTutorialFlow(2);
            status = "已返回賣家後台（處理訂單：y 1 接單 → d 1 備餐完成）";
            statusKind = StatusKind::Info;
        } else if (cmd == "t") {
            toggleShopOpen(shop, !shop.isOpen);
            status = shop.isOpen
                         ? ("已將「" + shop.name + "」切換為營業中（買家可瀏覽下單）")
                         : ("已將「" + shop.name + "」暫停營業（已對買家隱藏）");
        } else if (cmd == "s" || cmd == "shop") {
            std::string arg;
            std::string extra;
            iss >> arg >> extra;
            if (!arg.empty()) {
                int target = 0;
                if (!extra.empty() || !parseInt(arg, target) ||
                    target < 1 || target > static_cast<int>(ownedShops.size())) {
                    status = "格式錯誤，請輸入 s 或 s <1-" + std::to_string(ownedShops.size()) + ">";
                    statusKind = StatusKind::Error;
                    continue;
                }
                currentShopIdx = static_cast<std::size_t>(target - 1);
                status = "已切換管理分店至「" + ownedShops[currentShopIdx]->name + "」";
            } else {
                currentShopIdx = runSellerShopSelector(ownedShops, products, orders, currentShopIdx, status, statusKind);
            }
        } else if (cmd == "a") {
            const std::string name = readLineTrimmed(std::string(ansi::kAccent) + "❯ 新商品名稱（Enter 取消）: " + ansi::kReset);
            if (name.empty()) {
                status = "已取消新增商品";
                statusKind = StatusKind::Info;
                continue;
            }
            const std::string priceRaw = readLineTrimmed(std::string(ansi::kAccent) + "❯ 商品單價: " + ansi::kReset);
            int price = 0;
            if (!parseInt(priceRaw, price)) {
                status = "單價必須為正整數";
                statusKind = StatusKind::Error;
                continue;
            }
            Product created;
            std::string errMsg;
            if (!addProduct(products, shop.shopId, name, price, created, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "已新增商品「" + created.name + "」" + formatMoney(created.price) +
                     "（" + created.productId + "）";
        } else if (cmd == "e") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty() ||
                idx < 1 || idx > static_cast<int>(shopProducts.size())) {
                status = "格式錯誤，請輸入: e <商品編號>";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& target = *shopProducts[static_cast<std::size_t>(idx - 1)];
            const std::string targetId = target.productId;
            const std::string oldName = target.name;
            const int oldPrice = target.price;

            const std::string newNameInput = readLineTrimmed(
                std::string(ansi::kAccent) + "❯ 新名稱（目前：" + oldName + "，Enter 保持不變）: " + ansi::kReset);
            const std::string newPriceInput = readLineTrimmed(
                std::string(ansi::kAccent) + "❯ 新單價（目前：" + std::to_string(oldPrice) + "，Enter 保持不變）: " + ansi::kReset);
            const std::string finalName = newNameInput.empty() ? oldName : newNameInput;
            int finalPrice = oldPrice;
            if (!newPriceInput.empty() && !parseInt(newPriceInput, finalPrice)) {
                status = "單價必須為正整數";
                statusKind = StatusKind::Error;
                continue;
            }
            std::string errMsg;
            if (!editProduct(products, targetId, finalName, finalPrice, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "已更新商品「" + finalName + "」" + formatMoney(finalPrice);
        } else if (cmd == "m") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty() ||
                idx < 1 || idx > static_cast<int>(shopProducts.size())) {
                status = "格式錯誤，請輸入: m <商品編號>";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& target = *shopProducts[static_cast<std::size_t>(idx - 1)];
            const std::string targetId = target.productId;
            const std::string targetName = target.name;
            const std::string oldCat = target.category;
            const bool oldVeg = target.isVegetarian;
            const int oldSpicy = target.spicyLevel;
            const std::string oldAllergens = target.allergens;

            const std::string catInput = readLineTrimmed(
                std::string(ansi::kAccent) + "❯ 分類（目前：" + (oldCat.empty() ? "未設定" : oldCat) +
                "，Enter 保持不變）: " + ansi::kReset);
            const std::string vegInput = toLowerAscii(readLineTrimmed(
                std::string(ansi::kAccent) + "❯ 素食（目前：" + (oldVeg ? "yes" : "no") +
                "，輸入 y/n，Enter 保持不變）: " + ansi::kReset));
            bool finalVeg = oldVeg;
            if (!vegInput.empty()) {
                if (vegInput == "y" || vegInput == "yes" || vegInput == "1" || vegInput == "素") {
                    finalVeg = true;
                } else if (vegInput == "n" || vegInput == "no" || vegInput == "0" || vegInput == "否") {
                    finalVeg = false;
                } else {
                    status = "素食選項格式錯誤，請輸入 y 或 n";
                    statusKind = StatusKind::Error;
                    continue;
                }
            }
            const std::string spicyInput = readLineTrimmed(
                std::string(ansi::kAccent) + "❯ 辣度（目前：" + std::to_string(oldSpicy) +
                "，0 以上整數，Enter 保持不變）: " + ansi::kReset);
            int finalSpicy = oldSpicy;
            if (!spicyInput.empty() && (!parseInt(spicyInput, finalSpicy) || finalSpicy < 0)) {
                status = "辣度必須為 0 以上的整數";
                statusKind = StatusKind::Error;
                continue;
            }
            const std::string allergenInput = readLineTrimmed(
                std::string(ansi::kAccent) + "❯ 過敏原（目前：" + (oldAllergens.empty() ? "無" : oldAllergens) +
                "，Enter 保持不變）: " + ansi::kReset);

            const std::string finalCat = catInput.empty() ? oldCat : catInput;
            const std::string finalAllergens = allergenInput.empty() ? oldAllergens : allergenInput;
            std::string errMsg;
            if (!updateProductMetadata(products, targetId, finalCat, finalVeg, finalSpicy, finalAllergens, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "已更新「" + targetName + "」屬性（分類：" + (finalCat.empty() ? "未設定" : finalCat) +
                     "｜" + (finalVeg ? "素" : "葷/未標") + "｜辣度 " + std::to_string(finalSpicy) +
                     "｜過敏原：" + (finalAllergens.empty() ? "無" : finalAllergens) + "）";
        } else if (cmd == "u") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty() ||
                idx < 1 || idx > static_cast<int>(shopProducts.size())) {
                status = "格式錯誤，請輸入: u <商品編號>";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& target = *shopProducts[static_cast<std::size_t>(idx - 1)];
            const bool nextAvail = !target.isAvailable;
            std::string errMsg;
            if (!setProductAvailability(products, target.productId, nextAvail, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "已將「" + target.name + "」設為" + (nextAvail ? "上架供應中" : "已下架");
        } else if (cmd == "x" || cmd == "del") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty() ||
                idx < 1 || idx > static_cast<int>(shopProducts.size())) {
                status = "格式錯誤，請輸入: x <商品編號>";
                statusKind = StatusKind::Error;
                continue;
            }
            const Product& target = *shopProducts[static_cast<std::size_t>(idx - 1)];
            const std::string targetId = target.productId;
            const std::string targetName = target.name;
            std::string errMsg;
            if (!deleteProduct(products, shop.shopId, targetId, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "已永久刪除商品「" + targetName + "」（" + targetId + "）";
        } else if (cmd == "w") {
            const std::string newNameInput = readLineTrimmed(
                std::string(ansi::kAccent) + "❯ 新店名（目前：" + shop.name + "，Enter 保持不變）: " + ansi::kReset);
            const std::string newAddrInput = readLineTrimmed(
                std::string(ansi::kAccent) + "❯ 新地址（目前：" + shop.address + "，Enter 保持不變）: " + ansi::kReset);
            const std::string finalName = newNameInput.empty() ? shop.name : newNameInput;
            const std::string finalAddr = newAddrInput.empty() ? shop.address : newAddrInput;
            std::string errMsg;
            if (!editShopInfo(shop, finalName, finalAddr, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "已更新店家資訊：「" + shop.name + "」" +
                     (shop.address.empty() ? "" : ("｜" + shop.address));
        } else if (cmd == "p" || cmd == "price") {
            std::string pctToken;
            std::string extra;
            iss >> pctToken >> extra;
            int delta = 0;
            if (!parseInt(pctToken, delta) || !extra.empty()) {
                status = "格式錯誤，請輸入: p <調整百分比>（例：p 10 漲價10%、p -10 折扣10%）";
                statusKind = StatusKind::Error;
                continue;
            }
            int updatedCount = 0;
            std::string errMsg;
            if (!adjustShopPricesByPercent(products, shop.shopId, delta, updatedCount, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "已將本店 " + std::to_string(updatedCount) + " 項商品價格調整 " +
                     (delta >= 0 ? ("+" + std::to_string(delta)) : std::to_string(delta)) + "%";
        } else if (cmd == "k" || cmd == "stats") {
            const SellerRevenueStats st = calculateShopRevenueStats(orders, shop.shopId);
            const int activeClamped = static_cast<int>(
                std::min<long long>(st.activeRevenue, std::numeric_limits<int>::max()));
            const int completedClamped = static_cast<int>(
                std::min<long long>(st.completedRevenue, std::numeric_limits<int>::max()));
            std::ostringstream report;
            report << "訂單總計 " << st.totalOrders << " 筆（待確認 " << st.pendingOrders
                   << "｜備餐 " << st.preparingOrders << "｜待取 " << st.waitingDriverOrders
                   << "｜完成 " << st.completedOrders << "｜取消 " << st.cancelledOrders << "）\n"
                   << "有效營收 " << formatMoney(activeClamped)
                   << "｜已完成營收 " << formatMoney(completedClamped)
                   << "｜平均客單價 " << formatMoney(st.averageOrderValue);
            if (!st.topProductName.empty()) {
                report << "｜熱銷：" << st.topProductName << " x" << st.topProductQuantity;
            }
            status = report.str();
            statusKind = StatusKind::Info;
        } else if (cmd == "f" || cmd == "filter") {
            activeOrdersOnly = !activeOrdersOnly;
            status = activeOrdersOnly
                         ? "訂單列表已切換為「僅顯示待處理／進行中訂單」"
                         : "訂單列表已切換為「顯示全部訂單」";
            statusKind = StatusKind::Info;
        } else if (cmd == "i" || cmd == "info") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty() ||
                idx < 1 || idx > static_cast<int>(visibleOrders.size())) {
                status = "格式錯誤，請輸入: i <訂單編號>";
                statusKind = StatusKind::Error;
                continue;
            }
            const Order& o = visibleOrders[static_cast<std::size_t>(idx - 1)];
            status = "訂單 " + o.orderId + "｜狀態：" + orderStatusLabelLong(o.status) +
                     "｜買家：" + o.buyerId + "｜時間：" + o.createdAt +
                     "｜總計：" + formatMoney(o.totalPrice) +
                     "\n餐點：" + summarizeOrderItems(o);
            statusKind = StatusKind::Info;
        } else if (cmd == "y" || cmd == "n" || cmd == "d") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty() ||
                idx < 1 || idx > static_cast<int>(visibleOrders.size())) {
                status = "格式錯誤，請輸入: " + cmd + " <訂單編號>";
                statusKind = StatusKind::Error;
                continue;
            }
            const std::string orderId = visibleOrders[static_cast<std::size_t>(idx - 1)].orderId;
            Order* mutOrder = findMutableOrder(orders, orderId);
            if (mutOrder == nullptr) {
                status = "找不到訂單 " + orderId;
                statusKind = StatusKind::Error;
                continue;
            }
            std::string errMsg;
            if (cmd == "y") {
                if (!acceptOrder(*mutOrder, errMsg)) {
                    status = errMsg;
                    statusKind = StatusKind::Error;
                } else {
                    status = "已接單 " + orderId + "，狀態更新為「備餐中」";
                }
            } else if (cmd == "n") {
                Delivery* mutDelivery = findMutableDelivery(deliveries, orderId);
                if (mutDelivery == nullptr) {
                    status = "找不到訂單 " + orderId + " 對應的外送紀錄";
                    statusKind = StatusKind::Error;
                } else if (!rejectOrder(*mutOrder, *mutDelivery, errMsg)) {
                    status = errMsg;
                    statusKind = StatusKind::Error;
                } else {
                    status = "已拒絕訂單 " + orderId + "（訂單與外送狀態皆已取消）";
                    statusKind = StatusKind::Info;
                }
            } else {
                if (!markReadyForDriver(*mutOrder, errMsg)) {
                    status = errMsg;
                    statusKind = StatusKind::Error;
                } else {
                    status = "訂單 " + orderId + " 備餐完成！狀態更新為「等待外送員」";
                }
            }
        } else {
            status = "未知指令：「" + cmd + "」，輸入 h 開啟使用教學";
            statusKind = StatusKind::Error;
        }
    }
}

void runDriverMenu(User& currentUser,
                   const std::vector<Shop>& shops,
                   std::vector<Order>& orders,
                   std::vector<Delivery>& deliveries) {
    DriverOrderSort sortOrder = DriverOrderSort::OldestFirst;
    bool activeOnly = true;
    std::string status = "接單後連輸三次 n 1 即可完成（取餐 → 配送 → 送達）｜輸入 h 看完整教學";
    StatusKind statusKind = StatusKind::Ok;

    while (true) {
        const std::vector<Order> poolOrders = sortAvailableOrdersForDriver(
            getAvailableOrdersForDriver(orders, deliveries), sortOrder);

        std::vector<Delivery> myDeliveries = activeOnly
                                                 ? getActiveDeliveriesByDriver(deliveries, currentUser.userId)
                                                 : getDeliveriesByDriver(deliveries, currentUser.userId);
        std::reverse(myDeliveries.begin(), myDeliveries.end()); // newest first

        const DriverEarningsStats stats = calculateDriverEarnings(orders, deliveries, currentUser.userId);

        {
            std::lock_guard<std::mutex> ioLock(consoleMutex());
            std::cout << buildDriverScreen(currentUser, shops, orders, poolOrders, myDeliveries,
                                           stats, sortOrder, activeOnly, status, statusKind)
                      << std::flush;
        }

        std::string line;
        {
            ScopedSnowAnimator animator(kTotalW, false);
            if (!std::getline(std::cin, line)) {
                break;
            }
        }
        line = stripCr(line);
        std::istringstream iss(line);
        std::string cmd;
        if (!(iss >> cmd)) {
            continue;
        }
        cmd = toLowerAscii(cmd);
        statusKind = StatusKind::Ok;

        if (cmd == "q" || cmd == "quit" || cmd == "b") {
            break;
        } else if (cmd == "h" || cmd == "help" || cmd == "?") {
            runTutorialFlow(3);
            status = "已返回派單中心（接單：a 1 → 推進進度：n 1）";
            statusKind = StatusKind::Info;
        } else if (cmd == "z" || cmd == "sort") {
            if (sortOrder == DriverOrderSort::OldestFirst) {
                sortOrder = DriverOrderSort::HighestFee;
                status = "待接訂單排序已切換為「外送費最高」";
            } else if (sortOrder == DriverOrderSort::HighestFee) {
                sortOrder = DriverOrderSort::HighestOrderTotal;
                status = "待接訂單排序已切換為「訂單金額最高」";
            } else {
                sortOrder = DriverOrderSort::OldestFirst;
                status = "待接訂單排序已切換為「最早優先」";
            }
            statusKind = StatusKind::Info;
        } else if (cmd == "f" || cmd == "filter") {
            activeOnly = !activeOnly;
            status = activeOnly
                         ? "右側任務列表已切換為「僅顯示進行中任務」"
                         : "右側任務列表已切換為「顯示全部歷史紀錄」";
            statusKind = StatusKind::Info;
        } else if (cmd == "k" || cmd == "stats") {
            const int earned = static_cast<int>(
                std::min<long long>(stats.totalEarnings, std::numeric_limits<int>::max()));
            const int pendingEarn = static_cast<int>(
                std::min<long long>(stats.estimatedActive, std::numeric_limits<int>::max()));
            std::ostringstream report;
            report << "累計接單 " << stats.totalAssigned << " 筆（進行中 " << stats.activeCount
                   << "｜已送達 " << stats.deliveredCount << "｜已取消 " << stats.cancelledCount << "）\n"
                   << "已入帳外送費 " << formatMoney(earned)
                   << "｜進行中預估 " << formatMoney(pendingEarn)
                   << "｜平均每單 " << formatMoney(stats.averageFee);
            status = report.str();
            statusKind = StatusKind::Info;
        } else if (cmd == "a") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty() ||
                idx < 1 || idx > static_cast<int>(poolOrders.size())) {
                status = poolOrders.empty()
                             ? "目前沒有可接的外送訂單"
                             : ("格式錯誤，請輸入: a <1-" + std::to_string(poolOrders.size()) + ">");
                statusKind = StatusKind::Error;
                continue;
            }
            const std::string orderId = poolOrders[static_cast<std::size_t>(idx - 1)].orderId;
            Order* mutOrder = findMutableOrder(orders, orderId);
            Delivery* mutDelivery = findMutableDelivery(deliveries, orderId);
            if (mutOrder == nullptr || mutDelivery == nullptr) {
                status = "找不到訂單 " + orderId + " 或其外送紀錄";
                statusKind = StatusKind::Error;
                continue;
            }
            std::string errMsg;
            if (!acceptDelivery(currentUser.userId, *mutOrder, *mutDelivery, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
                continue;
            }
            status = "已接單 " + orderId + "！預估外送費 " +
                     formatMoney(calculateDeliveryFee(*mutOrder)) + "（請前往店家取餐）";
        } else if (cmd == "p" || cmd == "g" || cmd == "s" || cmd == "d" || cmd == "n" || cmd == "x" || cmd == "i") {
            std::string idToken;
            std::string extra;
            iss >> idToken >> extra;
            int idx = 0;
            if (!parseInt(idToken, idx) || !extra.empty() ||
                idx < 1 || idx > static_cast<int>(myDeliveries.size())) {
                status = myDeliveries.empty()
                             ? "目前沒有可操作的配送任務"
                             : ("格式錯誤，請輸入: " + cmd + " <1-" + std::to_string(myDeliveries.size()) + ">");
                statusKind = StatusKind::Error;
                continue;
            }
            const std::string orderId = myDeliveries[static_cast<std::size_t>(idx - 1)].orderId;
            Order* mutOrder = findMutableOrder(orders, orderId);
            Delivery* mutDelivery = findMutableDelivery(deliveries, orderId);
            if (mutOrder == nullptr || mutDelivery == nullptr) {
                status = "找不到訂單 " + orderId + " 或其外送紀錄";
                statusKind = StatusKind::Error;
                continue;
            }

            if (cmd == "i") {
                std::string shopName = mutOrder->shopId;
                std::string shopAddr;
                for (const auto& s : shops) {
                    if (s.shopId == mutOrder->shopId) {
                        shopName = s.name;
                        shopAddr = s.address;
                        break;
                    }
                }
                status = "任務 " + mutDelivery->deliveryId + "（訂單 " + orderId + "）｜狀態：" +
                         deliveryStatusLabel(mutDelivery->deliveryStatus) +
                         "｜外送費：" + formatMoney(calculateDeliveryFee(*mutOrder)) +
                         "\n店家：" + shopName + (shopAddr.empty() ? "" : ("（" + shopAddr + "）")) +
                         "\n餐點：" + summarizeOrderItems(*mutOrder);
                statusKind = StatusKind::Info;
                continue;
            }

            std::string errMsg;
            if (cmd == "x") {
                if (!releaseDelivery(currentUser.userId, *mutOrder, *mutDelivery, errMsg)) {
                    status = errMsg;
                    statusKind = StatusKind::Error;
                } else {
                    status = "已釋出訂單 " + orderId + "，已退回待接外送池";
                    statusKind = StatusKind::Info;
                }
                continue;
            }

            DeliveryStatus targetStatus = DeliveryStatus::PickedUp;
            if (cmd == "p") {
                targetStatus = DeliveryStatus::PickedUp;
            } else if (cmd == "g" || cmd == "s") {
                targetStatus = DeliveryStatus::Delivering;
            } else if (cmd == "d") {
                targetStatus = DeliveryStatus::Delivered;
            } else { // "n": smart next-step advancement
                if (mutDelivery->deliveryStatus == DeliveryStatus::Assigned) {
                    targetStatus = DeliveryStatus::PickedUp;
                } else if (mutDelivery->deliveryStatus == DeliveryStatus::PickedUp) {
                    targetStatus = DeliveryStatus::Delivering;
                } else if (mutDelivery->deliveryStatus == DeliveryStatus::Delivering) {
                    targetStatus = DeliveryStatus::Delivered;
                } else {
                    status = "訂單 " + orderId + " 已結束，無法再推進狀態";
                    statusKind = StatusKind::Error;
                    continue;
                }
            }

            if (!updateDeliveryProgress(currentUser.userId, targetStatus, *mutOrder, *mutDelivery, errMsg)) {
                status = errMsg;
                statusKind = StatusKind::Error;
            } else if (targetStatus == DeliveryStatus::PickedUp) {
                status = "訂單 " + orderId + " 已取餐！輸入 g 或 n 開始配送";
            } else if (targetStatus == DeliveryStatus::Delivering) {
                status = "訂單 " + orderId + " 配送中！送達後輸入 d 或 n 完成任務";
            } else {
                status = "訂單 " + orderId + " 已送達完成！外送費 " +
                         formatMoney(calculateDeliveryFee(*mutOrder)) + " 已入帳";
            }
        } else {
            status = "未知指令：「" + cmd + "」，輸入 h 開啟使用教學";
            statusKind = StatusKind::Error;
        }
    }
}

bool runMainMenu(std::vector<User>& users,
                 std::vector<Shop>& shops,
                 std::vector<Product>& products,
                 std::vector<Order>& orders,
                 std::vector<Delivery>& deliveries,
                 std::map<std::string, BuyerPreferences>& buyerPreferences,
                 const std::function<bool(std::string&)>& saveChanges) {
    User activeBuyer{"U0001", "buyer", "1234", Role::Buyer};
    User activeSeller{"U0002", "seller", "1234", Role::Seller};
    User activeDriver{"U0003", "driver", "1234", Role::Driver};

    if (const User* u = findDefaultUserByRole(users, Role::Buyer)) activeBuyer = *u;
    if (const User* u = findDefaultUserByRole(users, Role::Seller)) activeSeller = *u;
    if (const User* u = findDefaultUserByRole(users, Role::Driver)) activeDriver = *u;

    const auto openBuyerMenu = [&] {
        auto& prefs = buyerPreferences[activeBuyer.userId];
        prefs.buyerId = activeBuyer.userId;
        runBuyerMenu(activeBuyer, prefs, shops, products, orders, deliveries);
    };

    ScopedAltScreen altScreen;

    std::string status = "❄ 第一次使用？輸入 h 看完整教學！快速體驗：1 買家下單 → 2 賣家接單 → 3 外送員送達";
    StatusKind statusKind = StatusKind::Ok;

    while (true) {
        const TerminalSize termSize = detectTerminalSize();
        if (isTerminalTooSmall(termSize)) {
            std::ostringstream warn;
            const int boxW = std::max(28, std::min(56, termSize.cols - 4));
            warn << ansi::kClear << '\n'
                 << boxTop(std::string(ansi::kBadgeRed) + ansi::kBold + " 視窗太小 " + ansi::kReset, boxW, ansi::kBorderAccent) << '\n'
                 << boxRow(std::string(ansi::kRed) + ansi::kBold + "版面太小，無法顯示完整介面" + ansi::kReset, boxW, ansi::kBorderAccent) << '\n'
                 << boxRow(std::string(ansi::kMuted) + "目前視窗：" + std::to_string(termSize.cols) + "x" +
                           std::to_string(termSize.rows) + "（最小需求 " + std::to_string(kMinCols) + "x" +
                           std::to_string(kMinRows) + "）" + ansi::kReset, boxW, ansi::kBorderAccent) << '\n'
                 << boxRow(std::string(ansi::kText) + "請放大終端機視窗後按 Enter 重試" + ansi::kReset, boxW, ansi::kBorderAccent) << '\n'
                 << boxBottom(boxW, ansi::kBorderAccent) << "\n\n"
                 << " " << keycap("Enter", "重新整理") << keycap("q", "離開") << "\n"
                 << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;
            {
                std::lock_guard<std::mutex> ioLock(consoleMutex());
                std::cout << warn.str() << std::flush;
            }
            std::string line;
            if (!std::getline(std::cin, line)) {
                break;
            }
            const std::string c = toLowerAscii(trim(stripCr(line)));
            if (c == "q" || c == "quit") {
                break;
            }
            continue;
        }

        {
            std::lock_guard<std::mutex> ioLock(consoleMutex());
            std::cout << buildMainMenuScreen(activeBuyer, activeSeller, activeDriver, shops, products, orders, status, statusKind)
                      << std::flush;
        }

        std::string line;
        {
            ScopedSnowAnimator animator(kTotalW, true);
            if (!std::getline(std::cin, line)) {
                break;
            }
        }
        const std::string cmd = toLowerAscii(trim(stripCr(line)));
        if (cmd.empty()) {
            continue;
        }

        bool checkpoint = false;
        statusKind = StatusKind::Info;
        if (cmd == "q" || cmd == "quit") {
            std::cout << ansi::kSnowIce << "❄ 感謝使用 NTU Food Delivery，祝你聖誕快樂 Merry Christmas! ❄\n" << ansi::kReset;
            break;
        } else if (cmd == "h" || cmd == "help" || cmd == "?") {
            runTutorialFlow(0);
            status = "已完成使用教學！按 1 買家點餐、2 賣家後台、3 外送員開始體驗";
            statusKind = StatusKind::Ok;
        } else if (cmd == "*" || cmd == "snow") {
            const SnowMode mode = currentSnowMode();
            SnowMode next = SnowMode::Gentle;
            if (mode == SnowMode::Gentle) {
                next = SnowMode::Blizzard;
            } else if (mode == SnowMode::Blizzard) {
                next = SnowMode::Off;
            } else {
                next = SnowMode::Gentle;
            }
            setSnowMode(next);
            status = std::string("聖誕雪景已切換為「") + snowModeLabel(next) + "」";
            statusKind = StatusKind::Ok;
        } else if (cmd == "1") {
            openBuyerMenu();
            status = "已從買家端返回主選單（資料已自動儲存）";
            checkpoint = true;
        } else if (cmd == "2") {
            runSellerMenu(activeSeller, shops, products, orders, deliveries);
            status = "已從賣家端返回主選單（資料已自動儲存）";
            checkpoint = true;
        } else if (cmd == "3") {
            runDriverMenu(activeDriver, shops, orders, deliveries);
            status = "已返回主選單";
            checkpoint = true;
        } else if (cmd == "4") {
            User loggedIn;
            if (!loginFlow(users, loggedIn)) {
                status = "帳號或密碼錯誤，請再試一次（預設帳號：buyer / seller，密碼：1234）";
                statusKind = StatusKind::Error;
            } else {
                status = "已登入 " + loggedIn.username + "（" + roleLabel(loggedIn.role) + "）";
                statusKind = StatusKind::Ok;
                if (loggedIn.role == Role::Buyer) {
                    activeBuyer = loggedIn;
                    openBuyerMenu();
                } else if (loggedIn.role == Role::Seller) {
                    activeSeller = loggedIn;
                    runSellerMenu(activeSeller, shops, products, orders, deliveries);
                } else {
                    activeDriver = loggedIn;
                    runDriverMenu(activeDriver, shops, orders, deliveries);
                }
                checkpoint = true;
            }
        } else if (cmd == "5") {
            User created;
            if (!registerFlow(users, created)) {
                status = "註冊未完成（帳號不可為空或重複、密碼不可為空）";
                statusKind = StatusKind::Error;
            } else {
                status = "已註冊並切換為 " + created.username + "（" + roleLabel(created.role) + "）";
                statusKind = StatusKind::Ok;
                if (created.role == Role::Buyer) activeBuyer = created;
                if (created.role == Role::Seller) activeSeller = created;
                if (created.role == Role::Driver) activeDriver = created;
                checkpoint = true;
            }
        } else {
            status = "未知選項：「" + cmd + "」，請輸入 1-5、h（教學）、*（雪景）或 q（離開）";
            statusKind = StatusKind::Error;
        }
        std::string error;
        if (checkpoint && !saveChanges(error)) {
            std::cerr << "儲存資料失敗：" << error << '\n';
            return false;
        }
    }
    return true;
}

} // namespace cpl::food
