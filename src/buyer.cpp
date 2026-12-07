#include "buyer.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <utility>

namespace cpl::food {

namespace {

// 產生簡化時間字串（例如 "2026-12-07 22:30"），符合 Order::createdAt 規範
std::string currentTimestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tmBuf{};
#if defined(_WIN32)
    localtime_s(&tmBuf, &t);
#else
    localtime_r(&t, &tmBuf);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tmBuf, "%Y-%m-%d %H:%M");
    return oss.str();
}

// 依既有 ID 產生下一個前綴流水號（如 "O" -> "O0001"）
std::string generateNextPrefixedId(const std::string& prefix,
                                   const std::vector<std::string>& ids) {
    int maxNum = 0;
    for (const auto& id : ids) {
        if (id.rfind(prefix, 0) == 0 && id.size() > prefix.size()) {
            const std::string numPart = id.substr(prefix.size());
            bool allDigits = !numPart.empty() &&
                             std::all_of(numPart.begin(), numPart.end(),
                                         [](unsigned char ch) { return std::isdigit(ch) != 0; });
            if (allDigits) {
                try {
                    const int val = std::stoi(numPart);
                    if (val > maxNum) {
                        maxNum = val;
                    }
                } catch (...) {
                    // 忽略溢位或異常字串，繼續掃描其他 ID
                }
            }
        }
    }
    std::ostringstream oss;
    oss << prefix << std::setw(4) << std::setfill('0') << (maxNum + 1);
    return oss.str();
}

} // namespace

// ==========================================
// P0：買家基本瀏覽、購物車、結帳與訂單查詢
// ==========================================

int Cart::totalPrice() const {
    long long sum = 0;
    for (const auto& item : items) {
        sum += static_cast<long long>(item.unitPrice) * static_cast<long long>(item.quantity);
    }
    if (sum < 0) {
        return 0;
    }
    return static_cast<int>(sum);
}

std::vector<Shop> getOpenShops(const std::vector<Shop>& shops) {
    std::vector<Shop> result;
    for (const auto& shop : shops) {
        if (shop.isOpen) {
            result.push_back(shop);
        }
    }
    return result;
}

std::vector<Product> getAvailableProductsByShop(const std::vector<Product>& products,
                                                const std::string& shopId) {
    std::vector<Product> result;
    for (const auto& product : products) {
        if (product.shopId == shopId && product.isAvailable) {
            result.push_back(product);
        }
    }
    return result;
}

bool addToCart(Cart& cart,
               const Product& product,
               int quantity,
               const std::string& note,
               std::string& errMsg) {
    errMsg.clear();

    if (product.productId.empty() || product.shopId.empty()) {
        errMsg = "商品資料不完整，無法加入購物車。";
        return false;
    }
    if (!product.isAvailable) {
        errMsg = "此商品目前未上架供應，無法加入購物車。";
        return false;
    }
    if (quantity <= 0) {
        errMsg = "購買數量必須大於 0。";
        return false;
    }
    if (product.price < 0) {
        errMsg = "商品價格異常，無法加入購物車。";
        return false;
    }

    // 同一台購物車僅允許同一家店的商品
    if (!cart.items.empty() && !cart.shopId.empty() && cart.shopId != product.shopId) {
        errMsg = "購物車已有其他店家的商品，請先結帳或清空購物車後再更換店家。";
        return false;
    }

    if (cart.shopId.empty()) {
        cart.shopId = product.shopId;
    }

    // 若相同 productId 與相同備註 note 已存在，則直接累加數量
    for (auto& item : cart.items) {
        if (item.productId == product.productId && item.note == note) {
            item.quantity += quantity;
            return true;
        }
    }

    CartItem newItem;
    newItem.productId = product.productId;
    newItem.productName = product.name;
    newItem.unitPrice = product.price;
    newItem.quantity = quantity;
    newItem.note = note;
    cart.items.push_back(newItem);
    return true;
}

