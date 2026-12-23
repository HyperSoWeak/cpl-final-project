#include "app/application.hpp"

#include "storage/catalog.hpp"
#include "storage/storage.hpp"
#include "ui/map.hpp"
#include "ui/menu.hpp"

#include <algorithm>
#include <filesystem>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

namespace cpl::food {
namespace {

bool matchesSeedShopName(const std::string& loadedName, const std::string& seedName) {
    return loadedName == seedName ||
           loadedName.starts_with(seedName + " ") ||
           loadedName.starts_with(seedName + "-");
}

bool loadApplication(const Storage& storage, const StoragePaths& paths,
                     const std::filesystem::path& executablePath,
                     ApplicationState& state, std::string& error) {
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
    if (seedShops) {
        for (const auto& seedShop : seedShopList) {
            state.defaultShopIds.push_back(seedShop.shopId);
        }
    } else {
        for (const auto& loaded : state.shops) {
            if (loaded.sellerId != "U0002") {
                continue;
            }
            const bool matchedSeed = std::ranges::any_of(seedShopList, [&](const Shop& seedShop) {
                return matchesSeedShopName(loaded.name, seedShop.name);
            });
            if (matchedSeed) {
                state.defaultShopIds.push_back(loaded.shopId);
            }
        }
    }

    // Saves from before the map have no coordinates.
    for (auto& shop : state.shops) {
        if (shop.lat != 0 || shop.lng != 0) {
            continue;
        }
        const auto seed = std::ranges::find_if(seedShopList, [&](const Shop& s) {
            return matchesSeedShopName(shop.name, s.name);
        });
        if (seed != seedShopList.end()) {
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
    std::string error;
    if (!loadApplication(storage, paths, executablePath, state, error)) {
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
    return runMainMenu(input, output, errors, state, saveChanges) ? 0 : 1;
}

} // namespace cpl::food
