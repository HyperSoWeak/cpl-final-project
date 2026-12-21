#pragma once

#include "common.hpp"
#include <string>
#include <vector>

// ============================================================================
// driver.hpp
// 外送員組核心商業邏輯介面（純資料處理，不可在此檔案的實作中直接呼叫 cin / cout）。
// 負責：查看待接訂單、接受配送任務（防重複接單）、推進取餐／配送／送達狀態。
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

} // namespace cpl::food