bool updateCartQuantity(Cart& cart,
                        const std::string& productId,
                        int newQuantity,
                        std::string& errMsg) {
    errMsg.clear();

    auto it = std::find_if(cart.items.begin(), cart.items.end(),
                           [&](const CartItem& item) { return item.productId == productId; });
    if (it == cart.items.end()) {
        errMsg = "購物車中找不到指定的商品（" + productId + "）。";
        return false;
    }

    if (newQuantity <= 0) {
        cart.items.erase(it);
        if (cart.items.empty()) {
            cart.shopId.clear();
        }
        return true;
    }

    it->quantity = newQuantity;
    return true;
}

bool removeFromCart(Cart& cart,
                    const std::string& productId,
                    std::string& errMsg) {
    errMsg.clear();

    auto it = std::find_if(cart.items.begin(), cart.items.end(),
                           [&](const CartItem& item) { return item.productId == productId; });
    if (it == cart.items.end()) {
        errMsg = "購物車中找不到要移除的商品（" + productId + "）。";
        return false;
    }

    cart.items.erase(it);
    if (cart.items.empty()) {
        cart.shopId.clear();
    }
    return true;
}

void clearCart(Cart& cart) {
    cart.items.clear();
    cart.shopId.clear();
}

bool checkoutCart(const std::string& buyerId,
                  Cart& cart,
                  std::vector<Order>& orders,
                  std::vector<Delivery>& deliveries,
                  Order& createdOrder,
                  std::string& errMsg) {
    errMsg.clear();

    if (buyerId.empty()) {
        errMsg = "買家帳號資訊無效，無法建立訂單。";
        return false;
    }
    if (cart.empty()) {
        errMsg = "購物車目前是空的，無法結帳。";
        return false;
    }

    std::string targetShopId = cart.shopId;
    if (targetShopId.empty() && !cart.items.empty()) {
        errMsg = "購物車缺少店家資訊，無法建立訂單。";
        return false;
    }

    std::vector<OrderItem> orderItems;
    orderItems.reserve(cart.items.size());
    long long computedTotal = 0;

    for (const auto& cItem : cart.items) {
        if (cItem.quantity <= 0 || cItem.unitPrice < 0) {
            errMsg = "購物車內有不合法的商品數量或價格，無法結帳。";
            return false;
        }
        OrderItem oItem;
        oItem.productId = cItem.productId;
        oItem.productName = cItem.productName; // 下單當下名稱快照
        oItem.quantity = cItem.quantity;
        oItem.unitPrice = cItem.unitPrice;     // 下單當下單價快照
        oItem.note = cItem.note;
        computedTotal += static_cast<long long>(cItem.unitPrice) * static_cast<long long>(cItem.quantity);
        orderItems.push_back(oItem);
    }

    std::vector<std::string> existingOrderIds;
    existingOrderIds.reserve(orders.size());
    for (const auto& o : orders) {
        existingOrderIds.push_back(o.orderId);
    }

    std::vector<std::string> existingDeliveryIds;
    existingDeliveryIds.reserve(deliveries.size());
    for (const auto& d : deliveries) {
        existingDeliveryIds.push_back(d.deliveryId);
    }

    Order newOrder;
    newOrder.orderId = generateNextPrefixedId("O", existingOrderIds);
    newOrder.buyerId = buyerId;
    newOrder.shopId = targetShopId;
    newOrder.totalPrice = static_cast<int>(computedTotal);
    newOrder.status = OrderStatus::PendingSeller;
    newOrder.createdAt = currentTimestamp();
    newOrder.items = std::move(orderItems);

    Delivery newDelivery;
    newDelivery.deliveryId = generateNextPrefixedId("D", existingDeliveryIds);
    newDelivery.orderId = newOrder.orderId;
    newDelivery.driverId.clear(); // 尚未有外送員接單
    newDelivery.deliveryStatus = DeliveryStatus::Assigned;

    orders.push_back(newOrder);
    deliveries.push_back(newDelivery);
    createdOrder = newOrder;

    clearCart(cart);
    return true;
}

