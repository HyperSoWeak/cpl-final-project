#include "ui/map_view.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <queue>

namespace cpl::food::ui {

namespace {

// Length of one degree around latitude 25.02.
constexpr double kMetersPerLat = 110800.0;
constexpr double kMetersPerLng = 100900.0;

constexpr int kSub = 4; // colour samples per dot, on each axis
constexpr int kCellW = 2 * kSub;
constexpr int kCellH = 4 * kSub;
constexpr double kMaxStroke = 9.0; // in dots

constexpr Rgb kCity{22, 28, 43};
constexpr Rgb kCampus{22, 64, 52};
constexpr Rgb kGreen{32, 88, 62};
constexpr Rgb kPitch{52, 122, 80};
constexpr Rgb kWater{44, 118, 196};
constexpr Rgb kHouse{32, 40, 60};
constexpr Rgb kHall{88, 116, 114};
constexpr Rgb kAlley{58, 71, 104};
constexpr Rgb kCampusLane{62, 112, 78};
constexpr Rgb kWhite{255, 255, 255};
constexpr Rgb kInk{24, 24, 28};
constexpr Rgb kRider{255, 214, 64};

constexpr Rgb kAvenue{150, 206, 116};
constexpr Rgb kMajorRoad{226, 176, 92};
constexpr Rgb kRoute{255, 86, 120};
constexpr Rgb kTrail{255, 255, 255};

Rgb mix(Rgb a, Rgb b, double t) {
    const auto channel = [t](unsigned char x, unsigned char y) {
        return static_cast<unsigned char>(std::lround(x + (y - x) * t));
    };
    return {channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b)};
}

std::string encodeUtf8(char32_t c) {
    std::string out;
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c < 0x800) {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        out += static_cast<char>(0xE0 | (c >> 12));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (c >> 18));
        out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
    return out;
}

int charWidth(char32_t c) { return c >= 0x2E80 ? 2 : 1; }

int textWidth(const std::u32string& text) {
    int width = 0;
    for (const char32_t c : text) {
        width += charWidth(c);
    }
    return width;
}

bool insideFeature(const MapFeature& feature, Geo at) {
    bool inside = false;
    for (const auto& part : feature.parts) {
        for (std::size_t i = 1; i < part.size(); ++i) {
            const Geo a = part[i - 1];
            const Geo b = part[i];
            if ((a.lat <= at.lat) != (b.lat <= at.lat) &&
                at.lng < a.lng + (at.lat - a.lat) * (b.lng - a.lng) / (b.lat - a.lat)) {
                inside = !inside;
            }
        }
    }
    return inside;
}

} // namespace

std::vector<MapFeature> loadMapFeatures(const std::filesystem::path& path) {
    std::ifstream in(path);
    std::string header;
    if (!std::getline(in, header)) {
        return {};
    }
    std::vector<MapFeature> features;
    std::string kind;
    std::string name;
    std::size_t partCount = 0;
    while (in >> kind >> name >> partCount) {
        MapFeature feature{kind, name, {}};
        for (std::size_t i = 0; i < partCount; ++i) {
            std::size_t pointCount = 0;
            in >> pointCount;
            std::vector<Geo> points;
            Geo point;
            for (std::size_t j = 0; j < pointCount && in >> point.lat >> point.lng; ++j) {
                points.push_back(point);
            }
            if (!in || points.empty()) {
                return {};
            }
            feature.parts.push_back(std::move(points));
        }
        if (feature.parts.empty()) {
            return {};
        }
        features.push_back(std::move(feature));
    }
    return in.eof() ? features : std::vector<MapFeature>{};
}

double metersBetween(Geo a, Geo b) {
    return std::hypot((a.lat - b.lat) * kMetersPerLat, (a.lng - b.lng) * kMetersPerLng);
}

