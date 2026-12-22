#pragma once

#include "common.hpp"
#include <filesystem>
#include "storage.hpp"
#include <string>
#include <vector>

// ============================================================================
// ui.hpp
// 終端機使用者介面與輸入驗證模組（僅使用標準 I/O 與 ANSI escape sequences）。
// 負責：處理所有選單顯示、安全讀取使用者輸入、登入／註冊流程，並呼叫各組商業邏輯函式。
// 注意：UI 層不應自行重寫商業邏輯（例如不可在 UI 裡直接計算購物車總價或繞過狀態檢查）。
// ============================================================================

namespace cpl::food {

// 安全讀取指定範圍內的整數 [minVal, maxVal]：
// - 處理使用者輸入非數字、空白或超出範圍的情況，避免 std::cin 進入 fail 狀態造成無窮迴圈
// - 若使用者輸入取消指令或達到重試上限可回傳 false
bool readIntInRange(const std::string& prompt, int minVal, int maxVal, int& outVal);

// 安全讀取一行文字並去除前後空白字元（使用 std::getline）
std::string readLineTrimmed(const std::string& prompt);

// 登入流程：輸入帳號與密碼，比對 users 列表；成功時填入 outLoggedInUser 並回傳 true
bool loginFlow(const std::vector<User>& users, User& outLoggedInUser);

// 註冊流程：輸入新帳號、密碼與選擇角色（Buyer / Seller / Driver），
// 檢查帳號不可重複後加入 users，填入 outNewUser 並回傳 true
bool registerFlow(std::vector<User>& users, User& outNewUser);

// 買家主選單迴圈（瀏覽店家菜單、管理購物車與結帳、查看個人訂單）
void runBuyerMenu(User& currentUser,
                  std::vector<Shop>& shops,
                  std::vector<Product>& products,
                  std::vector<Order>& orders,
                  std::vector<Delivery>& deliveries);

// 賣家主選單迴圈（管理店家營業與商品菜單、查看與處理訂單）
void runSellerMenu(User& currentUser,
                   std::vector<Shop>& shops,
                   std::vector<Product>& products,
                   std::vector<Order>& orders,
                   std::vector<Delivery>& deliveries);

// 從 data/raw/*.csv 載入展示用店家與商品（若找不到檔案則回傳內建預設菜單）
bool loadSeedCatalog(std::vector<Shop>& outShops, std::vector<Product>& outProducts,
                     const std::filesystem::path& exePath = {});

// 僅從 data/raw/*.csv 補載 UI 顯示用中繼資料（分類、素食、辣度、過敏原），不覆蓋已載入的 shops/products
void loadSeedMetadataOnly(const std::vector<Shop>& shops, const std::vector<Product>& products,
                          const std::filesystem::path& exePath = {});

// 透過 Storage 一次保存所有系統資料（users、shops、products、orders 與 deliveries）
bool saveAllData(const Storage& storage,
                 const std::vector<User>& users,
                 const std::vector<Shop>& shops,
                 const std::vector<Product>& products,
                 const std::vector<Order>& orders,
                 const std::vector<Delivery>& deliveries,
                 std::string& errMsg);

// 系統主選單迴圈（串接買家／賣家／外送員模式、登入與註冊，共用同一份即時訂單與商品資料）
void runMainMenu(std::vector<User>& users,
                 std::vector<Shop>& shops,
                 std::vector<Product>& products,
                 std::vector<Order>& orders,
                 std::vector<Delivery>& deliveries);

// 外送員主選單迴圈（查看可接訂單、接單、更新配送狀態、查看歷史配送）
void runDriverMenu(User& currentUser,
                   const std::vector<Shop>& shops,
                   std::vector<Order>& orders,
                   std::vector<Delivery>& deliveries);

} // namespace cpl::food