std::vector<Order> getOrdersByBuyer(const std::vector<Order>& orders,
                                    const std::string& buyerId) {
    std::vector<Order> result;
    for (const auto& order : orders) {
        if (order.buyerId == buyerId) {
            result.push_back(order);
        }
    }
    return result;
}

// ==========================================
// P1：簡化版團體訂餐與自動分帳計算
// ==========================================

struct GroupOrderMember {
    std::string memberId;
    std::vector<CartItem> items;
    int subtotal() const;
};

struct GroupOrder {
    std::string groupId;
    std::string hostBuyerId;
    std::string shopId;
    std::vector<GroupOrderMember> members;
    int totalAmount() const;
};

int GroupOrderMember::subtotal() const {
    long long sum = 0;
    for (const auto& item : items) {
        sum += static_cast<long long>(item.unitPrice) * static_cast<long long>(item.quantity);
    }
    return sum > 0 ? static_cast<int>(sum) : 0;
}

int GroupOrder::totalAmount() const {
    long long total = 0;
    for (const auto& m : members) {
        total += static_cast<long long>(m.subtotal());
    }
    return total > 0 ? static_cast<int>(total) : 0;
}

bool createGroupOrder(const std::string& hostBuyerId,
                      const Shop& shop,
                      GroupOrder& outGroupOrder,
                      std::string& errMsg) {
    errMsg.clear();
    if (hostBuyerId.empty()) {
        errMsg = "發起人帳號無效，無法建立團體訂單。";
        return false;
    }
    if (shop.shopId.empty() || !shop.isOpen) {
        errMsg = "店家目前未營業或資料不完整，無法開團。";
        return false;
    }

    outGroupOrder = GroupOrder{};
    outGroupOrder.groupId = "G_" + shop.shopId + "_" + hostBuyerId;
    outGroupOrder.hostBuyerId = hostBuyerId;
    outGroupOrder.shopId = shop.shopId;
    outGroupOrder.members.push_back(GroupOrderMember{hostBuyerId, {}});
    return true;
}

bool addItemToGroupOrder(GroupOrder& groupOrder,
                         const std::string& memberId,
                         const Product& product,
                         int quantity,
                         const std::string& note,
                         std::string& errMsg) {
    errMsg.clear();
    if (memberId.empty()) {
        errMsg = "成員 ID 不可為空。";
        return false;
    }
    if (!product.isAvailable || product.shopId != groupOrder.shopId) {
        errMsg = "商品未上架或與團體訂單店家不符。";
        return false;
    }
    if (quantity <= 0 || product.price < 0) {
        errMsg = "商品數量或價格不合法。";
        return false;
    }

    auto memberIt = std::find_if(groupOrder.members.begin(), groupOrder.members.end(),
                                 [&](const GroupOrderMember& m) { return m.memberId == memberId; });
    if (memberIt == groupOrder.members.end()) {
        groupOrder.members.push_back(GroupOrderMember{memberId, {}});
        memberIt = std::prev(groupOrder.members.end());
    }

    for (auto& item : memberIt->items) {
        if (item.productId == product.productId && item.note == note) {
            item.quantity += quantity;
            return true;
        }
    }

    memberIt->items.push_back(CartItem{
        product.productId, product.name, product.price, quantity, note});
    return true;
}

std::vector<std::pair<std::string, int>> calculateGroupSplit(const GroupOrder& groupOrder) {
    std::vector<std::pair<std::string, int>> splitList;
    splitList.reserve(groupOrder.members.size());
    for (const auto& m : groupOrder.members) {
        splitList.emplace_back(m.memberId, m.subtotal());
    }
    return splitList;
}

} // namespace cpl::food