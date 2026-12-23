#pragma once

#include "domain/common.hpp"

#include <condition_variable>
#include <iosfwd>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace cpl::food::ui {

namespace ansi {
inline constexpr const char* kClear        = "\x1b[2J\x1b[H";
inline constexpr const char* kReset        = "\x1b[0m";
inline constexpr const char* kBold         = "\x1b[1m";
inline constexpr const char* kBorder       = "\x1b[38;2;115;145;168m";
inline constexpr const char* kBorderAccent = "\x1b[38;2;220;76;92m";
inline constexpr const char* kBorderCart   = "\x1b[38;2;74;190;120m";
inline constexpr const char* kBorderAmber  = "\x1b[38;2;242;196;94m";
inline constexpr const char* kMuted        = "\x1b[38;2;145;165;180m";
inline constexpr const char* kText         = "\x1b[38;2;238;244;252m";
inline constexpr const char* kAccent       = "\x1b[38;2;130;205;255m";
inline constexpr const char* kPrice        = "\x1b[38;2;250;204;90m";
inline constexpr const char* kGreen        = "\x1b[38;2;104;214;142m";
inline constexpr const char* kRed          = "\x1b[38;2;240;100;112m";
inline constexpr const char* kSnowBright   = "\x1b[38;2;240;248;255m";
inline constexpr const char* kSnowIce      = "\x1b[38;2;165;216;255m";
inline constexpr const char* kSnowDim      = "\x1b[38;2;115;148;178m";
inline constexpr const char* kXmasRed      = "\x1b[38;2;239;68;68m";
inline constexpr const char* kXmasGreen    = "\x1b[38;2;74;222;128m";
inline constexpr const char* kXmasGold     = "\x1b[38;2;250;204;21m";
inline constexpr const char* kBannerBg     = "\x1b[48;2;20;48;42m\x1b[38;2;248;250;252m";
inline constexpr const char* kBadgeBlue    = "\x1b[48;2;185;28;28m\x1b[38;2;255;255;255m";
inline constexpr const char* kBadgeGreen   = "\x1b[48;2;21;128;61m\x1b[38;2;255;255;255m";
inline constexpr const char* kBadgeAmber   = "\x1b[48;2;180;110;15m\x1b[38;2;255;255;255m";
inline constexpr const char* kBadgeRed     = "\x1b[48;2;153;27;27m\x1b[38;2;255;255;255m";
inline constexpr const char* kKeycap       = "\x1b[48;2;30;58;52m\x1b[38;2;240;248;255m";
} // namespace ansi

// Layout constants (single source of truth; total width = 50+2 + 2 + 38+2 = 94 cols).
inline constexpr int kLeftW          = 50;
inline constexpr int kRightW         = 38;
inline constexpr int kGap            = 2;
inline constexpr int kTotalW         = (kLeftW + 2) + kGap + (kRightW + 2);
enum class SnowMode {
    Gentle,
    Blizzard,
    Off
};

enum class StatusKind {
    Ok,
    Info,
    Error
};

// Rendering primitives shared by the role menus and the tutorial.
SnowMode currentSnowMode();
void setSnowMode(SnowMode mode);
int snowTick();
int advanceSnowTick();
std::mutex& consoleMutex();
const char* snowModeLabel(SnowMode mode);
std::string renderSnowGround(int width);

// Pure C++23 background animator that updates the snow sky (rows 1-2) and
// twinkling lights bar (row 4) while std::getline waits for user input.
// Only animates when writing to std::cout so unit tests using stringstreams stay deterministic.
class ScopedSnowAnimator {
public:
    ScopedSnowAnimator(std::ostream& output, int width, bool animateTree = false);
    ~ScopedSnowAnimator();

    ScopedSnowAnimator(const ScopedSnowAnimator&) = delete;
    ScopedSnowAnimator& operator=(const ScopedSnowAnimator&) = delete;

private:
    void run();

    std::ostream& output_;
    int width_;
    bool animateTree_;
    std::mutex stateMtx_;
    std::condition_variable cv_;
    bool stop_ = false;
    std::thread worker_;
};
int visibleWidth(const std::string& text);
std::string truncateToWidth(const std::string& text, int maxWidth);
std::string padRight(const std::string& text, int targetWidth);
std::string padLeft(const std::string& text, int targetWidth);
std::string formatMoney(int amount);
std::string formatIndexBracket(int index);
std::string boxTop(const std::string& title, int innerWidth, const char* borderColor);
std::string boxDivider(int innerWidth, const char* borderColor);
std::string boxBottom(int innerWidth, const char* borderColor);
std::string boxRow(const std::string& content, int innerWidth, const char* borderColor);
std::string renderBanner(const std::string& subtitle, const std::string& rightMeta);
std::string renderStatusBox(const std::string& status, StatusKind kind);
std::string keycap(const std::string& keys, const std::string& description);
void renderSideBySide(std::ostringstream& frame,
                      const std::vector<std::string>& left,
                      const std::vector<std::string>& right);

Order* findMutableOrder(std::vector<Order>& orders, const std::string& orderId);
Delivery* findMutableDelivery(std::vector<Delivery>& deliveries, const std::string& orderId);

std::string orderStatusLabel(OrderStatus status);
std::string orderStatusLabelLong(OrderStatus status);
const char* orderStatusColor(OrderStatus status);
std::string summarizeOrderItems(const Order& order);
std::string readLineTrimmed(std::istream& input, std::ostream& output, const std::string& prompt);

enum class TutorialPage { Overview, Buyer, Seller, Driver };

void runTutorialFlow(std::istream& input, std::ostream& output, TutorialPage startPage);

} // namespace cpl::food::ui
