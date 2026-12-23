#pragma once

#include "domain/common.hpp"
#include <string>
#include <vector>

// ============================================================================
// driver.hpp
// 外送員組核心商業邏輯介面（純資料處理，不可在此檔案的實作中直接呼叫 cin / cout）。
// 負責：查看待接訂單、接受配送任務（防重複接單）、推進取餐／配送／送達狀態、
//       取餐前棄單釋出、外送費計算、待接訂單排序與外送員收益績效統計。
// ============================================================================

namespace cpl::food {

// 取得所有目前可接的訂單：
// - 條件：order.status == OrderStatus::WaitingDriver，且對應的 delivery.driverId 為空字串 ""
std::vector<Order> getAvailableOrdersForDriver(const std::vector<Order>& orders,
                                               const std::vector<Delivery>& deliveries);

// 外送員接受配送任務：
// - 前置條件：order.status == WaitingDriver 且 delivery.driverId 為空（防止重複接單）
// - 狀態變更：delivery.driverId = driverId、delivery.deliveryStatus = Assigned、
//            order.status = AcceptedByDriver
// - 若不符合條件，回傳 false 並設定 errMsg
bool acceptDelivery(const std::string& driverId,
                    Order& order,
                    Delivery& delivery,
                    std::string& errMsg);

// 外送員更新配送進度（必須按順序推進，不可跳躍或倒退）：
// - 1. 確認 delivery.driverId == driverId（只能更新自己接的單）
// - 2. PickedUp：僅允許在 AcceptedByDriver 時呼叫 -> deliveryStatus 設為 PickedUp
// - 3. Delivering：僅允許在 PickedUp 時呼叫 -> deliveryStatus 設為 Delivering，order.status 同步改為 Delivering
// - 4. Delivered：僅允許在 Delivering 時呼叫 -> deliveryStatus 設為 Delivered，order.status 同步改為 Completed
// - 若狀態順序不合法，回傳 false 並設定 errMsg
bool updateDeliveryProgress(const std::string& driverId,
                            DeliveryStatus nextStatus,
                            Order& order,
                            Delivery& delivery,
                            std::string& errMsg);

// 查詢指定外送員名下的所有配送任務紀錄（delivery.driverId == driverId）
std::vector<Delivery> getDeliveriesByDriver(const std::vector<Delivery>& deliveries,
                                            const std::string& driverId);

// ==========================================
// 擴充功能：棄單釋出、外送費計算、排序、篩選與收益統計
// ==========================================

struct DriverFeePolicy {
    int baseFee = 35;              // 基本外送費
    int perItemBonus = 5;          // 每多 1 份餐點加給（不含第 1 份）
    int highValueThreshold = 300;  // 大額訂單加給門檻
    int highValueBonus = 15;       // 達門檻之大額訂單加給
};

enum class DriverOrderSort {
    OldestFirst,
    HighestFee,
    HighestOrderTotal
};

struct DriverEarningsStats {
    int totalAssigned = 0;         // 名下總配送任務數
    int activeCount = 0;           // 進行中（Assigned / PickedUp / Delivering）
    int deliveredCount = 0;        // 已送達數
    int cancelledCount = 0;        // 已取消數
    long long totalEarnings = 0;   // 已送達訂單累計外送費收入
    long long estimatedActive = 0; // 進行中訂單預估外送費
    int averageFee = 0;            // 已送達平均每單收入（無完成單則為 0）
};

// 外送員於取餐前釋出（棄單）已接任務，將訂單退回待接單池：
// - 僅允許在 delivery.driverId == driverId 且 order.status == AcceptedByDriver、
//   delivery.deliveryStatus == Assigned（尚未取餐）時呼叫
// - 成功時清空 delivery.driverId，並將 order.status 重設為 WaitingDriver
bool releaseDelivery(const std::string& driverId,
                     Order& order,
                     Delivery& delivery,
                     std::string& errMsg);

// 計算單筆訂單的外送員配送費（採 long long 防溢位）
int calculateDeliveryFee(const Order& order, const DriverFeePolicy& policy = {});

// 依指定條件排序可接訂單（具確定性 tie-break）
std::vector<Order> sortAvailableOrdersForDriver(const std::vector<Order>& availableOrders,
                                                DriverOrderSort sortOrder,
                                                const DriverFeePolicy& policy = {});

// 查詢指定外送員目前進行中的配送任務（Assigned / PickedUp / Delivering）
std::vector<Delivery> getActiveDeliveriesByDriver(const std::vector<Delivery>& deliveries,
                                                  const std::string& driverId);

// 查詢指定外送員已完成的配送任務（Delivered）
std::vector<Delivery> getCompletedDeliveriesByDriver(const std::vector<Delivery>& deliveries,
                                                     const std::string& driverId);

// 計算外送員收益與配送績效統計
DriverEarningsStats calculateDriverEarnings(const std::vector<Order>& orders,
                                            const std::vector<Delivery>& deliveries,
                                            const std::string& driverId,
                                            const DriverFeePolicy& policy = {});

} // namespace cpl::food
