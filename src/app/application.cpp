#include "app/application.hpp"

#include "domain/id.hpp"
#include "storage/catalog.hpp"
#include "storage/storage.hpp"
#include "ui/map.hpp"
#include "ui/menu.hpp"

#include <algorithm>
#include <filesystem>
#include <map>
#include <ostream>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cpl::food {
namespace {

bool isLegacyPresetShopName(std::string_view name) {
    static constexpr std::string_view kLegacyPresetNames[] = {
        "大福利排骨大王 公館店",
        "好漾盒子 好吃",
        "朕點麻小麵 汀州店",
        "永康牛肉麵",
        "光一肆號",
        "鱷吐司 A Toast",
        "小旺號 - 公館店",
        "龜記茗品 公館店",
        "新卡莎素食西餐廳",
        "妙觀音素食-公館汀州店",
    };
    return std::ranges::any_of(kLegacyPresetNames, [&](std::string_view preset) {
        return preset == name;
    });
}

bool shouldMigrateLegacyPresetCatalog(const std::vector<Shop>& loadedShops,
                                      const std::vector<Shop>& seedShops) {
    if (loadedShops.empty() || seedShops.size() < 10) {
        return false;
    }
    const bool seedHasMapCoords = std::ranges::any_of(seedShops, [](const Shop& s) {
        return s.lat != 0 || s.lng != 0;
    });
    if (!seedHasMapCoords) {
        return false;
    }
    std::set<std::string_view> seedNames;
    for (const auto& s : seedShops) {
        seedNames.insert(s.name);
    }
    int obsoletePresetMatches = 0;
    for (const auto& s : loadedShops) {
        if (s.sellerId == "U0002" && isLegacyPresetShopName(s.name) && !seedNames.contains(s.name)) {
            ++obsoletePresetMatches;
        }
    }
    return obsoletePresetMatches >= 3;
}

void migrateLegacyPresetCatalog(ApplicationState& state,
                                const std::vector<Shop>& seedShops,
                                const std::vector<Product>& seedProducts) {
    std::set<std::string> legacyShopIds;
    std::vector<Shop> customShops;
    for (const auto& s : state.shops) {
        if (s.sellerId == "U0002" && isLegacyPresetShopName(s.name)) {
            legacyShopIds.insert(s.shopId);
        } else {
            customShops.push_back(s);
        }
    }

    std::vector<Shop> newShops = seedShops;
    std::vector<std::string> usedShopIds;
    usedShopIds.reserve(newShops.size() + customShops.size());
    std::set<std::string> usedShopIdSet;
    for (const auto& s : newShops) {
        usedShopIds.push_back(s.shopId);
        usedShopIdSet.insert(s.shopId);
    }

    std::map<std::string, std::string> remappedShopIds;
    for (auto& custom : customShops) {
        const std::string oldId = custom.shopId;
        if (usedShopIdSet.contains(custom.shopId)) {
            custom.shopId = nextId("S", usedShopIds);
        }
        usedShopIds.push_back(custom.shopId);
        usedShopIdSet.insert(custom.shopId);
        remappedShopIds[oldId] = custom.shopId;
        newShops.push_back(std::move(custom));
    }

    std::vector<Product> newProducts = seedProducts;
    std::vector<std::string> usedProductIds;
    usedProductIds.reserve(newProducts.size() + state.products.size());
    std::set<std::string> usedProductIdSet;
    for (const auto& p : newProducts) {
        usedProductIds.push_back(p.productId);
        usedProductIdSet.insert(p.productId);
    }
    for (auto p : state.products) {
        if (legacyShopIds.contains(p.shopId)) {
            continue;
        }
        if (const auto it = remappedShopIds.find(p.shopId); it != remappedShopIds.end()) {
            p.shopId = it->second;
        }
        if (usedProductIdSet.contains(p.productId)) {
            p.productId = nextId("P", usedProductIds);
        }
        usedProductIds.push_back(p.productId);
        usedProductIdSet.insert(p.productId);
        newProducts.push_back(std::move(p));
    }

    std::set<std::string> keptOrderIds;
    std::vector<Order> newOrders;
    for (auto o : state.orders) {
        if (legacyShopIds.contains(o.shopId)) {
            continue;
        }
        if (const auto it = remappedShopIds.find(o.shopId); it != remappedShopIds.end()) {
            o.shopId = it->second;
        }
        keptOrderIds.insert(o.orderId);
        newOrders.push_back(std::move(o));
    }

    std::vector<Delivery> newDeliveries;
    for (auto d : state.deliveries) {
        if (keptOrderIds.contains(d.orderId)) {
            newDeliveries.push_back(std::move(d));
        }
    }

    state.shops = std::move(newShops);
    state.products = std::move(newProducts);
    state.orders = std::move(newOrders);
    state.deliveries = std::move(newDeliveries);
}

bool loadApplication(const Storage& storage, const StoragePaths& paths,
                     const std::filesystem::path& executablePath,
                     ApplicationState& state, bool& outMigrated, std::string& error) {
    outMigrated = false;
    std::vector<std::string> legacyShops;
    std::vector<std::string> legacyProducts;
    if (!storage.loadUsers(state.users, error) ||
        !storage.loadShops(state.shops, error, &legacyShops) ||
        !storage.loadProducts(state.products, error, &legacyProducts) ||
        !storage.loadOrders(state.orders, state.deliveries, error)) {
        return false;
    }

    std::error_code ec;
    const auto missing = [&](const std::filesystem::path& path) {
        const bool exists = std::filesystem::exists(path, ec);
        if (ec) {
            error = path.string() + "：" + ec.message();
        }
        return !exists && !ec;
    };
    const bool seedUsers = missing(paths.usersFile);
    const bool seedShops = missing(paths.shopsFile);
    const bool seedProducts = missing(paths.productsFile);
    if (!error.empty()) {
        return false;
    }

    if (seedUsers) {
        state.users = {
            {"U0001", "buyer", "1234", Role::Buyer},
            {"U0002", "seller", "1234", Role::Seller},
            {"U0003", "driver", "1234", Role::Driver},
        };
    }

    std::vector<Shop> seedShopList;
    std::vector<Product> seedProductList;
    loadSeedCatalog(seedShopList, seedProductList, executablePath);
    state.defaultShopIds.clear();
    state.defaultShopIds.reserve(seedShopList.size());
    for (const auto& seedShop : seedShopList) {
        state.defaultShopIds.push_back(seedShop.shopId);
    }

    if (!seedShops && shouldMigrateLegacyPresetCatalog(state.shops, seedShopList)) {
        migrateLegacyPresetCatalog(state, seedShopList, seedProductList);
        outMigrated = true;
        return true;
    }

    // Saves from before the map have no coordinates.
    for (auto& shop : state.shops) {
        const auto seed = std::ranges::find(seedShopList, shop.name, &Shop::name);
        if (shop.lat == 0 && shop.lng == 0 && seed != seedShopList.end()) {
            shop.lat = seed->lat;
            shop.lng = seed->lng;
        }
    }

    if (seedShops || seedProducts || !legacyShops.empty() || !legacyProducts.empty()) {
        if (seedProducts) {
            // A previous save may have written shops before it could write products.
            if (!seedShops) {
                std::erase_if(seedProductList, [&](const Product& product) {
                    const auto seedShop = std::ranges::find(seedShopList, product.shopId, &Shop::shopId);
                    const auto shop = std::ranges::find(state.shops, product.shopId, &Shop::shopId);
                    return seedShop == seedShopList.end() || shop == state.shops.end() || shop->name != seedShop->name;
                });
            }
            state.products = std::move(seedProductList);
        }
        if (seedShops) {
            state.shops = seedShopList;
        } else {
            for (const auto& id : legacyShops) {
                const auto shop = std::ranges::find(state.shops, id, &Shop::shopId);
                const auto seed = std::ranges::find(seedShopList, id, &Shop::shopId);
                if (shop != state.shops.end() && seed != seedShopList.end() && seed->name == shop->name) {
                    shop->category = seed->category;
                }
            }
        }

        // Recover metadata only for catalog items that still match the seed.
        for (const auto& id : legacyProducts) {
            const auto product = std::ranges::find(state.products, id, &Product::productId);
            const auto seed = std::ranges::find(seedProductList, id, &Product::productId);
            if (product == state.products.end() || seed == seedProductList.end() ||
                seed->shopId != product->shopId || seed->name != product->name) {
                continue;
            }
            const auto shop = std::ranges::find(state.shops, product->shopId, &Shop::shopId);
            const auto seedShop = std::ranges::find(seedShopList, product->shopId, &Shop::shopId);
            if (shop != state.shops.end() && seedShop != seedShopList.end() && seedShop->name == shop->name) {
                product->category = seed->category;
                product->isVegetarian = seed->isVegetarian;
                product->spicyLevel = seed->spicyLevel;
                product->allergens = seed->allergens;
            }
        }
    }

    return true;
}

} // namespace

int runApplication(std::istream& input, std::ostream& output, std::ostream& errors,
                   const std::filesystem::path& executablePath, const StoragePaths& paths) {
    const Storage storage(paths);
    ApplicationState state;
    bool migrated = false;
    std::string error;
    if (!loadApplication(storage, paths, executablePath, state, migrated, error)) {
        errors << "載入資料失敗：" << error << '\n';
        return 1;
    }

    ui::setMapFile(findRawDataFile("ntu_map.txt", executablePath));

    const auto saveChanges = [&](std::string& saveError) {
        return storage.saveUsers(state.users, saveError) &&
               storage.saveShops(state.shops, saveError) &&
               storage.saveProducts(state.products, saveError) &&
               storage.saveOrders(state.orders, state.deliveries, saveError);
    };
    if (migrated && !saveChanges(error)) {
        errors << "升級資料失敗：" << error << '\n';
        return 1;
    }
    return runMainMenu(input, output, errors, state, saveChanges) ? 0 : 1;
}

} // namespace cpl::food
