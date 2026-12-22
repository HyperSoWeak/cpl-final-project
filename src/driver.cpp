#include "driver.hpp"

#include <algorithm>
#include <iterator>
#include <map>
#include <ranges>

namespace cpl::food {

namespace {

bool isBlank(const std::string& text) {
    return std::ranges::all_of(text, [](unsigned char ch) {
        return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\f' || ch == '\v';
    });
}

} // namespace

std::vector<Order> getAvailableOrdersForDriver(const std::vector<Order>& orders,
                                               const std::vector<Delivery>& deliveries) {
    std::map<std::string, const Delivery*> deliveryByOrder;
    for (const auto& delivery : deliveries) {
        deliveryByOrder[delivery.orderId] = &delivery;
    }

    std::vector<Order> available;
    for (const auto& order : orders) {
        if (order.status != OrderStatus::WaitingDriver) {
            continue;
        }
        const auto it = deliveryByOrder.find(order.orderId);
        if (it == deliveryByOrder.end()) {
            continue;
        }
        const Delivery& delivery = *it->second;
        if (delivery.driverId.empty() && delivery.deliveryStatus != DeliveryStatus::Cancelled) {
            available.push_back(order);
        }
    }
    return available;
}

bool acceptDelivery(const std::string& driverId,
                    Order& order,
                    Delivery& delivery,
                    std::string& errMsg) {
    errMsg.clear();
    if (isBlank(driverId)) {
        errMsg = "外送員帳號資訊無效，無法接單。";
        return false;
    }
    if (delivery.orderId != order.orderId) {
        errMsg = "外送紀錄與訂單不符，無法接單。";
        return false;
    }
    if (order.status != OrderStatus::WaitingDriver) {
        errMsg = "只有等待外送員的訂單可以接單。";
        return false;
    }
    if (!delivery.driverId.empty()) {
        errMsg = "此訂單已被其他外送員接單。";
        return false;
    }
    if (delivery.deliveryStatus == DeliveryStatus::Cancelled) {
        errMsg = "此訂單的外送任務已取消，無法接單。";
        return false;
    }

    delivery.driverId = driverId;
    delivery.deliveryStatus = DeliveryStatus::Assigned;
    order.status = OrderStatus::AcceptedByDriver;
    return true;
}

bool updateDeliveryProgress(const std::string& driverId,
                            DeliveryStatus nextStatus,
                            Order& order,
                            Delivery& delivery,
                            std::string& errMsg) {
    errMsg.clear();
    if (isBlank(driverId)) {
        errMsg = "外送員帳號資訊無效。";
        return false;
    }
    if (delivery.orderId != order.orderId) {
        errMsg = "外送紀錄與訂單不符，無法更新狀態。";
        return false;
    }
    if (delivery.driverId != driverId) {
        errMsg = "您只能更新自己接下的配送任務。";
        return false;
    }

    switch (nextStatus) {
        case DeliveryStatus::PickedUp:
            if (order.status != OrderStatus::AcceptedByDriver ||
                delivery.deliveryStatus != DeliveryStatus::Assigned) {
                errMsg = "只有已接單且尚未取餐的任務可以標記為已取餐。";
                return false;
            }
            delivery.deliveryStatus = DeliveryStatus::PickedUp;
            return true;

        case DeliveryStatus::Delivering:
            if (order.status != OrderStatus::AcceptedByDriver ||
                delivery.deliveryStatus != DeliveryStatus::PickedUp) {
                errMsg = "請先標記已取餐，再開始配送。";
                return false;
            }
            delivery.deliveryStatus = DeliveryStatus::Delivering;
            order.status = OrderStatus::Delivering;
            return true;

        case DeliveryStatus::Delivered:
            if (order.status != OrderStatus::Delivering ||
                delivery.deliveryStatus != DeliveryStatus::Delivering) {
                errMsg = "只有配送中的任務可以標記為已送達。";
                return false;
            }
            delivery.deliveryStatus = DeliveryStatus::Delivered;
            order.status = OrderStatus::Completed;
            return true;

        case DeliveryStatus::Assigned:
        case DeliveryStatus::Cancelled:
            errMsg = "不合法的配送進度目標狀態。";
            return false;
    }

    errMsg = "未知的配送狀態。";
    return false;
}

std::vector<Delivery> getDeliveriesByDriver(const std::vector<Delivery>& deliveries,
                                            const std::string& driverId) {
    std::vector<Delivery> result;
    std::ranges::copy_if(deliveries, std::back_inserter(result),
                         [&](const Delivery& d) { return d.driverId == driverId; });
    return result;
}

} // namespace cpl::food
