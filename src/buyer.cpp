#include "buyer.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <utility>

namespace cpl::food {

namespace {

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
                }
            }
        }
    }
    std::ostringstream oss;
    oss << prefix << std::setw(4) << std::setfill('0') << (maxNum + 1);
    return oss.str();
}

std::string toLowerAscii(const std::string& input) {
    std::string out = input;
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

bool containsKeywordCaseInsensitive(const std::string& text, const std::string& keyword) {
    if (keyword.empty()) {
        return true;
    }
    return toLowerAscii(text).find(toLowerAscii(keyword)) != std::string::npos;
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

    if (!cart.items.empty() && !cart.shopId.empty() && cart.shopId != product.shopId) {
        errMsg = "購物車已有其他店家的商品，請先結帳或清空購物車後再更換店家。";
        return false;
    }

    if (cart.shopId.empty()) {
        cart.shopId = product.shopId;
    }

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
        oItem.productName = cItem.productName;
        oItem.quantity = cItem.quantity;
        oItem.unitPrice = cItem.unitPrice;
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
    newDelivery.driverId.clear();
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
    int paidAmount = 0;
    int budgetLimit = -1; // -1 表示未設定個別預算上限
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

    auto memberIt = std::find_if(groupOrder.members.begin(), groupOrder.members.end(),
                                 [&](const GroupOrderMember& m) { return m.memberId == memberId; });
    if (memberIt == groupOrder.members.end()) {
        groupOrder.members.push_back(GroupOrderMember{memberId, {}, 0, -1});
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

// ==========================================
// P2：搜尋篩選、收藏餐廳、照上次點餐、欠款與預算提醒
// ==========================================

struct FavoritePresetCombo {
    std::string comboName;
    std::string shopId;
    std::vector<CartItem> items;
};

struct BuyerPreferences {
    std::string buyerId;
    std::vector<std::string> favoriteShopIds;
    std::vector<std::string> avoidedAllergens;
    bool vegetarianOnly = false;
    std::vector<std::string> frequentCompanions;
    std::vector<FavoritePresetCombo> savedCombos;
};

struct MemberDebtRecord {
    std::string memberId;
    int owedAmount = 0;
    int paidAmount = 0;
    int unpaidDebt = 0;
};

struct BudgetCheckResult {
    bool withinBudget = true;
    int currentAmount = 0;
    int budgetLimit = 0;
    int remainingOrExceeded = 0;
};

std::vector<Shop> searchOpenShopsByKeyword(const std::vector<Shop>& shops,
                                           const std::string& keyword) {
    std::vector<Shop> result;
    for (const auto& shop : shops) {
        if (!shop.isOpen) {
            continue;
        }
        if (containsKeywordCaseInsensitive(shop.name, keyword) ||
            containsKeywordCaseInsensitive(shop.address, keyword)) {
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
        if (containsKeywordCaseInsensitive(product.name, keyword)) {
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

    auto it = std::find(prefs.favoriteShopIds.begin(), prefs.favoriteShopIds.end(), shopId);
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
    for (const auto& shop : shops) {
        if (std::find(prefs.favoriteShopIds.begin(), prefs.favoriteShopIds.end(), shop.shopId) !=
            prefs.favoriteShopIds.end()) {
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

    auto shopIt = std::find_if(shops.begin(), shops.end(),
                               [&](const Shop& s) { return s.shopId == lastOrder->shopId; });
    if (shopIt == shops.end() || !shopIt->isOpen) {
        errMsg = "上次訂購的店家目前未營業或已下架，無法重新點餐。";
        return false;
    }

    if (!cart.items.empty() && !cart.shopId.empty() && cart.shopId != lastOrder->shopId) {
        errMsg = "購物車已有其他店家商品，請先清空購物車再照上次點餐。";
        return false;
    }

    for (const auto& oldItem : lastOrder->items) {
        auto prodIt = std::find_if(products.begin(), products.end(),
                                   [&](const Product& p) { return p.productId == oldItem.productId; });
        if (prodIt != products.end() && prodIt->isAvailable && prodIt->shopId == lastOrder->shopId) {
            std::string itemErr;
            if (addToCart(cart, *prodIt, oldItem.quantity, oldItem.note, itemErr)) {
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

    auto memberIt = std::find_if(groupOrder.members.begin(), groupOrder.members.end(),
                                 [&](const GroupOrderMember& m) { return m.memberId == memberId; });
    if (memberIt == groupOrder.members.end()) {
        errMsg = "團體訂單中找不到成員（" + memberId + "）。";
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

struct ProductDietInfo {
    std::string productId;
    bool isVegetarian = false;
    int spicyLevel = 0;
    int caloriesKcal = -1;
    std::vector<std::string> ingredients;
    std::vector<std::string> allergens;
};

struct CartDietSummary {
    int totalKnownCalories = 0;
    int unknownCalorieItemCount = 0;
    std::vector<std::string> warningMessages;
};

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
    std::vector<Product> safeProducts;
    for (const auto& product : products) {
        if (!product.isAvailable) {
            continue;
        }

        auto infoIt = std::find_if(dietInfos.begin(), dietInfos.end(),
                                   [&](const ProductDietInfo& d) { return d.productId == product.productId; });

        if (infoIt == dietInfos.end()) {
            if (!prefs.vegetarianOnly) {
                safeProducts.push_back(product);
            }
            continue;
        }

        if (prefs.vegetarianOnly && !infoIt->isVegetarian) {
            continue;
        }
        if (maxSpicyLevel >= 0 && infoIt->spicyLevel > maxSpicyLevel) {
            continue;
        }

        bool hasAvoidedAllergen = false;
        for (const auto& avoided : prefs.avoidedAllergens) {
            if (avoided.empty()) {
                continue;
            }
            for (const auto& allergen : infoIt->allergens) {
                if (containsKeywordCaseInsensitive(allergen, avoided)) {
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

    for (const auto& item : cart.items) {
        auto infoIt = std::find_if(dietInfos.begin(), dietInfos.end(),
                                   [&](const ProductDietInfo& d) { return d.productId == item.productId; });
        if (infoIt == dietInfos.end()) {
            summary.unknownCalorieItemCount += item.quantity;
            continue;
        }

        if (infoIt->caloriesKcal >= 0) {
            summary.totalKnownCalories += infoIt->caloriesKcal * item.quantity;
        } else {
            summary.unknownCalorieItemCount += item.quantity;
        }

        if (prefs.vegetarianOnly && !infoIt->isVegetarian) {
            summary.warningMessages.push_back("飲食提醒：「" + item.productName + "」非素食餐點。");
        }

        if (infoIt->spicyLevel >= 2) {
            summary.warningMessages.push_back("辣度提醒：「" + item.productName + "」為中辣以上餐點。");
        }

        for (const auto& avoided : prefs.avoidedAllergens) {
            if (avoided.empty()) {
                continue;
            }
            for (const auto& allergen : infoIt->allergens) {
                if (containsKeywordCaseInsensitive(allergen, avoided)) {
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

    return summary;
}

// ==========================================
// #10 預算配餐推薦 & #12 湊單建議
// ==========================================

enum class MealRole {
    Main,
    Drink,
    SideOrOther
};

struct ProductRoleTag {
    std::string productId;
    MealRole role = MealRole::SideOrOther;
};

struct MealComboRecommendation {
    std::string shopId;
    Product mainProduct;
    Product drinkProduct;
    int comboPrice = 0;
    int remainingBudget = 0;
};

struct AddOnRecommendation {
    bool thresholdReached = false;
    int currentTotal = 0;
    int targetThreshold = 0;
    int amountNeeded = 0;
    std::vector<Product> recommendedItems;
};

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

    std::vector<Product> mains;
    std::vector<Product> drinks;

    for (const auto& prod : safeMenu) {
        auto tagIt = std::find_if(roleTags.begin(), roleTags.end(),
                                  [&](const ProductRoleTag& t) { return t.productId == prod.productId; });
        if (tagIt == roleTags.end()) {
            continue;
        }
        if (tagIt->role == MealRole::Main) {
            mains.push_back(prod);
        } else if (tagIt->role == MealRole::Drink) {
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
                  return a.mainProduct.productId < b.mainProduct.productId;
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
// 補齊其餘買家功能：跨單欠款、每人預算、常點組合、外送費排序、評價商店、會員等級與點數
// ==========================================

struct CrossOrderDebtSummary {
    std::string memberId;
    long long totalOwed = 0;
    long long totalPaid = 0;
    long long totalUnpaid = 0;
};

struct MemberBudgetStatus {
    std::string memberId;
    int subtotal = 0;
    int budgetLimit = -1;     // -1 代表未設上限
    bool hasLimit = false;
    bool withinBudget = true;
    int diffAmount = 0;       // 有上限時：budgetLimit - subtotal（負數代表超支）
};

struct ShopDeliveryFeeOption {
    Shop shop;
    int estimatedFee = 0;
};

struct ShopReview {
    std::string reviewId;
    std::string shopId;
    std::string buyerId;
    int rating = 5;           // 1 ~ 5 星
    std::string comment;
    std::string sellerReply;
};

enum class LoyaltyTier {
    Bronze,
    Silver,
    Gold
};

struct BuyerLoyaltyAccount {
    std::string buyerId;
    long long cumulativeSpend = 0;
    int pointsBalance = 0;
    LoyaltyTier tier = LoyaltyTier::Bronze;
};

// #7 跨多筆團體訂單累計欠款
std::vector<CrossOrderDebtSummary> calculateCrossOrderDebts(
    const std::vector<GroupOrder>& groupOrders) {
    std::vector<CrossOrderDebtSummary> summaries;
    for (const auto& g : groupOrders) {
        for (const auto& m : g.members) {
            auto it = std::find_if(summaries.begin(), summaries.end(),
                                   [&](const CrossOrderDebtSummary& s) { return s.memberId == m.memberId; });
            if (it == summaries.end()) {
                summaries.push_back(CrossOrderDebtSummary{m.memberId, 0, 0, 0});
                it = std::prev(summaries.end());
            }
            const long long owed = static_cast<long long>(m.subtotal());
            const long long paid = static_cast<long long>(m.paidAmount);
            it->totalOwed += owed;
            it->totalPaid += paid;
            const long long diff = it->totalOwed - it->totalPaid;
            it->totalUnpaid = diff > 0 ? diff : 0;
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
    auto it = std::find_if(groupOrder.members.begin(), groupOrder.members.end(),
                           [&](const GroupOrderMember& m) { return m.memberId == memberId; });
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
    auto it = std::find_if(prefs.savedCombos.begin(), prefs.savedCombos.end(),
                           [&](const FavoritePresetCombo& c) { return c.comboName == comboName; });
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

    auto comboIt = std::find_if(prefs.savedCombos.begin(), prefs.savedCombos.end(),
                                [&](const FavoritePresetCombo& c) { return c.comboName == comboName; });
    if (comboIt == prefs.savedCombos.end()) {
        errMsg = "找不到指定的常點組合（" + comboName + "）。";
        return false;
    }

    auto shopIt = std::find_if(shops.begin(), shops.end(),
                               [&](const Shop& s) { return s.shopId == comboIt->shopId; });
    if (shopIt == shops.end() || !shopIt->isOpen) {
        errMsg = "常點組合所屬店家目前未營業。";
        return false;
    }

    if (!cart.items.empty() && !cart.shopId.empty() && cart.shopId != comboIt->shopId) {
        errMsg = "購物車已有其他店家商品，無法直接套用常點組合。";
        return false;
    }

    for (const auto& savedItem : comboIt->items) {
        auto prodIt = std::find_if(products.begin(), products.end(),
                                   [&](const Product& p) { return p.productId == savedItem.productId; });
        if (prodIt != products.end() && prodIt->isAvailable && prodIt->shopId == comboIt->shopId) {
            std::string itemErr;
            if (addToCart(cart, *prodIt, savedItem.quantity, savedItem.note, itemErr)) {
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
    int perFeePerItem) {
    std::vector<ShopDeliveryFeeOption> options;
    for (const auto& s : shops) {
        if (!s.isOpen) {
            continue;
        }
        const int fee = std::max(0, baseFee) + std::max(0, perFeePerItem);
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

// #16 評價商店（買家新增評論；不替真實店家編假評論）
bool addShopReview(std::vector<ShopReview>& reviews,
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

    std::vector<std::string> ids;
    ids.reserve(reviews.size());
    for (const auto& r : reviews) {
        ids.push_back(r.reviewId);
    }

    outReview = ShopReview{
        generateNextPrefixedId("R", ids), shopId, buyerId, rating, comment, ""};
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
        const int earned = (orderPaidAmount / 100) * 10;
        account.pointsBalance += earned;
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
    if (pointsToUse > account.pointsBalance) {
        errMsg = "可用點數不足。";
        return false;
    }
    const int maxRedeemable = std::max(0, orderSubtotal);
    discountAmount = std::min(pointsToUse, maxRedeemable);
    account.pointsBalance -= discountAmount;
    return true;
}

void refundPointsOnCancelledOrder(BuyerLoyaltyAccount& account,
                                  int earnedPointsToRevoke,
                                  int redeemedPointsToRefund) {
    if (earnedPointsToRevoke > 0) {
        account.pointsBalance = std::max(0, account.pointsBalance - earnedPointsToRevoke);
    }
    if (redeemedPointsToRefund > 0) {
        account.pointsBalance += redeemedPointsToRefund;
    }
}

} // namespace cpl::food