#pragma once

#include "common.hpp"
#include <string>
#include <vector>

// ============================================================================
// seller.hpp
// 賣家組核心商業邏輯介面（純資料處理，不可在此檔案的實作中直接呼叫 cin / cout）。
// 負責：設定店家營業狀態、菜單商品新增／修改／上下架、處理買家訂單狀態。
// ============================================================================

namespace cpl::food {

// 設定店家營業狀態（true = 開店接單，false = 暫停營業）
bool toggleShopOpen(Shop& shop, bool isOpen);

// 新增商品至指定店家：
// - 檢查 name 不可為空、price 必須 > 0，否則回傳 false 並設定 errMsg
// - 自動產生新的 productId，加入 products 並透過 created 回傳
bool addProduct(std::vector<Product>& products,
                const std::string& shopId,
                const std::string& name,
                int price,
                Product& created,
                std::string& errMsg);

// 修改現有商品的名稱與價格：
// - 找不到 productId、name 為空或 price <= 0 時，回傳 false 並設定 errMsg
bool editProduct(std::vector<Product>& products,
                 const std::string& productId,
                 const std::string& name,
                 int price,
                 std::string& errMsg);

// 設定商品上架（true）或下架（false）；找不到 productId 時回傳 false
bool setProductAvailability(std::vector<Product>& products,
                            const std::string& productId,
                            bool isAvailable,
                            std::string& errMsg);

// 取得屬於指定店家的所有訂單（shopId 相符）
std::vector<Order> getOrdersByShop(const std::vector<Order>& orders, const std::string& shopId);

// 賣家接受訂單：
// - 前置條件：order.status 必須為 PendingSeller，否則回傳 false 並設定 errMsg
// - 狀態變更：PendingSeller -> Preparing
bool acceptOrder(Order& order, std::string& errMsg);

// 賣家拒絕訂單：
// - 前置條件：order.status 必須為 PendingSeller，否則回傳 false 並設定 errMsg
// - 狀態變更：order.status -> Cancelled，且同步將 delivery.deliveryStatus -> Cancelled
bool rejectOrder(Order& order, Delivery& delivery, std::string& errMsg);

// 賣家完成備餐，通知外送員可來取餐：
// - 前置條件：order.status 必須為 Preparing，否則回傳 false 並設定 errMsg
// - 狀態變更：Preparing -> WaitingDriver
bool markReadyForDriver(Order& order, std::string& errMsg);

} // namespace cpl::food