// Dijkstra over the street network.
std::vector<Geo> findRoute(const std::vector<MapFeature>& map, Geo from, Geo to) {
    std::map<std::pair<long, long>, std::size_t> ids;
    std::vector<Geo> nodes;
    std::vector<std::vector<std::pair<std::size_t, double>>> edges;
    const auto idOf = [&](Geo at) {
        const std::pair key{std::lround(at.lat * 1e5), std::lround(at.lng * 1e5)};
        const auto [it, isNew] = ids.try_emplace(key, nodes.size());
        if (isNew) {
            nodes.push_back(at);
            edges.emplace_back();
        }
        return it->second;
    };
    // Riders prefer campus avenues and small streets to the big roads and footpaths.
    const std::map<std::string, double> costs{{"avenue", 0.8}, {"minor", 1.0}, {"major", 1.1}, {"path", 1.3}};
    for (const auto& feature : map) {
        const auto cost = costs.find(feature.kind);
        if (cost == costs.end()) {
            continue;
        }
        for (const auto& part : feature.parts) {
            for (std::size_t i = 1; i < part.size(); ++i) {
                const std::size_t a = idOf(part[i - 1]);
                const std::size_t b = idOf(part[i]);
                const double weight = metersBetween(part[i - 1], part[i]) * cost->second;
                edges[a].emplace_back(b, weight);
                edges[b].emplace_back(a, weight);
            }
        }
    }
    if (nodes.empty()) {
        return {from, to};
    }

    constexpr double kFar = std::numeric_limits<double>::infinity();
    std::vector<std::size_t> previous;
    const auto search = [&](std::size_t start) {
        std::vector<double> distance(nodes.size(), kFar);
        previous.assign(nodes.size(), nodes.size());
        using Entry = std::pair<double, std::size_t>;
        std::priority_queue<Entry, std::vector<Entry>, std::greater<>> queue;
        distance[start] = 0;
        queue.emplace(0.0, start);
        while (!queue.empty()) {
            const auto [soFar, node] = queue.top();
            queue.pop();
            if (soFar > distance[node]) {
                continue;
            }
            for (const auto& [next, weight] : edges[node]) {
                if (soFar + weight < distance[next]) {
                    distance[next] = soFar + weight;
                    previous[next] = node;
                    queue.emplace(distance[next], next);
                }
            }
        }
        return distance;
    };
    const auto nearest = [&](Geo at, const std::vector<double>& distance) {
        std::size_t best = 0;
        double bestMeters = kFar;
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            const double meters = metersBetween(nodes[i], at);
            if (distance[i] < kFar && meters < bestMeters) {
                bestMeters = meters;
                best = i;
            }
        }
        return best;
    };

    // Some alleys in the extract are cut off, so only use streets reachable from the main gate.
    constexpr Geo kMainGate{25.01700, 121.53700};
    const auto reachable = search(nearest(kMainGate, std::vector<double>(nodes.size(), 0.0)));
    const std::size_t start = nearest(from, reachable);
    const std::size_t goal = nearest(to, reachable);
    search(start);

    std::vector<Geo> path{to};
    for (std::size_t node = goal; node != nodes.size(); node = previous[node]) {
        path.push_back(nodes[node]);
    }
    path.push_back(from);
    std::ranges::reverse(path);
    return path;
}

std::string streetAt(const std::vector<MapFeature>& map, Geo at) {
    std::string best;
    double bestMeters = 22;
    for (const auto& feature : map) {
        if (feature.name == "-") {
            continue;
        }
        for (const auto& part : feature.parts) {
            for (std::size_t i = 1; i < part.size(); ++i) {
                const double ax = (part[i - 1].lng - at.lng) * kMetersPerLng;
                const double ay = (part[i - 1].lat - at.lat) * kMetersPerLat;
                const double dx = (part[i].lng - part[i - 1].lng) * kMetersPerLng;
                const double dy = (part[i].lat - part[i - 1].lat) * kMetersPerLat;
                const double length2 = dx * dx + dy * dy;
                const double t = length2 == 0 ? 0 : std::clamp(-(ax * dx + ay * dy) / length2, 0.0, 1.0);
                const double meters = std::hypot(ax + t * dx, ay + t * dy);
                if (meters < bestMeters) {
                    bestMeters = meters;
                    best = feature.name;
                }
            }
        }
    }
    return best;
}

std::u32string decodeUtf8(const std::string& text) {
    std::u32string out;
    for (std::size_t i = 0; i < text.size();) {
        const auto lead = static_cast<unsigned char>(text[i]);
        const std::size_t length = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
        char32_t c = length == 1 ? lead : lead & (0x7Fu >> length);
        for (std::size_t k = 1; k < length && i + k < text.size(); ++k) {
            c = (c << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3Fu);
        }
        out += c;
        i += length;
    }
    return out;
}

