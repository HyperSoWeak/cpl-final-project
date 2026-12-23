#include "ui/map.hpp"

#include "text.hpp"
#include "ui/detail.hpp"
#include "ui/map_view.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <istream>
#include <optional>
#include <ostream>
#include <thread>

namespace cpl::food::ui {

namespace {

using text::parseInt;
using text::stripCr;
using text::toLowerAscii;
using text::trim;

struct Zone {
    const char* name;
    Rgb color;
    Geo center;
};
constexpr std::array<Zone, 3> kZones{{
    {"公館", {222, 58, 80}, {25.0157, 121.5335}},
    {"溫州街・新生南路", {226, 116, 30}, {25.0195, 121.5330}},
    {"118 巷", {140, 82, 222}, {25.0223, 121.5418}},
}};

struct Place {
    const char* name;
    Geo at;
};
constexpr std::array<Place, 8> kPlaces{{
    {"德田館", {25.01940, 121.54160}},
    {"總圖", {25.01755, 121.54070}},
    {"普通教學館", {25.01860, 121.53660}},
    {"共同教學館", {25.01580, 121.53740}},
    {"綜合體育館", {25.02150, 121.53500}},
    {"男一舍", {25.01640, 121.54420}},
    {"水源舍區", {25.01460, 121.52990}},
    {"長興舍區", {25.01720, 121.54550}},
}};

constexpr Rgb kRoadText{250, 220, 156};
constexpr Rgb kWalkText{224, 246, 192};
constexpr Rgb kLakeText{170, 220, 255};
constexpr Rgb kPlaceText{218, 236, 222};
constexpr Rgb kMetroText{120, 230, 190};
constexpr Rgb kDestination{48, 104, 230};

struct Label {
    const char* text;
    Geo at;
    Rgb color;
    bool closeUpOnly;
};
constexpr std::array<Label, 21> kLabels{{
    {"羅斯福路", {25.01815, 121.5297}, kRoadText, false},
    {"汀州路", {25.01590, 121.5299}, kRoadText, false},
    {"新生南路", {25.02190, 121.5341}, kRoadText, false},
    {"辛亥路", {25.02110, 121.5392}, kRoadText, false},
    {"基隆路", {25.01590, 121.5424}, kRoadText, false},
    {"和平東路", {25.02510, 121.5395}, kRoadText, false},
    {"復興南路", {25.02380, 121.5437}, kRoadText, false},
    {"溫州街", {25.02060, 121.5318}, kRoadText, true},
    {"118 巷", {25.02345, 121.5427}, kRoadText, true},
    {"椰林大道", {25.01665, 121.5376}, kWalkText, false},
    {"舟山路", {25.01480, 121.5385}, kWalkText, false},
    {"醉月湖", {25.02005, 121.5371}, kLakeText, false},
    {"M 公館站", {25.0149166, 121.5342640}, kMetroText, false},
    {"M 台電大樓站", {25.0206688, 121.5282083}, kMetroText, false},
    {"M 科技大樓站", {25.0261012, 121.5434596}, kMetroText, false},
    {"傅鐘", {25.01745, 121.5368}, kPlaceText, false},
    {"德田館", {25.01940, 121.5416}, kPlaceText, false},
    {"總圖", {25.01755, 121.5407}, kPlaceText, false},
    {"校門", {25.01685, 121.5341}, kPlaceText, true},
    {"綜合體育館", {25.02150, 121.5350}, kPlaceText, true},
    {"男一舍", {25.01640, 121.5442}, kPlaceText, true},
}};

constexpr int kPanelW = 27;
constexpr int kSquareW = 10;
constexpr int kSquareH = 6;
constexpr double kOverviewMeters = 1400; // north to south, so that every zone fits
constexpr Geo kOverviewCenter{25.0190, 121.5375};

struct MapSize {
    int cols;
    int rows;
};
// Map area only. The panel and four rows below it bring the default to 120 x 30.
constexpr std::array<MapSize, 3> kSizes{{{67, 24}, {93, 26}, {133, 40}}};

struct MapState {
    std::filesystem::path file;
    bool loaded = false;
    std::vector<MapFeature> features;
    std::array<std::optional<MapView>, kSizes.size()> overviews;
    std::optional<MapView> closeUp;
    std::size_t size = 1;
};

MapState& mapState() {
    static MapState state;
    return state;
}

const std::vector<MapFeature>& features() {
    MapState& state = mapState();
    if (!state.loaded) {
        state.features = loadMapFeatures(state.file);
        state.loaded = true;
    }
    return state.features;
}

MapSize windowSize() { return kSizes[mapState().size]; }

const MapView& overview() {
    MapState& state = mapState();
    auto& view = state.overviews[state.size];
    if (!view) {
        const auto [cols, rows] = windowSize();
        view.emplace(features(), cols, rows, kOverviewCenter, kOverviewMeters / (rows * 4));
    }
    return *view;
}

const MapView& closeUp() {
    auto& view = mapState().closeUp;
    if (!view) {
        view.emplace(features(), 260, 104, Geo{25.0191, 121.5362}, 4.8);
    }
    return *view;
}

const Zone& zoneOf(Geo at) {
    return *std::ranges::min_element(kZones, {}, [&](const Zone& zone) { return metersBetween(at, zone.center); });
}

std::string background(Rgb color) {
    return "\x1b[48;2;" + std::to_string(color.r) + ";" + std::to_string(color.g) + ";" + std::to_string(color.b) + "m";
}

std::string zoneTitle(const std::string& name, Rgb color) {
    return background(color) + "\x1b[38;2;255;255;255m" + ansi::kBold + padRight(" " + name, kPanelW - 3) + ansi::kReset;
}

std::string listNumber(std::size_t index) {
    return std::string(ansi::kAccent) + ansi::kBold + padLeft(std::to_string(index + 1), 2) + ansi::kReset;
}

void drawLabels(MapWindow& window, bool closeUpView) {
    for (const auto& label : kLabels) {
        if (closeUpView || !label.closeUpOnly) {
            window.label(label.at, decodeUtf8(label.text), label.color);
        }
    }
}

// Redraws only the rows that changed since the previous frame.
class MapScreen {
public:
    explicit MapScreen(std::ostream& output) : output_(output) {}

