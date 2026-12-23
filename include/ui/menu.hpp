#pragma once

#include "domain/buyer.hpp"
#include <functional>
#include <iosfwd>
#include <string>
#include <vector>

// ============================================================================
// ui.hpp
// 終端機使用者介面與輸入驗證模組（僅使用標準 I/O 與 ANSI escape sequences）。
// 負責：處理所有選單顯示、安全讀取使用者輸入、登入／註冊流程，並呼叫各組商業邏輯函式。
// 注意：UI 層不應自行重寫商業邏輯（例如不可在 UI 裡直接計算購物車總價或繞過狀態檢查）。
// ============================================================================

namespace cpl::food {

struct ApplicationState;

// Role menus report whether persistent application data changed.
// 買家主選單迴圈（瀏覽店家菜單、管理購物車與結帳、查看個人訂單）
bool runBuyerMenu(std::istream& input, std::ostream& output,
                  const User& currentUser,
                  BuyerPreferences& prefs,
                  std::vector<Shop>& shops,
                  std::vector<Product>& products,
                  std::vector<Order>& orders,
                  std::vector<Delivery>& deliveries);

// 賣家主選單迴圈（管理店家營業與商品菜單、查看與處理訂單）
bool runSellerMenu(std::istream& input, std::ostream& output,
                   User& currentUser,
                   std::vector<Shop>& shops,
                   std::vector<Product>& products,
                   std::vector<Order>& orders,
                   std::vector<Delivery>& deliveries,
                   const std::vector<std::string>& defaultShopIds = {});

// 系統主選單迴圈（串接買家／賣家／外送員模式、登入與註冊，共用同一份即時訂單與商品資料）
bool runMainMenu(std::istream& input, std::ostream& output, std::ostream& errors,
                 ApplicationState& state, const std::function<bool(std::string&)>& saveChanges);

// 外送員主選單迴圈（查看可接訂單、接單、更新配送狀態、查看歷史配送）
bool runDriverMenu(std::istream& input, std::ostream& output,
                   const User& currentUser,
                   const std::vector<Shop>& shops,
                   std::vector<Order>& orders,
                   std::vector<Delivery>& deliveries);

// 個人帳號總覽與歷史紀錄（一次查看買家／賣家／外送三端收支與歷史紀錄）
void runAccountOverviewMenu(std::istream& input, std::ostream& output,
                            const User& activeBuyer,
                            const User& activeSeller,
                            const User& activeDriver,
                            const std::vector<Shop>& shops,
                            const std::vector<Order>& orders,
                            const std::vector<Delivery>& deliveries,
                            const std::vector<std::string>& defaultShopIds = {});

} // namespace cpl::food