MapView::MapView(const std::vector<MapFeature>& map, int cols, int rows, Geo center, double metersPerDot)
    : cols_(cols), rows_(rows), width_(cols * 2), height_(rows * 4), center_(center), metersPerDot_(metersPerDot),
      colors_(static_cast<std::size_t>(width_ * kSub * height_ * kSub), kCity),
      cells_(static_cast<std::size_t>(cols * rows)) {
    const auto each = [&](const std::string& kind, const auto& draw) {
        for (const auto& feature : map) {
            if (feature.kind == kind) {
                draw(feature);
            }
        }
    };
    each("campus", [&](const MapFeature& f) { fill(f, kCampus); });
    each("green", [&](const MapFeature& f) { fill(f, kGreen); });
    each("pitch", [&](const MapFeature& f) { fill(f, kPitch); });
    each("water", [&](const MapFeature& f) { fill(f, kWater); });
    const auto campus = std::ranges::find(map, std::string("campus"), &MapFeature::kind);
    each("building", [&](const MapFeature& f) {
        const bool onCampus = campus != map.end() && insideFeature(*campus, f.parts[0][0]);
        // City houses are only noise when seen from far away.
        if (onCampus || metersPerDot_ < 8) {
            fill(f, onCampus ? kHall : kHouse);
        }
    });
    const auto strokeAll = [&](const std::string& kind, double meters, Rgb color, std::optional<Rgb> offCity = {}) {
        each(kind, [&](const MapFeature& f) {
            for (const auto& part : f.parts) {
                stroke(part, meters, color, offCity);
            }
        });
    };
    // Small streets stay close to the colour around them, so shops and main roads stand out.
    strokeAll("minor", 5, kAlley, kCampusLane);
    strokeAll("avenue", 9, kAvenue);
    strokeAll("major", 16, kMajorRoad);
    compose(0, 0, cols_, rows_);
}

Geo MapView::geoOf(double col, double row) const {
    return {center_.lat - (row * 4 - height_ / 2.0) * metersPerDot_ / kMetersPerLat,
            center_.lng + (col * 2 - width_ / 2.0) * metersPerDot_ / kMetersPerLng};
}

MapView::Dot MapView::project(Geo at) const {
    return {(at.lng - center_.lng) * kMetersPerLng / metersPerDot_ + width_ / 2.0,
            (center_.lat - at.lat) * kMetersPerLat / metersPerDot_ + height_ / 2.0};
}

std::pair<int, int> MapView::cellOf(Geo at) const {
    // Saved coordinates may be far away, and converting a huge double to int is undefined.
    const Dot p = project(at);
    return {static_cast<int>(std::floor(std::clamp(p.x / 2, -1e6, 1e6))),
            static_cast<int>(std::floor(std::clamp(p.y / 4, -1e6, 1e6)))};
}

bool MapView::contains(Geo at) const {
    const auto [col, row] = cellOf(at);
    return col >= 0 && row >= 0 && col < cols_ && row < rows_;
}

void MapView::drawRoute(const std::vector<Geo>& path) {
    stroke(path, 10, kRoute);
    compose(0, 0, cols_, rows_);
}

void MapView::drawTrail(const std::vector<Geo>& path) {
    stroke(path, 10, kTrail);
    for (std::size_t i = 1; i < path.size(); ++i) {
        const auto [c0, r0] = cellOf(path[i - 1]);
        const auto [c1, r1] = cellOf(path[i]);
        compose(std::min(c0, c1) - 5, std::min(r0, r1) - 3, std::max(c0, c1) + 6, std::max(r0, r1) + 4);
    }
}