    // `footer` ends with the row that takes the input.
    void show(const MapWindow& window, const std::vector<std::string>& panel, const std::vector<std::string>& footer) {
        std::vector<std::string> rows = window.lines();
        const std::size_t panelLimit = rows.empty() ? 0 : rows.size() - 1;
        for (std::size_t i = 0; i < panelLimit; ++i) {
            rows[i] += "  " + (i < panel.size() ? truncateToWidth(panel[i], kPanelW - 3) : "");
        }
        if (!rows.empty()) {
            rows.back() += "  " + std::string(ansi::kMuted) + "地圖 © OpenStreetMap" + ansi::kReset; // required by its licence
        }
        rows.insert(rows.end(), footer.begin(), footer.end());

        std::string frame = "\x1b[?2026h"; // draw the whole frame at once where supported
        if (shown_.empty()) {
            frame += std::string(ansi::kReset) + ansi::kClear;
        }
        for (std::size_t i = 0; i < rows.size(); ++i) {
            if (i >= shown_.size() || shown_[i] != rows[i]) {
                frame += "\x1b[" + std::to_string(i + 1) + ";1H" + rows[i] + "\x1b[K";
            }
        }
        frame += "\x1b[" + std::to_string(rows.size()) + ";" + std::to_string(visibleWidth(rows.back()) + 1) + "H\x1b[?2026l";
        output_ << frame << std::flush;
        shown_ = std::move(rows);
    }

private:
    std::ostream& output_;
    std::vector<std::string> shown_;
};

std::vector<std::string> footerRows(const std::string& title, const std::string& error, const std::string& keys) {
    return {"",
            std::string(ansi::kBold) + ansi::kText + title + ansi::kReset +
                (error.empty() ? "" : std::string("  ") + ansi::kRed + "✖ " + error + ansi::kReset),
            keys, std::string(ansi::kAccent) + ansi::kBold + "❯ " + ansi::kReset};
}

bool readLine(std::istream& input, std::string& line) {
    if (!std::getline(input, line)) {
        line.clear();
        return false;
    }
    line = trim(stripCr(line));
    return true;
}

// Names a spot after its street, or after a well-known place when it is not on a street.
std::string describeSpot(Geo at) {
    const std::string street = streetAt(features(), at);
    if (!street.empty()) {
        return street + "旁";
    }
    const Place& place = *std::ranges::min_element(kPlaces, {}, [&](const Place& p) { return metersBetween(at, p.at); });
    return metersBetween(at, place.at) < 200 ? std::string(place.name) + "附近" : "地圖上的位置";
}

bool resizeCommand(const std::string& line) {
    std::size_t& size = mapState().size;
    if (line == "+" && size + 1 < kSizes.size()) {
        ++size;
    } else if (line == "-" && size > 0) {
        --size;
    }
    return line == "+" || line == "-";
}

std::string upper(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

enum class SquareResult { Picked, Retry, Back };

// Turns an answer such as "C4" into the middle of that square.
SquareResult readSquare(std::istream& input, const MapWindow& window, double& col, double& row, std::string& error) {
    std::string line;
    if (!readLine(input, line) || toLowerAscii(line) == "b") {
        return SquareResult::Back;
    }
    if (resizeCommand(line)) {
        return SquareResult::Retry;
    }
    line = upper(line);
    const int x = line.size() == 2 ? line[0] - 'A' : -1;
    const int y = line.size() == 2 ? line[1] - '1' : -1;
    if (x < 0 || y < 0 || x >= window.cols() / kSquareW || y >= window.rows() / kSquareH) {
        error = "請輸入格子代號，例如 C2";
        return SquareResult::Retry;
    }
    col = x * kSquareW + kSquareW / 2.0;
    row = y * kSquareH + kSquareH / 2.0;
    return SquareResult::Picked;
}

// Names every street in view once, plus the well-known places.
void drawStreetNames(MapWindow& window, const MapView& view) {
    for (const auto& place : kPlaces) {
        window.label(place.at, decodeUtf8(place.name), kPlaceText);
    }
    std::vector<std::string> named;
    for (const auto& feature : features()) {
        if (feature.name == "-" || std::ranges::find(named, feature.name) != named.end()) {
            continue;
        }
        for (const auto& part : feature.parts) {
            const auto inside = std::ranges::find_if(part, [&](Geo at) {
                const auto [col, row] = view.cellOf(at);
                return col >= 12 && row >= 2 && col <= view.cols() - 12 && row <= view.rows() - 2;
            });
            if (inside != part.end()) {
                window.label(*inside, decodeUtf8(feature.name), kRoadText);
                named.push_back(feature.name);
                break;
            }
        }
    }
}

// Lets the user nudge the marker. Returns false to go back to the grid.
bool confirmSpot(std::istream& input, std::ostream& output, const std::string& title, const MapView& view,
                 double col, double row, MapSpot& chosen) {
    std::string error;
    while (true) {
        const Geo at = view.geoOf(col, row);
        const std::string where = describeSpot(at);
        MapWindow window(view, view.cols(), view.rows(), 0, 0);
        window.marker(at, U" 這裡 ");
        drawStreetNames(window, view);
        MapScreen(output).show(window,
                               {zoneTitle("步驟 3 / 3", kDestination), "", std::string(ansi::kText) + where, "",
                                std::string(ansi::kMuted) + "w 上  s 下  a 左  d 右",
                                std::string(ansi::kMuted) + "重複輸入可以移遠一點，",
                                std::string(ansi::kMuted) + "例如 ddd" + ansi::kReset},
                               footerRows(title + " " + where + "，對嗎？", error,
                                          keycap("y", "確定") + keycap("wasd", "微調") + keycap("b", "重選")));
        std::string line;
        if (!readLine(input, line)) {
            return false;
        }
        line = toLowerAscii(line);
        error.clear();
        if (line == "y") {
            if (!isOnMap(at.lat, at.lng)) {
                error = "這裡超出外送範圍";
                continue;
            }
            chosen = {where, at.lat, at.lng};
            return true;
        }
        if (line == "b") {
            return false;
        }
        if (line.empty() || line.find_first_not_of("wasd") != std::string::npos) {
            error = "請輸入 y、b 或 w a s d";
            continue;
        }
        for (const char c : line) {
            col += c == 'd' ? 2 : c == 'a' ? -2 : 0;
            row += c == 's' ? 1 : c == 'w' ? -1 : 0;
        }
        col = std::clamp(col, 3.0, view.cols() - 4.0);
        row = std::clamp(row, 0.5, view.rows() - 0.5);
    }
}

} // namespace

void setMapFile(const std::filesystem::path& path) {
    mapState() = MapState{};
    mapState().file = path;
}

bool mapReady() { return !features().empty(); }

bool isOnMap(double lat, double lng) { return mapReady() && closeUp().contains({lat, lng}); }

std::chrono::milliseconds& mapFrameDelay() {
    static std::chrono::milliseconds delay{70};
    return delay;
}

std::string browseShopMap(std::istream& input, std::ostream& output, const std::string& title,
                          const std::vector<Shop>& shops, const std::vector<std::string>& favoriteShopIds,
                          const std::string& error) {
    bool zoomed = false;
    int left = 0;
    int top = 0;
    std::size_t zone = 0;
    std::string currentError = error;
    const auto goToZone = [&] {
        const auto [col, row] = closeUp().cellOf(kZones[zone].center);
        left = col - windowSize().cols / 2;
        top = row - windowSize().rows / 2;
    };

    while (true) {
        const auto [cols, rows] = windowSize();
        MapWindow window(zoomed ? closeUp() : overview(), cols, rows, left, top);
        left = window.left();
        top = window.top();

        std::vector<std::vector<std::string>> zoneRows(kZones.size());
        std::vector<std::string> unplaced;
        for (std::size_t i = 0; i < shops.size(); ++i) {
            const Shop& shop = shops[i];
            const bool favorite = std::ranges::find(favoriteShopIds, shop.shopId) != favoriteShopIds.end();
            const std::string row = listNumber(i) + (favorite ? std::string(ansi::kPrice) + "★" : " ") +
                                    ansi::kText + shop.name + ansi::kReset;
            if (!isOnMap(shop.lat, shop.lng)) {
                unplaced.push_back(row);
                continue;
            }
            const Geo at{shop.lat, shop.lng};
            const Zone& shopZone = zoneOf(at);
            zoneRows[static_cast<std::size_t>(&shopZone - kZones.data())].push_back(row);
            window.pin(at, decodeUtf8(" " + std::to_string(i + 1) + " " + (zoomed ? shop.name + " " : "")), shopZone.color);
        }
        drawLabels(window, zoomed);

        std::vector<std::string> panel;
        for (std::size_t i = 0; i < kZones.size(); ++i) {
            panel.push_back(zoneTitle(kZones[i].name, kZones[i].color));
            panel.insert(panel.end(), zoneRows[i].begin(), zoneRows[i].end());
        }
        if (!unplaced.empty()) {
            panel.push_back(zoneTitle("還沒標位置", {70, 82, 98}));
            panel.insert(panel.end(), unplaced.begin(), unplaced.end());
        }
        const std::size_t maxPanelRows = window.rows() > 1 ? static_cast<std::size_t>(window.rows() - 1) : 0;
        if (maxPanelRows > 0 && panel.size() > maxPanelRows) {
            panel.resize(maxPanelRows);
            panel.back() = std::string(ansi::kMuted) + "還有更多，按 l 看清單" + ansi::kReset;
        }
        const std::string keys = keycap("1-" + std::to_string(shops.size()), "選店家") +
                                 (zoomed ? keycap("wasd", "移動") + keycap("n", "下一區") + keycap("z", "看全圖")
                                         : keycap("z", "放大")) +
                                 keycap("+ -", "地圖大小") + keycap("l", "清單") + keycap("Enter", "返回");
        MapScreen(output).show(window, panel, footerRows(title, currentError, keys));

        std::string line;
        if (!readLine(input, line)) {
            return "";
        }
        const std::string cmd = toLowerAscii(line);
        if (resizeCommand(cmd)) {
            currentError.clear();
            continue;
        }
        if (cmd == "z") {
            currentError.clear();
            zoomed = !zoomed;
            if (zoomed) {
                goToZone();
            } else {
                left = top = 0;
            }
        } else if (zoomed && cmd == "n") {
            currentError.clear();
            zone = (zone + 1) % kZones.size();
            goToZone();
        } else if (zoomed && !cmd.empty() && cmd.find_first_not_of("wasd") == std::string::npos) {
            currentError.clear();
            for (const char c : cmd) {
                left += c == 'd' ? cols / 4 : c == 'a' ? -cols / 4 : 0;
                top += c == 's' ? rows / 3 : c == 'w' ? -rows / 3 : 0;
            }
        } else {
            return line;
        }
    }
}

bool chooseDestination(std::istream& input, std::ostream& output, const Shop& shop,
                       const MapSpot& last, MapSpot& chosen) {
    return chooseDestination(input, output, std::vector<Shop>{shop}, last, chosen);
}

bool chooseDestination(std::istream& input, std::ostream& output, const std::vector<Shop>& shops,
                       const MapSpot& last, MapSpot& chosen) {
    std::string error;
    const std::string promptTitle =
        (shops.size() == 1)
            ? (shops.front().name + " 的餐點要送到哪裡？")
            : (shops.empty() ? "餐點要送到哪裡？"
                             : ("這 " + std::to_string(shops.size()) + " 家店的餐點要送到哪裡？"));
    while (true) {
        const auto [cols, rows] = windowSize();
        MapWindow window(overview(), cols, rows, 0, 0);
        std::vector<std::string> panel{zoneTitle("要送到哪裡？", kDestination), ""};
        for (std::size_t i = 0; i < kPlaces.size(); ++i) {
            window.pin(kPlaces[i].at, decodeUtf8(" " + std::to_string(i + 1) + " "), kDestination);
            panel.push_back(listNumber(i) + " " + ansi::kText + kPlaces[i].name + ansi::kReset);
        }
        panel.insert(panel.end(), {"", std::string(ansi::kAccent) + ansi::kBold + " m " + ansi::kReset + ansi::kText +
                                           "其他地方，自己選" + ansi::kReset});
        if (!last.name.empty()) {
            panel.insert(panel.end(), {"", std::string(ansi::kMuted) + "上次送到" + ansi::kReset,
                                       std::string(ansi::kPrice) + last.name + ansi::kReset});
        }
        for (const auto& shop : shops) {
            if (isOnMap(shop.lat, shop.lng)) {
                window.pin({shop.lat, shop.lng}, decodeUtf8(" " + shop.name + " "), zoneOf({shop.lat, shop.lng}).color);
            }
        }
        drawLabels(window, false);
        const std::string keys = keycap("1-" + std::to_string(kPlaces.size()), "選地點") + keycap("m", "在地圖上選") +
                                 (last.name.empty() ? "" : keycap("Enter", "同上次")) + keycap("+ -", "地圖大小") +
                                 keycap("b", "先不結帳");
        MapScreen(output).show(window, panel, footerRows(promptTitle, error, keys));

        std::string line;
        if (!readLine(input, line)) {
            return false;
        }
        line = toLowerAscii(line);
        error.clear();
        int number = 0;
        if (line == "b" || line == "q") {
            return false;
        }
        if (line.empty() && !last.name.empty()) {
            chosen = last;
            return true;
        }
        if (line == "m") {
            if (pickMapSpot(input, output, "送餐地點", chosen)) {
                return true;
            }
        } else if (parseInt(line, number) && number >= 1 && number <= static_cast<int>(kPlaces.size())) {
            const Place& place = kPlaces[static_cast<std::size_t>(number - 1)];
            chosen = {place.name, place.at.lat, place.at.lng};
            return true;
        } else if (!resizeCommand(line)) {
            error = "請輸入 1-" + std::to_string(kPlaces.size()) + "，或 m 自己選";
        }
    }
}

bool pickMapSpot(std::istream& input, std::ostream& output, const std::string& title, MapSpot& chosen) {
    std::string error;
    while (true) {
        const MapView& city = overview();
        MapWindow cityWindow(city, city.cols(), city.rows(), 0, 0);
        cityWindow.grid(kSquareW, kSquareH);
        drawLabels(cityWindow, false);
        MapScreen(output).show(cityWindow,
                               {zoneTitle("步驟 1 / 3", kDestination), "", std::string(ansi::kText) + "先找大概在哪一格，",
                                std::string(ansi::kText) + "再放大選準確的位置。", "",
                                std::string(ansi::kMuted) + "輸入格子左上角的代號" + ansi::kReset},
                               footerRows(title + " 大概在哪一格？", error,
                                          keycap("C2", "選那一格") + keycap("+ -", "地圖大小") + keycap("b", "返回")));
        error.clear();
        double col = 0;
        double row = 0;
        const SquareResult first = readSquare(input, cityWindow, col, row, error);
        if (first == SquareResult::Back) {
            return false;
        }
        if (first == SquareResult::Retry) {
            continue;
        }

        // Zoom so that the chosen square fills the height of the window.
        const double metersPerDot = kOverviewMeters / (city.rows() * 4) * kSquareH / city.rows() * 1.05;
        const MapView streets(features(), city.cols(), city.rows(), city.geoOf(col, row), metersPerDot);
        while (true) {
            MapWindow streetWindow(streets, streets.cols(), streets.rows(), 0, 0);
            streetWindow.grid(kSquareW, kSquareH);
            drawStreetNames(streetWindow, streets);
            MapScreen(output).show(streetWindow,
                                   {zoneTitle("步驟 2 / 3", kDestination), "", std::string(ansi::kText) + "準確位置在哪一格？", "",
                                    std::string(ansi::kMuted) + "下一步還可以微調" + ansi::kReset},
                                   footerRows(title + " 準確在哪一格？", error,
                                              keycap("C2", "選那一格") + keycap("b", "回上一張")));
            error.clear();
            const std::size_t size = mapState().size;
            const SquareResult second = readSquare(input, streetWindow, col, row, error);
            if (!input) {
                return false;
            }
            if (second == SquareResult::Back || mapState().size != size) {
                break;
            }
            if (second == SquareResult::Picked && confirmSpot(input, output, title, streets, col, row, chosen)) {
                return true;
            }
            if (!input) {
                return false;
            }
        }
    }
}

void playDelivery(std::istream& input, std::ostream& output, const Shop& shop, const Order& order) {
    const Geo from{shop.lat, shop.lng};
    const Geo to{order.destinationLat, order.destinationLng};
    MapView live = closeUp();
    const auto path = findRoute(features(), from, to);
    live.drawRoute(path);

    double total = 0;
    for (std::size_t i = 1; i < path.size(); ++i) {
        total += metersBetween(path[i - 1], path[i]);
    }
    const int frames = std::clamp(static_cast<int>(total / 11), 40, 120);
    const auto [cols, rows] = windowSize();
    const Rgb shopColor = zoneOf(from).color;
    auto [left, top] = live.cellOf(from);
    left -= cols / 2;
    top -= rows / 2;

    MapScreen screen(output);
    std::size_t next = 1;       // end of the current path segment
    double beforeSegment = 0;   // meters travelled before that segment
    Geo previous = from;
    for (int frame = 0; frame <= frames; ++frame) {
        const double travelled = total * frame / frames;
        std::vector<Geo> trail{previous};
        while (next + 1 < path.size() && beforeSegment + metersBetween(path[next - 1], path[next]) < travelled) {
            beforeSegment += metersBetween(path[next - 1], path[next]);
            trail.push_back(path[next]);
            ++next;
        }
        const Geo a = path[next - 1];
        const Geo b = path[next];
        const double length = metersBetween(a, b);
        const double t = length == 0 ? 1 : std::clamp((travelled - beforeSegment) / length, 0.0, 1.0);
        const Geo rider{a.lat + (b.lat - a.lat) * t, a.lng + (b.lng - a.lng) * t};
        trail.push_back(rider);
        live.drawTrail(trail);
        previous = rider;

        // The camera follows once the rider leaves the middle of the screen.
        const auto [riderCol, riderRow] = live.cellOf(rider);
        left = std::clamp(left, riderCol - cols * 6 / 10, riderCol - cols * 4 / 10);
        top = std::clamp(top, riderRow - rows * 6 / 10, riderRow - rows * 4 / 10);
        MapWindow window(live, cols, rows, left, top);
        window.pin(from, decodeUtf8(" " + shop.name + " "), shopColor);
        window.pin(to, decodeUtf8(" " + order.destination + " "), kDestination);
        drawLabels(window, true);
        const bool arrived = frame == frames;
        window.marker(rider, arrived ? U" 到了 " : U" 外送 ");

        const std::string street = streetAt(features(), rider);
        const int done = 20 * frame / frames;
        const std::string bar = std::string(ansi::kPrice) + std::string(static_cast<std::size_t>(done), '=') +
                                (arrived ? "" : ">") + ansi::kMuted +
                                std::string(static_cast<std::size_t>(20 - done), '-') + ansi::kReset;
        const long remaining = std::lround((total - travelled) / 10) * 10;
        const std::string muted = ansi::kMuted;
        const std::string plain = ansi::kText;
        screen.show(window,
                    {zoneTitle("訂單 " + order.orderId, kDestination), "",
                     muted + "從", plain + shop.name + ansi::kReset,
                     muted + "送到", plain + order.destination + ansi::kReset, "",
                     bar, plain + std::to_string(100 * frame / frames) + "%" + ansi::kReset, "",
                     muted + "外送員在", plain + (arrived ? order.destination : street.empty() ? "小路上" : street) + ansi::kReset,
                     muted + "還有", plain + std::to_string(remaining) + " 公尺" + ansi::kReset, "",
                     muted + "餐點", plain + summarizeOrderItems(order) + ansi::kReset},
                    footerRows(arrived ? "到了！把餐點交給買家吧" : "外送中…", "",
                               arrived ? keycap("Enter", "回到派單中心") : ""));
        if (!arrived) {
            std::this_thread::sleep_for(mapFrameDelay());
        }
    }
    std::string line;
    readLine(input, line);
}

} // namespace cpl::food::ui
