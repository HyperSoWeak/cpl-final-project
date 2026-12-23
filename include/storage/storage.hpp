#pragma once

#include "domain/common.hpp"
#include <filesystem>
#include <string>
#include <vector>

// ============================================================================
// storage.hpp
// 負責所有資料的檔案持久化讀寫（僅使用 C++ 標準函式庫 <fstream> 與 <filesystem>）。
//
// 【統一檔案格式規範】
// 為避免名稱、地址或備註中含有逗號 ',' 造成分割錯誤，全組統一使用 '|' 作為欄位分隔符號。
// 若欄位內容本身包含 '|' 或換行符號，存檔前需轉義（例如 '|' -> "\|"、'\n' -> "\n"）。
//
// 1. data/users.txt:
//    userId|username|password|role
//    範例：U0001|alice|1234|Buyer
//
// 2. data/shops.txt:
//    shopId|sellerId|name|address|isOpen[|category]
//    範例：S0001|U0002|台大公館牛肉麵|台北市大安區羅斯福路四段1號|1
//
// 3. data/products.txt:
//    productId|shopId|name|price|isAvailable[|category|isVegetarian|spicyLevel|allergens]
//    範例：P0001|S0001|紅燒牛肉麵|150|1
//
// 4. data/orders.txt（同時保存 Order 與對應的 Delivery 狀態）：
//    orderId|buyerId|shopId|totalPrice|status|createdAt|deliveryId|driverId|deliveryStatus|itemsEncoded
//    - itemsEncoded 格式：多筆商品以 ';' 分隔；單筆商品內部以 '^' 分隔：
//      productId^productName^quantity^unitPrice^note
//    範例：O0001|U0001|S0001|300|PendingSeller|2026-12-07 21:00|D0001||Assigned|P0001^紅燒牛肉麵^2^150^加辣
// ============================================================================

namespace cpl::food {

struct StoragePaths {
    std::filesystem::path usersFile = std::filesystem::path("data") / "users.txt";
    std::filesystem::path shopsFile = std::filesystem::path("data") / "shops.txt";
    std::filesystem::path productsFile = std::filesystem::path("data") / "products.txt";
    std::filesystem::path ordersFile = std::filesystem::path("data") / "orders.txt";
};

class Storage {
public:
    explicit Storage(StoragePaths paths = {});

    // 確保 data/ 資料夾存在；若不存在則自動建立
    bool ensureDataDir() const;

    // 讀取與寫入使用者資料（讀檔失敗或格式損毀時回傳 false，並將原因填入 errMsg）
    bool loadUsers(std::vector<User>& outUsers, std::string& errMsg) const;
    bool saveUsers(const std::vector<User>& users, std::string& errMsg) const;

    // 讀取與寫入店家資料
    bool loadShops(std::vector<Shop>& outShops, std::string& errMsg,
                   std::vector<std::string>* legacyIds = nullptr) const;
    bool saveShops(const std::vector<Shop>& shops, std::string& errMsg) const;

    // 讀取與寫入商品資料
    bool loadProducts(std::vector<Product>& outProducts, std::string& errMsg,
                      std::vector<std::string>* legacyIds = nullptr) const;
    bool saveProducts(const std::vector<Product>& products, std::string& errMsg) const;

    // 讀取與寫入訂單及外送紀錄（確保跨角色登入後能看到同一筆訂單的最新狀態）
    bool loadOrders(std::vector<Order>& outOrders, std::vector<Delivery>& outDeliveries, std::string& errMsg) const;
    bool saveOrders(const std::vector<Order>& orders, const std::vector<Delivery>& deliveries, std::string& errMsg) const;

    // 工具函式：根據現有 ID 列表產生下一個流水號 ID
    // 範例：prefix = "O", existingIds = {"O0001", "O0002"} -> 回傳 "O0003"
    static std::string nextId(const std::string& prefix, const std::vector<std::string>& existingIds);

private:
    StoragePaths paths_;
};

} // namespace cpl::food