// Even-odd scanline fill, so an outline split across several OSM ways needs no stitching.
void MapView::fill(const MapFeature& feature, Rgb color) {
    std::vector<std::pair<Dot, Dot>> edges;
    double top = height_;
    double bottom = 0;
    for (const auto& part : feature.parts) {
        for (std::size_t i = 1; i < part.size(); ++i) {
            const Dot a = project(part[i - 1]);
            const Dot b = project(part[i]);
            edges.emplace_back(a, b);
            top = std::min({top, a.y, b.y});
            bottom = std::max({bottom, a.y, b.y});
        }
    }
    const int firstLine = std::max(0, static_cast<int>(top * kSub));
    const int lastLine = std::min(height_ * kSub - 1, static_cast<int>((bottom + 1) * kSub));
    std::vector<double> crossings;
    for (int y = firstLine; y <= lastLine; ++y) {
        const double lineY = (y + 0.5) / kSub;
        crossings.clear();
        for (const auto& [a, b] : edges) {
            if ((a.y <= lineY) != (b.y <= lineY)) {
                crossings.push_back(a.x + (lineY - a.y) * (b.x - a.x) / (b.y - a.y));
            }
        }
        std::ranges::sort(crossings);
        const auto toSample = [&](double x) {
            return static_cast<int>(std::ceil(std::clamp(x, 0.0, static_cast<double>(width_)) * kSub - 0.5));
        };
        for (std::size_t i = 1; i < crossings.size(); i += 2) {
            const auto line = colors_.begin() + static_cast<std::ptrdiff_t>(y) * width_ * kSub;
            std::fill(line + toSample(crossings[i - 1]), line + toSample(crossings[i]), color);
        }
    }
}

void MapView::stroke(const std::vector<Geo>& path, double meters, Rgb color, std::optional<Rgb> offCityColor) {
    const double narrowest = offCityColor ? 0.9 : 1.6; // keeps small streets visible when seen from far away
    const double radius = std::clamp(meters / metersPerDot_, narrowest, kMaxStroke) / 2;
    const auto firstSample = [](double dot, int size) {
        return static_cast<int>(std::clamp(dot, 0.0, static_cast<double>(size)) * kSub);
    };
    for (std::size_t i = 1; i < path.size(); ++i) {
        const Dot a = project(path[i - 1]);
        const Dot b = project(path[i]);
        const double dx = b.x - a.x;
        const double dy = b.y - a.y;
        const double length2 = dx * dx + dy * dy;
        const int x1 = firstSample(std::max(a.x, b.x) + radius + 1, width_);
        const int y1 = firstSample(std::max(a.y, b.y) + radius + 1, height_);
        for (int y = firstSample(std::min(a.y, b.y) - radius, height_); y < y1; ++y) {
            for (int x = firstSample(std::min(a.x, b.x) - radius, width_); x < x1; ++x) {
                const double px = (x + 0.5) / kSub - a.x;
                const double py = (y + 0.5) / kSub - a.y;
                const double t = length2 == 0 ? 0 : std::clamp((px * dx + py * dy) / length2, 0.0, 1.0);
                const double ox = px - t * dx;
                const double oy = py - t * dy;
                if (ox * ox + oy * oy <= radius * radius) {
                    Rgb& sample = colors_[static_cast<std::size_t>(y * width_ * kSub + x)];
                    const bool inCity = sample == kCity || sample == kHouse || sample == color;
                    sample = offCityColor && !inCity ? *offCityColor : color;
                }
            }
        }
    }
}

