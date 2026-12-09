#pragma once

#include "common.hpp"
#include <string>
#include <vector>

// ============================================================================
// buyer.hpp
// 買家組核心商業邏輯介面（純資料處理，不可在此檔案的實作中直接呼叫 cin / cout）。
// 負責：瀏覽營業中店家與菜單、購物車增刪改與計價、結帳建立訂單、查詢個人訂單。
// ============================================================================

namespace cpl::food {

struct CartItem {
    std::string productId;
    std::string productName;
    int unitPrice = 0;
    int quantity = 0;
    std::string note;
};

struct Cart {
    std::string shopId; // 紀錄目前購物車綁定的店家 ID（空字串代表購物車為空）
    std::vector<CartItem> items;

    bool empty() const { return items.empty(); }
    int totalPrice() const; // 計算購物車內所有品項的 (unitPrice * quantity) 總和
};

// 篩選出目前正在營業中的店家（shop.isOpen == true）
std::vector<Shop> getOpenShops(const std::vector<Shop>& shops);

// 篩選出指定店家的上架商品（product.shopId == shopId && product.isAvailable == true）
std::vector<Product> getAvailableProductsByShop(const std::vector<Product>& products, const std::string& shopId);

// 加入商品至購物車：
// - 規則 1：quantity 必須 > 0，且 product.isAvailable 必須為 true
// - 規則 2：同一台購物車只能放「同一家店」的商品；若加入不同店家的商品，回傳 false 並設定 errMsg
// - 規則 3：若相同 productId 與 note 已存在，則直接累加數量
bool addToCart(Cart& cart, const Product& product, int quantity, const std::string& note, std::string& errMsg);

// 修改購物車內指定商品的數量：
// - 若 newQuantity <= 0，可直接移除該商品（或視為無效輸入，依實作統一並於 errMsg 說明）
// - 若找不到 productId，回傳 false 並設定 errMsg
bool updateCartQuantity(Cart& cart, const std::string& productId, int newQuantity, std::string& errMsg);

// 從購物車移除指定商品；若購物車因此清空，需同時重設 cart.shopId = ""
bool removeFromCart(Cart& cart, const std::string& productId, std::string& errMsg);

// 清空購物車並重設 cart.shopId = ""
void clearCart(Cart& cart);

// 購物車結帳並建立正式訂單：
// - 檢查購物車不可為空，否則回傳 false 並設定 errMsg
// - 自動產生新的 Order（狀態為 PendingSeller）與對應的初始 Delivery（driverId 為空）
// - 將新訂單加入 orders、新外送紀錄加入 deliveries、回傳建立好的 createdOrder，並清空 cart
bool checkoutCart(const std::string& buyerId,
                  Cart& cart,
                  std::vector<Order>& orders,
                  std::vector<Delivery>& deliveries,
                  Order& createdOrder,
                  std::string& errMsg);

// 查詢指定買家的所有歷史與進行中訂單（buyerId 相符）
std::vector<Order> getOrdersByBuyer(const std::vector<Order>& orders, const std::string& buyerId);

} // namespace cpl::food