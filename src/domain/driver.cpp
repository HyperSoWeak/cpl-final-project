#include "domain/driver.hpp"

#include <algorithm>
#include <iterator>
#include <limits>
#include <map>
#include <unordered_map>
#include <ranges>

namespace cpl::food {

namespace {

bool isBlank(const std::string& text) {
    return std::ranges::all_of(text, [](unsigned char ch) {
        return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\f' || ch == '\v';
    });
}

int clampToNonNegativeInt(long long value) {
    if (value <= 0) {
        return 0;
    }
    if (value > static_cast<long long>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    return static_cast<int>(value);
}

bool isActiveDeliveryStatus(DeliveryStatus st) {
    return st == DeliveryStatus::Assigned ||
           st == DeliveryStatus::PickedUp ||
           st == DeliveryStatus::Delivering;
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
    if (isBlank(driverId)) {
        return result;
    }
    std::ranges::copy_if(deliveries, std::back_inserter(result),
                         [&](const Delivery& d) { return d.driverId == driverId; });
    return result;
}

bool releaseDelivery(const std::string& driverId,
                     Order& order,
                     Delivery& delivery,
                     std::string& errMsg) {
    errMsg.clear();
    if (isBlank(driverId)) {
        errMsg = "外送員 ID 不可為空。";
        return false;
    }
    if (delivery.orderId != order.orderId) {
        errMsg = "外送紀錄與訂單編號不符，無法棄單。";
        return false;
    }
    if (delivery.driverId != driverId) {
        errMsg = "僅限接單的外送員本人釋出此任務。";
        return false;
    }
    if (order.status != OrderStatus::AcceptedByDriver ||
        delivery.deliveryStatus != DeliveryStatus::Assigned) {
        errMsg = "僅限尚未取餐前可棄單釋出，取餐後請完成配送。";
        return false;
    }

    delivery.driverId.clear();
    delivery.deliveryStatus = DeliveryStatus::Assigned;
    order.status = OrderStatus::WaitingDriver;
    return true;
}

int calculateDeliveryFee(const Order& order, const DriverFeePolicy& policy) {
    long long totalQty = 0;
    for (const auto& item : order.items) {
        if (item.quantity > 0) {
            totalQty += item.quantity;
        }
    }
    const long long base = std::max(0, policy.baseFee);
    const long long extraItems = (totalQty > 1) ? (totalQty - 1) : 0;
    const long long perItem = std::max(0, policy.perItemBonus);
    const long long highBonus =
        (policy.highValueThreshold > 0 && order.totalPrice >= policy.highValueThreshold)
            ? std::max(0, policy.highValueBonus)
            : 0;

    // Guard multiplication against overflow before adding.
    long long itemBonus = 0;
    if (perItem > 0 && extraItems > std::numeric_limits<long long>::max() / perItem) {
        return std::numeric_limits<int>::max();
    }
    itemBonus = extraItems * perItem;

    const long long total = base + itemBonus + highBonus;
    return clampToNonNegativeInt(total);
}

std::vector<Order> sortAvailableOrdersForDriver(const std::vector<Order>& availableOrders,
                                                DriverOrderSort sortOrder,
                                                const DriverFeePolicy& policy) {
    std::vector<Order> sorted = availableOrders;
    switch (sortOrder) {
        case DriverOrderSort::OldestFirst:
            std::stable_sort(sorted.begin(), sorted.end(), [](const Order& a, const Order& b) {
                if (a.createdAt != b.createdAt) {
                    return a.createdAt < b.createdAt;
                }
                return a.orderId < b.orderId;
            });
            break;

        case DriverOrderSort::HighestFee:
            std::stable_sort(sorted.begin(), sorted.end(), [&](const Order& a, const Order& b) {
                const int feeA = calculateDeliveryFee(a, policy);
                const int feeB = calculateDeliveryFee(b, policy);
                if (feeA != feeB) {
                    return feeA > feeB;
                }
                if (a.totalPrice != b.totalPrice) {
                    return a.totalPrice > b.totalPrice;
                }
                return a.orderId < b.orderId;
            });
            break;

        case DriverOrderSort::HighestOrderTotal:
            std::stable_sort(sorted.begin(), sorted.end(), [](const Order& a, const Order& b) {
                if (a.totalPrice != b.totalPrice) {
                    return a.totalPrice > b.totalPrice;
                }
                return a.orderId < b.orderId;
            });
            break;
    }
    return sorted;
}

std::vector<Delivery> getActiveDeliveriesByDriver(const std::vector<Delivery>& deliveries,
                                                  const std::string& driverId) {
    std::vector<Delivery> result;
    if (isBlank(driverId)) {
        return result;
    }
    for (const auto& d : deliveries) {
        if (d.driverId == driverId && isActiveDeliveryStatus(d.deliveryStatus)) {
            result.push_back(d);
        }
    }
    return result;
}

std::vector<Delivery> getCompletedDeliveriesByDriver(const std::vector<Delivery>& deliveries,
                                                     const std::string& driverId) {
    std::vector<Delivery> result;
    if (isBlank(driverId)) {
        return result;
    }
    for (const auto& d : deliveries) {
        if (d.driverId == driverId && d.deliveryStatus == DeliveryStatus::Delivered) {
            result.push_back(d);
        }
    }
    return result;
}

DriverEarningsStats calculateDriverEarnings(const std::vector<Order>& orders,
                                            const std::vector<Delivery>& deliveries,
                                            const std::string& driverId,
                                            const DriverFeePolicy& policy) {
    DriverEarningsStats stats;
    if (isBlank(driverId)) {
        return stats;
    }

    std::unordered_map<std::string, const Order*> orderById;
    orderById.reserve(orders.size());
    for (const auto& o : orders) {
        orderById.try_emplace(o.orderId, &o);
    }

    for (const auto& d : deliveries) {
        if (d.driverId != driverId) {
            continue;
        }
        ++stats.totalAssigned;
        const auto it = orderById.find(d.orderId);
        const int fee = (it != orderById.end()) ? calculateDeliveryFee(*it->second, policy) : 0;

        if (d.deliveryStatus == DeliveryStatus::Delivered) {
            ++stats.deliveredCount;
            stats.totalEarnings += fee;
        } else if (d.deliveryStatus == DeliveryStatus::Cancelled) {
            ++stats.cancelledCount;
        } else if (isActiveDeliveryStatus(d.deliveryStatus)) {
            ++stats.activeCount;
            stats.estimatedActive += fee;
        }
    }

    if (stats.deliveredCount > 0) {
        stats.averageFee = clampToNonNegativeInt(stats.totalEarnings / stats.deliveredCount);
    }
    return stats;
}

} // namespace cpl::food
