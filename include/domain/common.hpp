#pragma once

#include <cstdint>
#include <string>
#include <vector>

// ============================================================================
// common.hpp
// 全組共用的核心資料結構、角色列舉、訂單/外送狀態與 ID 規範。
// 注意：所有組別在串接資料時，必須統一使用此檔案定義的型別與狀態，不可自行新增字串狀態。
// ============================================================================

namespace cpl::food {

// 使用者角色
enum class Role {
    Buyer,  // 買家
    Seller, // 賣家（店家）
    Driver  // 外送員
};

// 統一訂單狀態流轉順序：
// PendingSeller -> Preparing -> WaitingDriver -> AcceptedByDriver -> Delivering -> Completed
// （若賣家拒單或買家在未接單前取消，則轉為 Cancelled）
enum class OrderStatus {
    PendingSeller,    // 待賣家確認（買家剛結帳建立訂單）
    Preparing,        // 備餐中（賣家已接單）
    WaitingDriver,    // 等待外送員（賣家備餐完成，開放外送員接單）
    AcceptedByDriver, // 外送員已接單（外送員前往店家取餐中）
    Delivering,       // 配送中（外送員已取餐，正送往買家）
    Completed,        // 已完成（外送員已送達）
    Cancelled         // 已取消
};

// 外送任務狀態（與 OrderStatus 連動更新）
enum class DeliveryStatus {
    Assigned,   // 已指派／外送員已接單（對應 OrderStatus::AcceptedByDriver）
    PickedUp,   // 已取餐（準備進入配送）
    Delivering, // 配送中（對應 OrderStatus::Delivering）
    Delivered,  // 已送達（對應 OrderStatus::Completed）
    Cancelled   // 已取消（對應 OrderStatus::Cancelled）
};

// ID 命名慣例（建議透過 Storage::nextId 產生，維持固定前綴 + 4位數字）：
// User:     U0001
// Shop:     S0001
// Product:  P0001
// Order:    O0001
// Delivery: D0001

struct User {
    std::string userId;
    std::string username;
    std::string password; // 課程展示用簡化明文欄位
    Role role = Role::Buyer;
};

struct Shop {
    std::string shopId;
    std::string sellerId; // 擁有此店家的賣家 userId
    std::string name;
    std::string address;
    bool isOpen = true;   // true = 營業中（買家可瀏覽下單）；false = 休息中
    std::string category{};
    double lat = 0; // 地圖座標；(0, 0) = 尚未標示位置
    double lng = 0;
};

struct Product {
    std::string productId;
    std::string shopId;      // 所屬店家 shopId
    std::string name;
    int price = 0;           // 商品單價（必須 > 0）
    bool isAvailable = true; // true = 上架供應中；false = 已下架或售完
    std::string category{};
    bool isVegetarian = false;
    int spicyLevel = 0;
    std::string allergens{};
};

struct OrderItem {
    std::string productId;
    std::string productName; // 下單當下的商品名稱快照（避免賣家日後改名影響歷史訂單）
    int quantity = 1;        // 購買數量（必須 >= 1）
    int unitPrice = 0;       // 下單當下的單價快照（避免賣家日後調價影響歷史訂單）
    std::string note;        // 客製化備註（例如：少冰、不要香菜；可為空字串）
};

struct Order {
    std::string orderId;
    std::string buyerId;
    std::string shopId;
    int totalPrice = 0; // 所有 OrderItem 的 (unitPrice * quantity) 總和
    OrderStatus status = OrderStatus::PendingSeller;
    std::string createdAt; // 簡化時間字串，例如 "2026-12-07 21:00"
    std::vector<OrderItem> items;
    std::string destination{}; // 送達地點名稱；空字串 = 未指定
    double destinationLat = 0;
    double destinationLng = 0;
};

struct Delivery {
    std::string deliveryId;
    std::string orderId;  // 對應的訂單 orderId（一筆訂單對應一筆外送紀錄）
    std::string driverId; // 接單的外送員 userId；尚未有外送員接單時為空字串 ""
    DeliveryStatus deliveryStatus = DeliveryStatus::Assigned;
};

// Enum 與字串轉換輔助函式（實作統一放在 src/storage/storage.cpp 或 src/common.cpp）
// 用途：存檔時轉成固定英文字串寫入 txt；讀檔時解析回 enum（解析失敗回傳 false）
std::string toString(Role role);
bool tryParseRole(const std::string& str, Role& outRole);

std::string toString(OrderStatus status);
bool tryParseOrderStatus(const std::string& str, OrderStatus& outStatus);

std::string toString(DeliveryStatus status);
bool tryParseDeliveryStatus(const std::string& str, DeliveryStatus& outStatus);

} // namespace cpl::food