// A terminal cell shows one character in two colours. Try every way a block character can split the cell,
// average the samples on each side, and keep the split that differs least from the samples.
// The averages smooth slanted edges, while the split keeps the edge itself sharp.
MapCell MapView::bestCell(int col, int row) const {
    struct Sum {
        std::array<double, 3> total{};
        int count = 0;
        void add(const Sum& other) {
            for (std::size_t i = 0; i < 3; ++i) {
                total[i] += other.total[i];
            }
            count += other.count;
        }
        double score() const {
            return count == 0 ? 0 : (total[0] * total[0] + total[1] * total[1] + total[2] * total[2]) / count;
        }
        Rgb color() const {
            const auto channel = [&](std::size_t i) {
                return static_cast<unsigned char>(std::lround(std::sqrt(total[i] / count)));
            };
            return {channel(0), channel(1), channel(2)};
        }
    };
    const auto sampleAt = [&](int x, int y) {
        return colors_[static_cast<std::size_t>((row * kCellH + y) * width_ * kSub + col * kCellW + x)];
    };

    std::array<Sum, 8> columns{};  // eighths from the left
    std::array<Sum, 8> lines{};    // eighths from the bottom
    std::array<Sum, 4> quarters{}; // upper left, upper right, lower left, lower right
    Sum all;
    const Rgb first = sampleAt(0, 0);
    bool plain = true;
    for (int y = 0; y < kCellH; ++y) {
        for (int x = 0; x < kCellW; ++x) {
            const Rgb c = sampleAt(x, y);
            plain = plain && c == first;
            // Squares are close to real light intensity, so averages do not turn out too dark.
            const Sum one{{static_cast<double>(c.r * c.r), static_cast<double>(c.g * c.g), static_cast<double>(c.b * c.b)}, 1};
            columns[static_cast<std::size_t>(x * 8 / kCellW)].add(one);
            lines[static_cast<std::size_t>(7 - y * 8 / kCellH)].add(one);
            quarters[static_cast<std::size_t>(y * 2 / kCellH * 2 + x * 2 / kCellW)].add(one);
            all.add(one);
        }
    }
    if (plain) {
        return {U' ', first, first};
    }

    MapCell best{U' ', all.color(), all.color()};
    double bestScore = all.score() * (1 + 1e-9);
    const auto consider = [&](char32_t ch, const Sum& inside) {
        Sum outside = all;
        for (std::size_t i = 0; i < 3; ++i) {
            outside.total[i] -= inside.total[i];
        }
        outside.count -= inside.count;
        const double score = inside.score() + outside.score();
        if (score > bestScore) {
            bestScore = score;
            best = {ch, inside.color(), outside.color()};
        }
    };
    // Quarter splits. The other combinations are the same splits with the colours swapped.
    static constexpr std::array<std::pair<char32_t, unsigned>, 7> kQuarters{
        {{U'▀', 3}, {U'▌', 5}, {U'▘', 1}, {U'▝', 2}, {U'▖', 4}, {U'▗', 8}, {U'▚', 9}}};
    for (const auto& [ch, mask] : kQuarters) {
        Sum inside;
        for (std::size_t i = 0; i < 4; ++i) {
            if (mask >> i & 1u) {
                inside.add(quarters[i]);
            }
        }
        consider(ch, inside);
    }
    Sum left;
    Sum bottom;
    for (std::size_t i = 0; i < 7; ++i) {
        left.add(columns[i]);
        bottom.add(lines[i]);
        consider(static_cast<char32_t>(U'▏' - i), left);
        consider(static_cast<char32_t>(U'▁' + i), bottom);
    }
    return best;
}

void MapView::compose(int col0, int row0, int col1, int row1) {
    for (int row = std::max(0, row0); row < std::min(rows_, row1); ++row) {
        for (int col = std::max(0, col0); col < std::min(cols_, col1); ++col) {
            cells_[static_cast<std::size_t>(row * cols_ + col)] = bestCell(col, row);
        }
    }
}

MapWindow::MapWindow(const MapView& map, int cols, int rows, int left, int top)
    : map_(map), cols_(std::min(cols, map.cols())), rows_(std::min(rows, map.rows())),
      left_(std::clamp(left, 0, map.cols() - cols_)), top_(std::clamp(top, 0, map.rows() - rows_)) {
    for (int row = 0; row < rows_; ++row) {
        for (int col = 0; col < cols_; ++col) {
            cells_.push_back(map.cell(left_ + col, top_ + row));
        }
    }
    used_.assign(cells_.size(), false);
}

bool MapWindow::isFree(int col, int row, int width) const {
    if (row < 0 || row >= rows_ || col < 0 || col + width > cols_) {
        return false;
    }
    for (int i = 0; i < width; ++i) {
        if (used_[index(col + i, row)]) {
            return false;
        }
    }
    return true;
}

void MapWindow::label(Geo at, const std::u32string& text, Rgb color) {
    const auto [mapCol, mapRow] = map_.cellOf(at);
    const int width = textWidth(text);
    const int col = mapCol - left_ - width / 2;
    const int row = mapRow - top_;
    if (isFree(col, row, width)) {
        write(col, row, text, color, std::nullopt, false);
    }
}

