#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Terminal map renderer: OpenStreetMap shapes -> flat colours and strokes -> Unicode blocks.
// Map data (c) OpenStreetMap contributors, ODbL 1.0, https://www.openstreetmap.org/copyright

namespace cpl::food::ui {

struct Geo {
    double lat = 0;
    double lng = 0;
};

struct Rgb {
    unsigned char r = 0;
    unsigned char g = 0;
    unsigned char b = 0;
    bool operator==(const Rgb&) const = default;
};

struct MapFeature {
    std::string kind; // campus, green, pitch, water, building, avenue, major, minor or path
    std::string name; // "-" when unnamed
    std::vector<std::vector<Geo>> parts;
};

struct MapCell {
    char32_t ch = U' ';
    Rgb fg{};
    Rgb bg{};
    bool bold = false;
    bool skip = false; // covered by the wide character on its left
};

// Returns an empty list when the file is missing or damaged.
std::vector<MapFeature> loadMapFeatures(const std::filesystem::path& path);

double metersBetween(Geo a, Geo b);

// Shortest route along the streets, starting at `from` and ending at `to`.
std::vector<Geo> findRoute(const std::vector<MapFeature>& map, Geo from, Geo to);

// Name of the closest street, or an empty string when none is nearby.
std::string streetAt(const std::vector<MapFeature>& map, Geo at);

std::u32string decodeUtf8(const std::string& text);

// A painted map. Each cell holds 2 x 4 dots, and `metersPerDot` sets the zoom.
class MapView {
public:
    MapView(const std::vector<MapFeature>& map, int cols, int rows, Geo center, double metersPerDot);

    int cols() const { return cols_; }
    int rows() const { return rows_; }
    const MapCell& cell(int col, int row) const { return cells_[static_cast<std::size_t>(row * cols_ + col)]; }
    std::pair<int, int> cellOf(Geo at) const;
    Geo geoOf(double col, double row) const;
    bool contains(Geo at) const;

    void drawRoute(const std::vector<Geo>& path);
    void drawTrail(const std::vector<Geo>& path);

private:
    struct Dot {
        double x = 0;
        double y = 0;
    };

    Dot project(Geo at) const;
    void fill(const MapFeature& feature, Rgb color);
    void stroke(const std::vector<Geo>& path, int level, double meters);
    void thinLine(const std::vector<Geo>& path);
    void mark(double x, double y, int level);
    int levelAt(int x, int y) const { return dots_[static_cast<std::size_t>(y * width_ + x)]; }
    Rgb dominant(int col, int row, int firstQuarter, int count) const;
    MapCell blockCell(int col, int row) const;
    void compose(int col0, int row0, int col1, int row1);

    int cols_;
    int rows_;
    int width_;
    int height_;
    Geo center_;
    double metersPerDot_;
    std::vector<Rgb> colors_;
    std::vector<int> dots_;
    std::vector<MapCell> cells_;
};

// The visible part of a map, plus the text drawn on top of it.
class MapWindow {
public:
    MapWindow(const MapView& map, int cols, int rows, int left, int top);

    // Labels give way to text that is already there. Pins move to a free spot next to it instead.
    void label(Geo at, const std::u32string& text, Rgb color);
    void pin(Geo at, const std::u32string& text, Rgb background);
    void marker(Geo at, const std::u32string& text);

    // Shades alternate squares and names them A1, B1, ... like a printed map index.
    void grid(int squareCols, int squareRows);

    std::vector<std::string> lines() const;
    int cols() const { return cols_; }
    int rows() const { return rows_; }
    int left() const { return left_; }
    int top() const { return top_; }

private:
    std::size_t index(int col, int row) const { return static_cast<std::size_t>(row * cols_ + col); }
    bool isFree(int col, int row, int width) const;
    void write(int col, int row, const std::u32string& text, Rgb color, std::optional<Rgb> background, bool bold);

    const MapView& map_;
    int cols_;
    int rows_;
    int left_;
    int top_;
    std::vector<MapCell> cells_;
    std::vector<bool> used_;
};

} // namespace cpl::food::ui
