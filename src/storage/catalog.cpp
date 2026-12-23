#include "storage/catalog.hpp"

#include "text.hpp"

#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>

namespace cpl::food {

namespace {

using text::parseInt;
using text::stripCr;
using text::toLowerAscii;
using text::trim;

// Blank or invalid coordinates leave the shop without a place on the map.
double parseCoordinate(const std::string& text) {
    std::istringstream in(text);
    double value = 0;
    return in >> value ? value : 0;
}

std::vector<std::string> splitCsvLine(const std::string& raw) {
    const std::string line = stripCr(raw);
    std::vector<std::string> fields;
    std::string field;
    bool inQuotes = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char ch = line[i];
        if (ch == '"') {
            if (inQuotes && i + 1 < line.size() && line[i + 1] == '"') {
                field += '"';
                ++i;
            } else {
                inQuotes = !inQuotes;
            }
        } else if (ch == ',' && !inQuotes) {
            fields.push_back(field);
            field.clear();
        } else {
            field += ch;
        }
    }
    fields.push_back(field);
    return fields;
}

void populateFallbackCatalog(std::vector<Shop>& outShops, std::vector<Product>& outProducts) {
    outShops.clear();
    outProducts.clear();

    Shop shop{"S0001", "U0002", "公館招牌美食", "台北市大安區羅斯福路四段1號", true, "綜合"};
    outShops.push_back(shop);

    struct SeedDish {
        const char* category;
        const char* name;
        int price;
        bool veg;
        int spicy;
    };
    const std::vector<SeedDish> dishes = {
        {"飯食", "招牌滷肉飯",     45,  false, 0},
        {"便當", "酥炸雞排便當",   110, false, 0},
        {"麵食", "紅燒牛肉麵",     150, false, 1},
        {"飲品", "珍珠奶茶",       60,  true,  0},
        {"小菜", "燙青菜",         40,  true,  0},
        {"麵食", "麻醬乾拌麵",     70,  true,  0},
        {"飲品", "冬瓜檸檬",       45,  true,  0},
        {"飯食", "控肉飯",         65,  false, 0},
    };

    for (std::size_t i = 0; i < dishes.size(); ++i) {
        std::ostringstream id;
        id << 'P' << std::setw(4) << std::setfill('0') << (i + 1);
        const std::string pid = id.str();
        outProducts.push_back(Product{pid, shop.shopId, dishes[i].name, dishes[i].price, true,
                                      dishes[i].category, dishes[i].veg, dishes[i].spicy});
    }
}

} // namespace

std::filesystem::path findRawDataFile(const std::string& filename,
                                      const std::filesystem::path& exePath) {
    std::vector<std::filesystem::path> candidates = {
        std::filesystem::path("data") / "raw" / filename,
        std::filesystem::path("..") / "data" / "raw" / filename,
        std::filesystem::path("..") / ".." / "data" / "raw" / filename,
    };
    if (!exePath.empty()) {
        const std::filesystem::path exeDir = exePath.parent_path();
        if (!exeDir.empty()) {
            candidates.push_back(exeDir / "data" / "raw" / filename);
            candidates.push_back(exeDir / ".." / "data" / "raw" / filename);
            candidates.push_back(exeDir / ".." / ".." / "data" / "raw" / filename);
        }
    }
    for (const auto& candidate : candidates) {
        std::error_code ec;
        if (std::filesystem::exists(candidate, ec) && !ec) {
            return candidate;
        }
    }
    return {};
}

void loadSeedCatalog(std::vector<Shop>& outShops,
                     std::vector<Product>& outProducts,
                     const std::filesystem::path& exePath) {
    const auto shopsPath = findRawDataFile("shops.csv", exePath);
    const auto productsPath = findRawDataFile("products.csv", exePath);
    if (shopsPath.empty() || productsPath.empty()) {
        populateFallbackCatalog(outShops, outProducts);
        return;
    }

    std::ifstream sf(shopsPath);
    std::ifstream pf(productsPath);
    if (!sf.is_open() || !pf.is_open()) {
        populateFallbackCatalog(outShops, outProducts);
        return;
    }

    outShops.clear();
    outProducts.clear();

    std::map<std::string, std::string> nameToShopId;
    std::string line;
    bool firstLine = true;
    int shopSeq = 1;
    while (std::getline(sf, line)) {
        line = stripCr(line);
        if (firstLine) {
            firstLine = false;
            continue;
        }
        if (trim(line).empty()) {
            continue;
        }
        const auto cols = splitCsvLine(line);
        if (cols.size() < 5) {
            continue;
        }
        std::ostringstream sid;
        sid << 'S' << std::setw(4) << std::setfill('0') << shopSeq++;
        const std::string shopId = sid.str();
        const std::string name = trim(cols[0]);
        const std::string address = trim(cols[1]);
        const std::string category = trim(cols[4]);
        outShops.push_back(Shop{shopId, "U0002", name, address, true, category,
                                parseCoordinate(trim(cols[2])), parseCoordinate(trim(cols[3]))});
        nameToShopId[name] = shopId;
    }

    firstLine = true;
    int prodSeq = 1;
    while (std::getline(pf, line)) {
        line = stripCr(line);
        if (firstLine) {
            firstLine = false;
            continue;
        }
        if (trim(line).empty()) {
            continue;
        }
        const auto cols = splitCsvLine(line);
        if (cols.size() < 6) {
            continue;
        }
        const std::string shopName = trim(cols[0]);
        const auto it = nameToShopId.find(shopName);
        if (it == nameToShopId.end()) {
            continue;
        }
        int price = 0;
        if (!parseInt(trim(cols[2]), price) || price <= 0) {
            continue;
        }
        int spicy = 0;
        const std::string spicyText = trim(cols[4]);
        if (!spicyText.empty() && (!parseInt(spicyText, spicy) || spicy < 0)) {
            continue;
        }
        const bool isVeg = (toLowerAscii(trim(cols[3])) == "yes");

        std::ostringstream pid;
        pid << 'P' << std::setw(4) << std::setfill('0') << prodSeq++;
        const std::string prodId = pid.str();
        const std::string shopId = it->second;
        outProducts.push_back(Product{prodId, shopId, trim(cols[1]), price, true, {},
                                      isVeg, spicy, trim(cols[5])});
    }

    if (outShops.empty() || outProducts.empty()) {
        populateFallbackCatalog(outShops, outProducts);
    }
}

} // namespace cpl::food