void MapWindow::pin(Geo at, const std::u32string& text, Rgb background) {
    const auto [mapCol, mapRow] = map_.cellOf(at);
    const int width = textWidth(text);
    const int col = mapCol - left_ - width / 2;
    const int row = mapRow - top_;
    static constexpr std::array<std::pair<int, int>, 9> kOffsets{
        {{0, 0}, {0, 1}, {0, -1}, {1, 0}, {-1, 0}, {1, 1}, {-1, 1}, {0, 2}, {0, -2}}};
    for (const auto& [dx, dy] : kOffsets) {
        if (isFree(col + dx * width, row + dy, width)) {
            write(col + dx * width, row + dy, text, kWhite, background, true);
            return;
        }
    }
}

void MapWindow::marker(Geo at, const std::u32string& text) {
    const auto [mapCol, mapRow] = map_.cellOf(at);
    const int width = textWidth(text);
    const int row = mapRow - top_;
    if (row >= 0 && row < rows_ && mapCol >= left_ && mapCol < left_ + cols_) {
        write(std::clamp(mapCol - left_ - width / 2, 0, cols_ - width), row, text, kInk, kRider, true);
    }
}

void MapWindow::grid(int squareCols, int squareRows) {
    constexpr Rgb kShade{0, 0, 0};
    constexpr Rgb kTag{36, 44, 58};
    for (int row = 0; row < rows_; ++row) {
        for (int col = 0; col < cols_; ++col) {
            if ((col / squareCols + row / squareRows) % 2 == 0) {
                MapCell& cell = cells_[index(col, row)];
                cell.fg = mix(cell.fg, kShade, 0.38);
                cell.bg = mix(cell.bg, kShade, 0.38);
            }
        }
    }
    for (int y = 0; y < rows_ / squareRows; ++y) {
        for (int x = 0; x < cols_ / squareCols; ++x) {
            const std::u32string name{static_cast<char32_t>(U'A' + static_cast<char32_t>(x)),
                                      static_cast<char32_t>(U'1' + static_cast<char32_t>(y))};
            write(x * squareCols, y * squareRows, name, kWhite, kTag, true);
        }
    }
}

void MapWindow::write(int col, int row, const std::u32string& text, Rgb color, std::optional<Rgb> background,
                      bool bold) {
    // Overwriting half of a wide character would shift the whole row, so blank its other half.
    const int end = col + textWidth(text);
    if (cells_[index(col, row)].skip && col > 0) {
        cells_[index(col - 1, row)].ch = U' ';
    }
    if (end < cols_ && cells_[index(end, row)].skip) {
        MapCell& next = cells_[index(end, row)];
        next = {U' ', next.fg, cells_[index(end - 1, row)].bg};
    }
    for (const char32_t c : text) {
        MapCell& cell = cells_[index(col, row)];
        const Rgb under = cell.ch == U' ' ? cell.bg : mix(cell.fg, cell.bg, 0.5);
        cell = {c, color, background.value_or(mix(under, {10, 14, 20}, 0.66)), bold};
        for (int i = 0; i < charWidth(c); ++i) {
            used_[index(col + i, row)] = true;
        }
        if (charWidth(c) == 2) {
            cells_[index(col + 1, row)].skip = true;
        }
        col += charWidth(c);
    }
}

std::vector<std::string> MapWindow::lines() const {
    const auto rgb = [](Rgb c) {
        return std::to_string(c.r) + ";" + std::to_string(c.g) + ";" + std::to_string(c.b) + "m";
    };
    std::vector<std::string> out;
    for (int row = 0; row < rows_; ++row) {
        std::string line;
        std::string lastStyle;
        for (int col = 0; col < cols_; ++col) {
            const MapCell& cell = cells_[index(col, row)];
            if (cell.skip) {
                continue;
            }
            const std::string style = std::string(cell.bold ? "\x1b[0;1m" : "\x1b[0m") +
                                      "\x1b[38;2;" + rgb(cell.fg) + "\x1b[48;2;" + rgb(cell.bg);
            if (style != lastStyle) {
                line += style;
                lastStyle = style;
            }
            line += encodeUtf8(cell.ch);
        }
        out.push_back(line + "\x1b[0m");
    }
    return out;
}

} // namespace cpl::food::ui
