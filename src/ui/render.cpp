#include "ui/detail.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <sstream>

namespace cpl::food::ui {

namespace {

std::atomic<SnowMode>& currentSnowModeAtomic() {
    static std::atomic<SnowMode> mode{SnowMode::Gentle};
    return mode;
}

std::atomic<int>& snowTickAtomic() {
    static std::atomic<int> tick{0};
    return tick;
}

} // namespace

SnowMode currentSnowMode() {
    return currentSnowModeAtomic().load(std::memory_order_relaxed);
}

void setSnowMode(SnowMode mode) {
    currentSnowModeAtomic().store(mode, std::memory_order_relaxed);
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
// Hash finalizer adapted from Chris Wellons' `lowbias32` (https://nullprogram.com/blog/2018/07/31/);
// spatial primes 73856093 and 19349663 from Teschner et al. (VMV 2003).
static std::uint32_t snowHash(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

static std::string renderSnowSkyRow(int row, int width, int tick, SnowMode mode) {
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
    const int normTick = ((tick % 1000) + 1000) % 1000;
    const int drift = ((normTick + row) % 4 < 2) ? 1 : -1;
    for (int c = 0; c < width; ++c) {
        // Shift coordinate upward with tick so flakes visually fall downward each frame.
        const std::uint32_t sx = static_cast<std::uint32_t>((c - normTick - drift + 2000) % 1000);
        const std::uint32_t sy = static_cast<std::uint32_t>((row - normTick + 2000) % 1000);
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

static std::string renderSnowSky(int rows, int width) {
    const SnowMode mode = currentSnowMode();
    const int tick = snowTick();
    std::ostringstream out;
    for (int r = 0; r < rows; ++r) {
        out << renderSnowSkyRow(r, width, tick, mode) << '\n';
    }
    return out.str();
}

static std::string renderChristmasLightsRow(int width, int tick) {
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

static std::string renderChristmasLights(int width) {
    return renderChristmasLightsRow(width, snowTick()) + '\n';
}

ScopedSnowAnimator::ScopedSnowAnimator(std::ostream& output, int width, bool animateTree)
    : output_(output), width_(width), animateTree_(animateTree) {
    if (&output_ != &std::cout || currentSnowMode() == SnowMode::Off) {
        return;
    }
    worker_ = std::thread([this] { run(); });
}

ScopedSnowAnimator::~ScopedSnowAnimator() {
    {
        std::lock_guard<std::mutex> lock(stateMtx_);
        stop_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void ScopedSnowAnimator::run() {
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
        // ESC 7 / ESC 8 save and restore the cursor everywhere. CSI s / CSI u are missing in some terminals,
        // which would leave the cursor in the snow while the user is typing.
        patch << "\x1b[?25l\x1b" "7"
              << "\x1b[1;1H" << renderSnowSkyRow(0, width_, t, activeMode)
              << "\x1b[2;1H" << renderSnowSkyRow(1, width_, t, activeMode)
              << "\x1b[4;1H" << renderChristmasLightsRow(width_, t);
        if (animateTree_) {
            const char* o1 = (t % 2 == 0) ? ansi::kXmasRed : ansi::kXmasGold;
            const char* o2 = (t % 2 == 0) ? ansi::kXmasGold : ansi::kSnowIce;
            const char* star = (t % 2 == 0) ? ansi::kXmasGold : ansi::kSnowBright;
            // Right box starts at col 55 (50+2 + 2 + 1), content starts at col 57.
            // Tree occupies rows 17..19 inside main menu LIVE box.
            patch << "\x1b[17;60H" << star << ansi::kBold << "*" << ansi::kReset
                  << "\x1b[18;59H" << ansi::kXmasGreen << "/" << o1 << "o" << ansi::kXmasGreen << "\\" << ansi::kReset
                  << "\x1b[19;58H" << ansi::kXmasGreen << "/" << o2 << "*" << ansi::kXmasGreen << "+" << o1 << "o" << ansi::kXmasGreen << "\\" << ansi::kReset;
        }
        patch << "\x1b" "8\x1b[?25h";
        lock.unlock();
        {
            std::lock_guard<std::mutex> ioLock(consoleMutex());
            output_ << patch.str() << std::flush;
        }
        lock.lock();
    }
}

std::string renderSnowGround(int width) {
    const SnowMode mode = currentSnowMode();
    const int tick = snowTick();
    constexpr int gWidth = 21; // " * Merry Christmas * "
    const int side = std::max(0, (width - gWidth) / 2);
    const int rightSide = std::max(0, width - gWidth - side);

    auto makeSide = [&](int len, int offset) {
        std::ostringstream s;
        static constexpr const char* kFlakes[] = {".", "*", " ", "+", " ", ".", " ", "'"};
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

namespace {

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

} // namespace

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

static std::string repeatStr(const std::string& unit, int count) {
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

void renderSideBySide(std::ostringstream& frame,
                      const std::vector<std::string>& left,
                      const std::vector<std::string>& right) {
    const SnowMode mode = currentSnowMode();
    const int tick = snowTick();
    const int normTick = ((tick % 1000) + 1000) % 1000;
    const std::string plainGap(static_cast<std::size_t>(kGap), ' ');
    const std::size_t maxRows = std::max(left.size(), right.size());
    const std::string leftBlank(static_cast<std::size_t>(kLeftW + 2), ' ');
    for (std::size_t i = 0; i < maxRows; ++i) {
        std::string gap = plainGap;
        if (mode != SnowMode::Off && kGap >= 2) {
            const std::uint32_t h = snowHash(static_cast<std::uint32_t>((static_cast<int>(i) + 17 - normTick + 2000) % 1000) * 2654435761u);
            const std::uint32_t thresh = (mode == SnowMode::Blizzard) ? 55u : 28u;
            if ((h % 100u) < thresh) {
                static constexpr const char* kFlakes[] = {"*", ".", "+", "o"};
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

} // namespace cpl::food::ui
