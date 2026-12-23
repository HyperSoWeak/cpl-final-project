#include "domain/buyer.hpp"

#include "domain/id.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <iterator>
#include <limits>
#include <map>
#include <random>
#include <ranges>
#include <sstream>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace cpl::food {

namespace {

std::string currentTimestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    const std::tm* tmPtr = std::localtime(&t);
    if (tmPtr == nullptr) {
        return "1970-01-01 00:00";
    }
    std::ostringstream oss;
    oss << std::put_time(tmPtr, "%Y-%m-%d %H:%M");
    return oss.str();
}

int clampToInt(long long value) {
    if (value <= 0) {
        return 0;
    }
    if (value > static_cast<long long>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    return static_cast<int>(value);
}

// Rejects additions that would overflow CartItem::quantity (int).
bool quantityWouldOverflow(int current, int added) {
    return current > std::numeric_limits<int>::max() - added;
}

// Finds a cart line by productId. With note == nullptr the match must be unique,
// so a product added twice with different notes cannot be changed by mistake.
std::vector<CartItem>::iterator findCartLine(Cart& cart,
                                             const std::string& productId,
                                             const std::string* note,
                                             std::string& errMsg) {
    if (note != nullptr) {
        auto it = std::ranges::find_if(cart.items, [&](const CartItem& item) {
            return item.productId == productId && item.note == *note;
        });
        if (it == cart.items.end()) {
            errMsg = "購物車中找不到指定的商品（" + productId + "，備註：「" + *note + "」）。";
        }
        return it;
    }

    auto it = std::ranges::find(cart.items, productId, &CartItem::productId);
    if (it == cart.items.end()) {
        errMsg = "購物車中找不到指定的商品（" + productId + "）。";
        return it;
    }
    if (std::ranges::count(cart.items, productId, &CartItem::productId) > 1) {
        errMsg = "購物車中有多筆不同備註的「" + it->productName + "」，請指定備註。";
        return cart.items.end();
    }
    return it;
}

bool updateCartLine(Cart& cart,
                    const std::string& productId,
                    const std::string* note,
                    int newQuantity,
                    std::string& errMsg) {
    errMsg.clear();

    auto it = findCartLine(cart, productId, note, errMsg);
    if (it == cart.items.end()) {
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

bool removeCartLine(Cart& cart,
                    const std::string& productId,
                    const std::string* note,
                    std::string& errMsg) {
    errMsg.clear();

    auto it = findCartLine(cart, productId, note, errMsg);
    if (it == cart.items.end()) {
        return false;
    }

    cart.items.erase(it);
    if (cart.items.empty()) {
        cart.shopId.clear();
    }
    return true;
}

std::string toLowerAscii(std::string_view input) {
    std::string out(input);
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

bool containsLoweredKeyword(std::string_view text, std::string_view loweredKeyword) {
    if (loweredKeyword.empty()) {
        return true;
    }
    return toLowerAscii(text).find(loweredKeyword) != std::string::npos;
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
    return clampToInt(sum);
}

std::vector<Shop> getOpenShops(const std::vector<Shop>& shops) {
    std::vector<Shop> result;
    std::ranges::copy_if(shops, std::back_inserter(result), &Shop::isOpen);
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

    if (!cart.items.empty() && !cart.shopId.empty() && cart.shopId != product.shopId) {
        errMsg = "購物車已有其他店家的商品，請先結帳或清空購物車後再更換店家。";
        return false;
    }

    if (cart.shopId.empty()) {
        cart.shopId = product.shopId;
    }

    for (auto& item : cart.items) {
        if (item.productId == product.productId && item.note == note) {
            if (quantityWouldOverflow(item.quantity, quantity)) {
                errMsg = "購買數量過大，無法加入購物車。";
                return false;
            }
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
    cart.items.push_back(std::move(newItem));
    return true;
}

bool updateCartQuantity(Cart& cart,
                        const std::string& productId,
                        int newQuantity,
                        std::string& errMsg) {
    return updateCartLine(cart, productId, nullptr, newQuantity, errMsg);
}

bool updateCartQuantity(Cart& cart,
                        const std::string& productId,
                        const std::string& note,
                        int newQuantity,
                        std::string& errMsg) {
    return updateCartLine(cart, productId, &note, newQuantity, errMsg);
}

bool removeFromCart(Cart& cart,
                    const std::string& productId,
                    std::string& errMsg) {
    return removeCartLine(cart, productId, nullptr, errMsg);
}

bool removeFromCart(Cart& cart,
                    const std::string& productId,
                    const std::string& note,
                    std::string& errMsg) {
    return removeCartLine(cart, productId, &note, errMsg);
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
        oItem.productName = cItem.productName;
        oItem.quantity = cItem.quantity;
        oItem.unitPrice = cItem.unitPrice;
        oItem.note = cItem.note;
        computedTotal += static_cast<long long>(cItem.unitPrice) * static_cast<long long>(cItem.quantity);
        orderItems.push_back(std::move(oItem));
    }

    if (computedTotal > static_cast<long long>(std::numeric_limits<int>::max())) {
        errMsg = "訂單總金額超出系統上限，無法結帳。";
        return false;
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
    newOrder.orderId = nextId("O", existingOrderIds);
    newOrder.buyerId = buyerId;
    newOrder.shopId = targetShopId;
    newOrder.totalPrice = static_cast<int>(computedTotal);
    newOrder.status = OrderStatus::PendingSeller;
    newOrder.createdAt = currentTimestamp();
    newOrder.items = std::move(orderItems);

    Delivery newDelivery;
    newDelivery.deliveryId = nextId("D", existingDeliveryIds);
    newDelivery.orderId = newOrder.orderId;
    newDelivery.driverId.clear();
    // NOTE: common.hpp 目前未定義「尚未指派外送員」的獨立狀態；此處先沿用 Assigned，
    // 但 driverId 必須保持空字串，表示尚未有外送員接單（避免與「已接單」語意混淆）。
    // 待 seller/driver/storage 串接時，請與組員確認是否補 DeliveryStatus::Unassigned。
    newDelivery.deliveryStatus = DeliveryStatus::Assigned;

    createdOrder = newOrder;
    orders.push_back(std::move(newOrder));
    deliveries.push_back(std::move(newDelivery));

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

bool cancelBuyerOrder(const std::string& buyerId,
                      Order& order,
                      Delivery& delivery,
                      std::string& errMsg) {
    errMsg.clear();
    if (buyerId.empty()) {
        errMsg = "買家帳號資訊無效，無法取消訂單。";
        return false;
    }
    if (order.buyerId != buyerId) {
        errMsg = "僅能取消屬於自己的訂單。";
        return false;
    }
    if (delivery.orderId != order.orderId) {
        errMsg = "外送紀錄與訂單編號不相符，無法取消訂單。";
        return false;
    }
    if (order.status != OrderStatus::PendingSeller) {
        errMsg = "僅限待賣家確認（PendingSeller）的訂單可由買家取消。";
        return false;
    }

    order.status = OrderStatus::Cancelled;
    delivery.deliveryStatus = DeliveryStatus::Cancelled;
    return true;
}

BuyerOrderStats summarizeBuyerOrders(const std::vector<Order>& orders,
                                     const std::string& buyerId) {
    BuyerOrderStats stats;
    if (buyerId.empty()) {
        return stats;
    }

    std::map<std::string, int> shopCounts;
    for (const auto& order : orders) {
        if (order.buyerId != buyerId) {
            continue;
        }
        ++stats.totalOrders;
        if (order.status == OrderStatus::Cancelled) {
            ++stats.cancelledOrders;
            continue;
        }
        if (order.status == OrderStatus::Completed) {
            ++stats.completedOrders;
        } else {
            ++stats.activeOrders;
        }
        stats.totalSpend += static_cast<long long>(order.totalPrice);
        if (!order.shopId.empty()) {
            ++shopCounts[order.shopId];
        }
    }

    int bestCount = 0;
    for (const auto& [shopId, count] : shopCounts) {
        if (count > bestCount) {
            bestCount = count;
            stats.favoriteShopId = shopId;
        }
    }
    return stats;
}

std::vector<Product> sortProducts(const std::vector<Product>& products,
                                  ProductSortOrder order) {
    std::vector<Product> sorted = products;
    std::stable_sort(sorted.begin(), sorted.end(),
                     [order](const Product& a, const Product& b) {
                         switch (order) {
                             case ProductSortOrder::PriceAsc:
                                 if (a.price != b.price) {
                                     return a.price < b.price;
                                 }
                                 return a.productId < b.productId;
                             case ProductSortOrder::PriceDesc:
                                 if (a.price != b.price) {
                                     return a.price > b.price;
                                 }
                                 return a.productId < b.productId;
                             case ProductSortOrder::NameAsc:
                                 if (a.name != b.name) {
                                     return a.name < b.name;
                                 }
                                 return a.productId < b.productId;
                         }
                         return a.productId < b.productId;
                     });
    return sorted;
}

// ==========================================
// P1：簡化版團體訂餐與自動分帳計算
// ==========================================

int GroupOrderMember::subtotal() const {
    long long sum = 0;
    for (const auto& item : items) {
        sum += static_cast<long long>(item.unitPrice) * static_cast<long long>(item.quantity);
    }
    return clampToInt(sum);
}

int GroupOrder::totalAmount() const {
    long long total = 0;
    for (const auto& m : members) {
        total += static_cast<long long>(m.subtotal());
    }
    return clampToInt(total);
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
    outGroupOrder.members.push_back(GroupOrderMember{hostBuyerId, {}, 0, -1});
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

    auto memberIt = std::ranges::find(groupOrder.members, memberId, &GroupOrderMember::memberId);
    if (memberIt == groupOrder.members.end()) {
        groupOrder.members.push_back(GroupOrderMember{memberId, {}, 0, -1});
        memberIt = std::prev(groupOrder.members.end());
    }

    for (auto& item : memberIt->items) {
        if (item.productId == product.productId && item.note == note) {
            if (quantityWouldOverflow(item.quantity, quantity)) {
                errMsg = "購買數量過大，無法加入團體訂單。";
                return false;
            }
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

// ==========================================
// P2：搜尋篩選、收藏餐廳、照上次點餐、欠款與預算提醒
// ==========================================

std::vector<Shop> searchOpenShopsByKeyword(const std::vector<Shop>& shops,
                                           const std::string& keyword) {
    std::vector<Shop> result;
    const std::string loweredKeyword = toLowerAscii(keyword);
    for (const auto& shop : shops) {
        if (!shop.isOpen) {
            continue;
        }
        if (containsLoweredKeyword(shop.name, loweredKeyword) ||
            containsLoweredKeyword(shop.address, loweredKeyword)) {
            result.push_back(shop);
        }
    }
    return result;
}

std::vector<Product> searchAvailableProducts(const std::vector<Product>& products,
                                             const std::string& keyword,
                                             int maxPrice,
                                             const std::string& shopId) {
    std::vector<Product> result;
    const std::string loweredKeyword = toLowerAscii(keyword);
    for (const auto& product : products) {
        if (!product.isAvailable) {
            continue;
        }
        if (!shopId.empty() && product.shopId != shopId) {
            continue;
        }
        if (maxPrice >= 0 && product.price > maxPrice) {
            continue;
        }
        if (containsLoweredKeyword(product.name, loweredKeyword)) {
            result.push_back(product);
        }
    }
    return result;
}

bool toggleFavoriteShop(BuyerPreferences& prefs,
                        const std::string& shopId,
                        bool& isNowFavorite,
                        std::string& errMsg) {
    errMsg.clear();
    if (shopId.empty()) {
        errMsg = "店家 ID 不可為空。";
        return false;
    }

    auto it = std::ranges::find(prefs.favoriteShopIds, shopId);
    if (it != prefs.favoriteShopIds.end()) {
        prefs.favoriteShopIds.erase(it);
        isNowFavorite = false;
    } else {
        prefs.favoriteShopIds.push_back(shopId);
        isNowFavorite = true;
    }
    return true;
}

std::vector<Shop> getFavoriteShops(const std::vector<Shop>& shops,
                                   const BuyerPreferences& prefs) {
    std::vector<Shop> result;
    std::unordered_set<std::string_view> favoriteIds(
        prefs.favoriteShopIds.begin(), prefs.favoriteShopIds.end());
    for (const auto& shop : shops) {
        if (favoriteIds.contains(shop.shopId)) {
            result.push_back(shop);
        }
    }
    return result;
}

bool reorderLastOrder(const std::string& buyerId,
                      const std::vector<Order>& orders,
                      const std::vector<Shop>& shops,
                      const std::vector<Product>& products,
                      Cart& cart,
                      int& addedItemCount,
                      std::string& errMsg) {
    errMsg.clear();
    addedItemCount = 0;

    if (buyerId.empty()) {
        errMsg = "買家帳號資訊無效。";
        return false;
    }

    const Order* lastOrder = nullptr;
    for (auto it = orders.rbegin(); it != orders.rend(); ++it) {
        if (it->buyerId == buyerId && it->status != OrderStatus::Cancelled) {
            lastOrder = &(*it);
            break;
        }
    }

    if (lastOrder == nullptr) {
        errMsg = "找不到可重新點餐的歷史訂單。";
        return false;
    }

    auto shopIt = std::ranges::find(shops, lastOrder->shopId, &Shop::shopId);
    if (shopIt == shops.end() || !shopIt->isOpen) {
        errMsg = "上次訂購的店家目前未營業或已下架，無法重新點餐。";
        return false;
    }

    if (!cart.items.empty() && !cart.shopId.empty() && cart.shopId != lastOrder->shopId) {
        errMsg = "購物車已有其他店家商品，請先清空購物車再照上次點餐。";
        return false;
    }

    std::unordered_map<std::string_view, const Product*> productById;
    productById.reserve(products.size());
    for (const auto& product : products) {
        productById.try_emplace(product.productId, &product);
    }

    for (const auto& oldItem : lastOrder->items) {
        auto prodIt = productById.find(oldItem.productId);
        if (prodIt != productById.end() && prodIt->second->isAvailable &&
            prodIt->second->shopId == lastOrder->shopId) {
            std::string itemErr;
            if (addToCart(cart, *prodIt->second, oldItem.quantity, oldItem.note, itemErr)) {
                ++addedItemCount;
            }
        }
    }

    if (addedItemCount == 0) {
        errMsg = "上次訂單的商品目前已全數下架，無法加入購物車。";
        return false;
    }
    return true;
}

bool recordGroupMemberPayment(GroupOrder& groupOrder,
                              const std::string& memberId,
                              int paidAmount,
                              std::string& errMsg) {
    errMsg.clear();
    if (paidAmount < 0) {
        errMsg = "付款金額不可為負數。";
        return false;
    }

    auto memberIt = std::ranges::find(groupOrder.members, memberId, &GroupOrderMember::memberId);
    if (memberIt == groupOrder.members.end()) {
        errMsg = "團體訂單中找不到成員（" + memberId + "）。";
        return false;
    }

    if (quantityWouldOverflow(memberIt->paidAmount, paidAmount)) {
        errMsg = "累計付款金額過大，無法記錄。";
        return false;
    }

    memberIt->paidAmount += paidAmount;
    return true;
}

std::vector<MemberDebtRecord> getGroupDebtRecords(const GroupOrder& groupOrder) {
    std::vector<MemberDebtRecord> records;
    records.reserve(groupOrder.members.size());
    for (const auto& m : groupOrder.members) {
        const int owed = m.subtotal();
        const int debt = owed > m.paidAmount ? (owed - m.paidAmount) : 0;
        records.push_back(MemberDebtRecord{m.memberId, owed, m.paidAmount, debt});
    }
    return records;
}

BudgetCheckResult checkGroupBudget(const GroupOrder& groupOrder, int budgetLimit) {
    const int current = groupOrder.totalAmount();
    const int diff = budgetLimit - current;
    return BudgetCheckResult{diff >= 0, current, budgetLimit, diff};
}

// ==========================================
// 暫緩項目擴充：商品飲食標籤、過敏原與營養資訊提醒
// ==========================================

std::string formatProductDietBadge(const ProductDietInfo& info) {
    std::ostringstream oss;
    oss << (info.isVegetarian ? "[素食]" : "[葷食]");
    if (info.spicyLevel == 1) {
        oss << "[小辣]";
    } else if (info.spicyLevel == 2) {
        oss << "[中辣]";
    } else if (info.spicyLevel >= 3) {
        oss << "[大辣]";
    }
    if (info.caloriesKcal >= 0) {
        oss << "[" << info.caloriesKcal << " kcal]";
    }
    if (!info.allergens.empty()) {
        oss << "[過敏原:";
        for (size_t i = 0; i < info.allergens.size(); ++i) {
            if (i > 0) {
                oss << "、";
            }
            oss << info.allergens[i];
        }
        oss << "]";
    }
    return oss.str();
}

std::vector<Product> filterProductsByDietPreferences(const std::vector<Product>& products,
                                                     const std::vector<ProductDietInfo>& dietInfos,
                                                     const BuyerPreferences& prefs,
                                                     int maxSpicyLevel) {
    std::unordered_map<std::string_view, const ProductDietInfo*> dietById;
    dietById.reserve(dietInfos.size());
    for (const auto& info : dietInfos) {
        dietById.try_emplace(info.productId, &info);
    }

    std::vector<std::string> loweredAvoided;
    loweredAvoided.reserve(prefs.avoidedAllergens.size());
    for (const auto& avoided : prefs.avoidedAllergens) {
        if (!avoided.empty()) {
            loweredAvoided.push_back(toLowerAscii(avoided));
        }
    }

    std::vector<Product> safeProducts;
    for (const auto& product : products) {
        if (!product.isAvailable) {
            continue;
        }

        auto infoIt = dietById.find(product.productId);
        if (infoIt == dietById.end()) {
            if (!prefs.vegetarianOnly && prefs.avoidedAllergens.empty()) {
                safeProducts.push_back(product);
            }
            continue;
        }

        const ProductDietInfo& info = *infoIt->second;
        if (prefs.vegetarianOnly && !info.isVegetarian) {
            continue;
        }
        if (maxSpicyLevel >= 0 && info.spicyLevel > maxSpicyLevel) {
            continue;
        }

        bool hasAvoidedAllergen = false;
        for (const auto& avoided : loweredAvoided) {
            for (const auto& allergen : info.allergens) {
                if (containsLoweredKeyword(allergen, avoided)) {
                    hasAvoidedAllergen = true;
                    break;
                }
            }
            if (hasAvoidedAllergen) {
                break;
            }
        }
        if (hasAvoidedAllergen) {
            continue;
        }

        safeProducts.push_back(product);
    }
    return safeProducts;
}

CartDietSummary evaluateCartDietAndNutrition(const Cart& cart,
                                             const std::vector<ProductDietInfo>& dietInfos,
                                             const BuyerPreferences& prefs,
                                             int calorieWarningLimit) {
    CartDietSummary summary;

    std::unordered_map<std::string_view, const ProductDietInfo*> dietById;
    dietById.reserve(dietInfos.size());
    for (const auto& info : dietInfos) {
        dietById.try_emplace(info.productId, &info);
    }

    std::vector<std::string> loweredAvoided;
    loweredAvoided.reserve(prefs.avoidedAllergens.size());
    for (const auto& avoided : prefs.avoidedAllergens) {
        if (!avoided.empty()) {
            loweredAvoided.push_back(toLowerAscii(avoided));
        }
    }

    for (const auto& item : cart.items) {
        auto infoIt = dietById.find(item.productId);
        if (infoIt == dietById.end()) {
            summary.unknownCalorieItemCount += item.quantity;
            continue;
        }

        const ProductDietInfo& info = *infoIt->second;
        if (info.caloriesKcal >= 0) {
            summary.totalKnownCalories = clampToInt(
                static_cast<long long>(summary.totalKnownCalories) +
                static_cast<long long>(info.caloriesKcal) * static_cast<long long>(item.quantity));
        } else {
            summary.unknownCalorieItemCount += item.quantity;
        }

        if (prefs.vegetarianOnly && !info.isVegetarian) {
            summary.warningMessages.push_back("飲食提醒：「" + item.productName + "」非素食餐點。");
        }

        if (info.spicyLevel >= 2) {
            summary.warningMessages.push_back("辣度提醒：「" + item.productName + "」為中辣以上餐點。");
        }

        for (const auto& avoided : loweredAvoided) {
            for (const auto& allergen : info.allergens) {
                if (containsLoweredKeyword(allergen, avoided)) {
                    summary.warningMessages.push_back(
                        "過敏原警告：「" + item.productName + "」含有「" + allergen + "」。");
                }
            }
        }
    }

    if (calorieWarningLimit > 0 && summary.totalKnownCalories > calorieWarningLimit) {
        summary.warningMessages.push_back(
            "熱量提醒：購物車已標示總熱量為 " + std::to_string(summary.totalKnownCalories) +
            " kcal，超過設定上限 " + std::to_string(calorieWarningLimit) + " kcal。");
    }

    if (!summary.warningMessages.empty()) {
        summary.warningMessages.push_back(
            "免責提醒：飲食與過敏原資訊僅依店家標示呈現，無法保證無交叉接觸。");
    }

    return summary;
}

// ==========================================
// #10 預算配餐推薦 & #12 湊單建議
// ==========================================

std::vector<MealComboRecommendation> recommendBudgetMealCombos(
    const std::string& shopId,
    const std::vector<Product>& products,
    const std::vector<ProductRoleTag>& roleTags,
    const std::vector<ProductDietInfo>& dietInfos,
    const BuyerPreferences& prefs,
    int maxBudget,
    int maxSpicyLevel,
    size_t maxResults) {
    std::vector<MealComboRecommendation> recommendations;
    if (shopId.empty() || maxBudget <= 0 || maxResults == 0) {
        return recommendations;
    }

    const auto shopMenu = getAvailableProductsByShop(products, shopId);
    const auto safeMenu = filterProductsByDietPreferences(shopMenu, dietInfos, prefs, maxSpicyLevel);

    std::unordered_map<std::string_view, MealRole> roleById;
    roleById.reserve(roleTags.size());
    for (const auto& tag : roleTags) {
        roleById.try_emplace(tag.productId, tag.role);
    }

    std::vector<Product> mains;
    std::vector<Product> drinks;

    for (const auto& prod : safeMenu) {
        auto tagIt = roleById.find(prod.productId);
        if (tagIt == roleById.end()) {
            continue;
        }
        if (tagIt->second == MealRole::Main) {
            mains.push_back(prod);
        } else if (tagIt->second == MealRole::Drink) {
            drinks.push_back(prod);
        }
    }

    for (const auto& mainProd : mains) {
        for (const auto& drinkProd : drinks) {
            const long long sum =
                static_cast<long long>(mainProd.price) + static_cast<long long>(drinkProd.price);
            if (sum <= static_cast<long long>(maxBudget)) {
                const int total = static_cast<int>(sum);
                recommendations.push_back(MealComboRecommendation{
                    shopId, mainProd, drinkProd, total, maxBudget - total});
            }
        }
    }

    std::sort(recommendations.begin(), recommendations.end(),
              [](const MealComboRecommendation& a, const MealComboRecommendation& b) {
                  if (a.comboPrice != b.comboPrice) {
                      return a.comboPrice > b.comboPrice;
                  }
                  if (a.mainProduct.productId != b.mainProduct.productId) {
                      return a.mainProduct.productId < b.mainProduct.productId;
                  }
                  return a.drinkProduct.productId < b.drinkProduct.productId;
              });

    if (recommendations.size() > maxResults) {
        recommendations.resize(maxResults);
    }
    return recommendations;
}

AddOnRecommendation suggestItemsForThreshold(const Cart& cart,
                                             const std::vector<Product>& products,
                                             int targetThreshold,
                                             size_t maxSuggestions) {
    AddOnRecommendation result;
    result.currentTotal = cart.totalPrice();
    result.targetThreshold = targetThreshold;

    if (targetThreshold <= 0 || result.currentTotal >= targetThreshold) {
        result.thresholdReached = true;
        result.amountNeeded = 0;
        return result;
    }

    result.thresholdReached = false;
    result.amountNeeded = targetThreshold - result.currentTotal;

    if (cart.shopId.empty() || maxSuggestions == 0) {
        return result;
    }

    std::vector<Product> candidates = getAvailableProductsByShop(products, cart.shopId);
    candidates.erase(std::remove_if(candidates.begin(), candidates.end(),
                                    [](const Product& p) { return p.price <= 0; }),
                     candidates.end());

    const int gap = result.amountNeeded;
    std::sort(candidates.begin(), candidates.end(), [gap](const Product& a, const Product& b) {
        const bool aMeets = a.price >= gap;
        const bool bMeets = b.price >= gap;
        if (aMeets != bMeets) {
            return aMeets;
        }
        if (aMeets) {
            if (a.price != b.price) {
                return a.price < b.price;
            }
        } else {
            if (a.price != b.price) {
                return a.price > b.price;
            }
        }
        return a.productId < b.productId;
    });

    if (candidates.size() > maxSuggestions) {
        candidates.resize(maxSuggestions);
    }
    result.recommendedItems = std::move(candidates);
    return result;
}

// ==========================================
// 補齊其餘買家功能：跨單欠款、每人預算、常點組合、外送費排序、評價商店、選擇困難轉盤、會員等級與點數
// ==========================================

// #7 跨多筆團體訂單累計欠款
std::vector<CrossOrderDebtSummary> calculateCrossOrderDebts(
    const std::vector<GroupOrder>& groupOrders) {
    std::vector<CrossOrderDebtSummary> summaries;
    std::unordered_map<std::string_view, std::size_t> indexByMember;
    for (const auto& g : groupOrders) {
        for (const auto& m : g.members) {
            auto [it, inserted] = indexByMember.try_emplace(m.memberId, summaries.size());
            if (inserted) {
                summaries.push_back(CrossOrderDebtSummary{m.memberId, 0, 0, 0});
            }
            auto& entry = summaries[it->second];
            const long long owed = static_cast<long long>(m.subtotal());
            const long long paid = static_cast<long long>(m.paidAmount);
            entry.totalOwed += owed;
            entry.totalPaid += paid;
            const long long diff = entry.totalOwed - entry.totalPaid;
            entry.totalUnpaid = diff > 0 ? diff : 0;
        }
    }
    return summaries;
}

// #13 設定與檢查團體中「每人」預算上限
bool setGroupMemberBudget(GroupOrder& groupOrder,
                          const std::string& memberId,
                          int budgetLimit,
                          std::string& errMsg) {
    errMsg.clear();
    if (budgetLimit < 0) {
        errMsg = "每人預算上限不可為負數。";
        return false;
    }
    auto it = std::ranges::find(groupOrder.members, memberId, &GroupOrderMember::memberId);
    if (it == groupOrder.members.end()) {
        errMsg = "團體訂單中找不到成員（" + memberId + "）。";
        return false;
    }
    it->budgetLimit = budgetLimit;
    return true;
}

std::vector<MemberBudgetStatus> checkAllGroupMemberBudgets(const GroupOrder& groupOrder) {
    std::vector<MemberBudgetStatus> statuses;
    statuses.reserve(groupOrder.members.size());
    for (const auto& m : groupOrder.members) {
        const int sub = m.subtotal();
        if (m.budgetLimit < 0) {
            statuses.push_back(MemberBudgetStatus{m.memberId, sub, -1, false, true, 0});
        } else {
            const int diff = m.budgetLimit - sub;
            statuses.push_back(MemberBudgetStatus{m.memberId, sub, m.budgetLimit, true, diff >= 0, diff});
        }
    }
    return statuses;
}

// #9 常點組合管理與套用至購物車
bool saveFavoritePresetCombo(BuyerPreferences& prefs,
                             const std::string& comboName,
                             const std::string& shopId,
                             const std::vector<CartItem>& items,
                             std::string& errMsg) {
    errMsg.clear();
    if (comboName.empty() || shopId.empty() || items.empty()) {
        errMsg = "常點組合名稱、店家或品項不可為空。";
        return false;
    }
    auto it = std::ranges::find(prefs.savedCombos, comboName, &FavoritePresetCombo::comboName);
    if (it != prefs.savedCombos.end()) {
        *it = FavoritePresetCombo{comboName, shopId, items};
    } else {
        prefs.savedCombos.push_back(FavoritePresetCombo{comboName, shopId, items});
    }
    return true;
}

bool applyFavoritePresetComboToCart(const BuyerPreferences& prefs,
                                    const std::string& comboName,
                                    const std::vector<Shop>& shops,
                                    const std::vector<Product>& products,
                                    Cart& cart,
                                    int& addedCount,
                                    std::string& errMsg) {
    errMsg.clear();
    addedCount = 0;

    auto comboIt = std::ranges::find(prefs.savedCombos, comboName, &FavoritePresetCombo::comboName);
    if (comboIt == prefs.savedCombos.end()) {
        errMsg = "找不到指定的常點組合（" + comboName + "）。";
        return false;
    }

    auto shopIt = std::ranges::find(shops, comboIt->shopId, &Shop::shopId);
    if (shopIt == shops.end() || !shopIt->isOpen) {
        errMsg = "常點組合所屬店家目前未營業。";
        return false;
    }

    if (!cart.items.empty() && !cart.shopId.empty() && cart.shopId != comboIt->shopId) {
        errMsg = "購物車已有其他店家商品，無法直接套用常點組合。";
        return false;
    }

    std::unordered_map<std::string_view, const Product*> productById;
    productById.reserve(products.size());
    for (const auto& product : products) {
        productById.try_emplace(product.productId, &product);
    }

    for (const auto& savedItem : comboIt->items) {
        auto prodIt = productById.find(savedItem.productId);
        if (prodIt != productById.end() && prodIt->second->isAvailable &&
            prodIt->second->shopId == comboIt->shopId) {
            std::string itemErr;
            if (addToCart(cart, *prodIt->second, savedItem.quantity, savedItem.note, itemErr)) {
                ++addedCount;
            }
        }
    }

    if (addedCount == 0) {
        errMsg = "常點組合內的商品目前已全數下架。";
        return false;
    }
    return true;
}

// #15 依估算外送費由低到高排序營業中店家
std::vector<ShopDeliveryFeeOption> sortOpenShopsByDeliveryFee(
    const std::vector<Shop>& shops,
    int baseFee,
    int perFeePerItem,
    int itemCount) {
    std::vector<ShopDeliveryFeeOption> options;
    const int safeBase = std::max(0, baseFee);
    const int safePerItem = std::max(0, perFeePerItem);
    const int safeCount = std::max(0, itemCount);
    const long long totalFee =
        static_cast<long long>(safeBase) +
        static_cast<long long>(safePerItem) * static_cast<long long>(safeCount);
    const int fee = clampToInt(totalFee);
    for (const auto& s : shops) {
        if (!s.isOpen) {
            continue;
        }
        options.push_back(ShopDeliveryFeeOption{s, fee});
    }
    std::sort(options.begin(), options.end(),
              [](const ShopDeliveryFeeOption& a, const ShopDeliveryFeeOption& b) {
                  if (a.estimatedFee != b.estimatedFee) {
                      return a.estimatedFee < b.estimatedFee;
                  }
                  return a.shop.shopId < b.shop.shopId;
              });
    return options;
}

// #16 評價商店（買家新增評論；僅限已完成訂單，不替真實店家編假評論）
bool addShopReview(std::vector<ShopReview>& reviews,
                   const std::vector<Order>& orders,
                   const std::string& shopId,
                   const std::string& buyerId,
                   int rating,
                   const std::string& comment,
                   ShopReview& outReview,
                   std::string& errMsg) {
    errMsg.clear();
    if (shopId.empty() || buyerId.empty()) {
        errMsg = "店家 ID 與買家 ID 不可為空。";
        return false;
    }
    if (rating < 1 || rating > 5) {
        errMsg = "評價星等必須介於 1 到 5 之間。";
        return false;
    }

    const auto completedOrderCount = std::ranges::count_if(orders, [&](const Order& o) {
        return o.buyerId == buyerId &&
               o.shopId == shopId &&
               o.status == OrderStatus::Completed;
    });
    if (completedOrderCount == 0) {
        errMsg = "僅限在該店有已完成訂單的買家進行評價。";
        return false;
    }
    // One review per completed order, so a single order cannot inflate the rating.
    const auto existingReviewCount = std::ranges::count_if(reviews, [&](const ShopReview& r) {
        return r.buyerId == buyerId && r.shopId == shopId;
    });
    if (existingReviewCount >= completedOrderCount) {
        errMsg = "每筆已完成訂單只能評價一次。";
        return false;
    }

    std::vector<std::string> ids;
    ids.reserve(reviews.size());
    for (const auto& r : reviews) {
        ids.push_back(r.reviewId);
    }

    outReview = ShopReview{
        nextId("R", ids), shopId, buyerId, rating, comment, ""};
    reviews.push_back(outReview);
    return true;
}

double calculateShopAverageRating(const std::vector<ShopReview>& reviews,
                                  const std::string& shopId) {
    long long sum = 0;
    int count = 0;
    for (const auto& r : reviews) {
        if (r.shopId == shopId) {
            sum += r.rating;
            ++count;
        }
    }
    if (count == 0) {
        return 0.0;
    }
    return static_cast<double>(sum) / static_cast<double>(count);
}

// #17 選擇困難轉盤：從營業中店家隨機抽選一家（純邏輯，終端機動畫由 UI 層負責）
bool pickRandomOpenShop(const std::vector<Shop>& shops,
                        Shop& outShop,
                        std::string& errMsg) {
    errMsg.clear();
    const auto openShops = getOpenShops(shops);
    if (openShops.empty()) {
        errMsg = "目前沒有營業中的店家可供抽選。";
        return false;
    }
    static std::mt19937 rng{std::random_device{}()};
    std::uniform_int_distribution<size_t> dist(0, openShops.size() - 1);
    outShop = openShops[dist(rng)];
    return true;
}

bool pickRandomOpenShopProduct(const std::vector<Shop>& shops,
                               const std::vector<Product>& products,
                               Shop& outShop,
                               Product& outProduct,
                               std::string& errMsg) {
    errMsg.clear();
    const auto openShops = getOpenShops(shops);
    if (openShops.empty()) {
        errMsg = "目前沒有營業中的店家可供抽選。";
        return false;
    }

    struct CandidateShop {
        Shop shop;
        std::vector<Product> menu;
    };
    std::vector<CandidateShop> candidates;
    candidates.reserve(openShops.size());
    for (const auto& shop : openShops) {
        auto menu = getAvailableProductsByShop(products, shop.shopId);
        if (!menu.empty()) {
            candidates.push_back(CandidateShop{shop, std::move(menu)});
        }
    }
    if (candidates.empty()) {
        errMsg = "目前營業中的店家皆無上架餐點可供抽選。";
        return false;
    }

    static std::mt19937 rng{std::random_device{}()};
    std::uniform_int_distribution<size_t> shopDist(0, candidates.size() - 1);
    const auto& chosen = candidates[shopDist(rng)];
    std::uniform_int_distribution<size_t> prodDist(0, chosen.menu.size() - 1);
    outShop = chosen.shop;
    outProduct = chosen.menu[prodDist(rng)];
    return true;
}

// #18 會員等級與外送費減免（依累積消費分級：Bronze < 1000 / Silver >= 1000 / Gold >= 3000）
LoyaltyTier computeLoyaltyTier(long long cumulativeSpend) {
    if (cumulativeSpend >= 3000) {
        return LoyaltyTier::Gold;
    }
    if (cumulativeSpend >= 1000) {
        return LoyaltyTier::Silver;
    }
    return LoyaltyTier::Bronze;
}

int calculateDiscountedDeliveryFee(LoyaltyTier tier, int originalDeliveryFee) {
    const int base = std::max(0, originalDeliveryFee);
    if (tier == LoyaltyTier::Gold) {
        return 0; // 金卡免外送費
    }
    if (tier == LoyaltyTier::Silver) {
        return base / 2; // 銀卡外送費半價
    }
    return base;
}

// #19 點數累積、折抵與退單退回（每滿 100 元得 10 點；1 點折抵 1 元）
void earnPointsFromOrder(BuyerLoyaltyAccount& account, int orderPaidAmount) {
    if (orderPaidAmount > 0) {
        account.cumulativeSpend += static_cast<long long>(orderPaidAmount);
        const long long earned = static_cast<long long>(orderPaidAmount / 100) * 10LL;
        account.pointsBalance = clampToInt(static_cast<long long>(account.pointsBalance) + earned);
    }
    account.tier = computeLoyaltyTier(account.cumulativeSpend);
}

bool redeemPointsForOrder(BuyerLoyaltyAccount& account,
                          int pointsToUse,
                          int orderSubtotal,
                          int& discountAmount,
                          std::string& errMsg) {
    errMsg.clear();
    discountAmount = 0;

    if (pointsToUse <= 0) {
        errMsg = "折抵點數必須大於 0。";
        return false;
    }
    if (orderSubtotal <= 0) {
        errMsg = "訂單金額必須大於 0 才能折抵點數。";
        return false;
    }
    if (pointsToUse > account.pointsBalance) {
        errMsg = "可用點數不足。";
        return false;
    }
    discountAmount = std::min(pointsToUse, orderSubtotal);
    account.pointsBalance -= discountAmount;
    return true;
}

void refundPointsOnCancelledOrder(BuyerLoyaltyAccount& account,
                                  int orderPaidAmount,
                                  int earnedPointsToRevoke,
                                  int redeemedPointsToRefund) {
    if (orderPaidAmount > 0) {
        account.cumulativeSpend = std::max(
            0LL, account.cumulativeSpend - static_cast<long long>(orderPaidAmount));
        account.tier = computeLoyaltyTier(account.cumulativeSpend);
    }
    const long long nextBalance =
        static_cast<long long>(account.pointsBalance) +
        static_cast<long long>(std::max(0, redeemedPointsToRefund)) -
        static_cast<long long>(std::max(0, earnedPointsToRevoke));
    account.pointsBalance = clampToInt(nextBalance);
}

void refundPointsOnCancelledOrder(BuyerLoyaltyAccount& account,
                                  int earnedPointsToRevoke,
                                  int redeemedPointsToRefund) {
    refundPointsOnCancelledOrder(account, 0, earnedPointsToRevoke, redeemedPointsToRefund);
}

} // namespace cpl::food