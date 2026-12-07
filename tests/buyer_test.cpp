#include "buyer.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace cpl::food {

struct GroupOrderMember {
    std::string memberId;
    std::vector<CartItem> items;
    int paidAmount = 0;
    int budgetLimit = -1;
    int subtotal() const;
};

struct GroupOrder {
    std::string groupId;
    std::string hostBuyerId;
    std::string shopId;
    std::vector<GroupOrderMember> members;
    int totalAmount() const;
};

bool createGroupOrder(const std::string& hostBuyerId,
                      const Shop& shop,
                      GroupOrder& outGroupOrder,
                      std::string& errMsg);

bool addItemToGroupOrder(GroupOrder& groupOrder,
                         const std::string& memberId,
                         const Product& product,
                         int quantity,
                         const std::string& note,
                         std::string& errMsg);

std::vector<std::pair<std::string, int>> calculateGroupSplit(const GroupOrder& groupOrder);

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
                                           const std::string& keyword);

std::vector<Product> searchAvailableProducts(const std::vector<Product>& products,
                                             const std::string& keyword,
                                             int maxPrice,
                                             const std::string& shopId);

bool toggleFavoriteShop(BuyerPreferences& prefs,
                        const std::string& shopId,
                        bool& isNowFavorite,
                        std::string& errMsg);

std::vector<Shop> getFavoriteShops(const std::vector<Shop>& shops,
                                   const BuyerPreferences& prefs);

bool reorderLastOrder(const std::string& buyerId,
                      const std::vector<Order>& orders,
                      const std::vector<Shop>& shops,
                      const std::vector<Product>& products,
                      Cart& cart,
                      int& addedItemCount,
                      std::string& errMsg);

bool recordGroupMemberPayment(GroupOrder& groupOrder,
                              const std::string& memberId,
                              int paidAmount,
                              std::string& errMsg);

std::vector<MemberDebtRecord> getGroupDebtRecords(const GroupOrder& groupOrder);

BudgetCheckResult checkGroupBudget(const GroupOrder& groupOrder, int budgetLimit);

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

std::string formatProductDietBadge(const ProductDietInfo& info);

std::vector<Product> filterProductsByDietPreferences(const std::vector<Product>& products,
                                                     const std::vector<ProductDietInfo>& dietInfos,
                                                     const BuyerPreferences& prefs,
                                                     int maxSpicyLevel);

CartDietSummary evaluateCartDietAndNutrition(const Cart& cart,
                                             const std::vector<ProductDietInfo>& dietInfos,
                                             const BuyerPreferences& prefs,
                                             int calorieWarningLimit);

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
    size_t maxResults);

AddOnRecommendation suggestItemsForThreshold(const Cart& cart,
                                             const std::vector<Product>& products,
                                             int targetThreshold,
                                             size_t maxSuggestions);

struct CrossOrderDebtSummary {
    std::string memberId;
    long long totalOwed = 0;
    long long totalPaid = 0;
    long long totalUnpaid = 0;
};

struct MemberBudgetStatus {
    std::string memberId;
    int subtotal = 0;
    int budgetLimit = -1;
    bool hasLimit = false;
    bool withinBudget = true;
    int diffAmount = 0;
};

struct ShopDeliveryFeeOption {
    Shop shop;
    int estimatedFee = 0;
};

struct ShopReview {
    std::string reviewId;
    std::string shopId;
    std::string buyerId;
    int rating = 5;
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

std::vector<CrossOrderDebtSummary> calculateCrossOrderDebts(
    const std::vector<GroupOrder>& groupOrders);

bool setGroupMemberBudget(GroupOrder& groupOrder,
                          const std::string& memberId,
                          int budgetLimit,
                          std::string& errMsg);

std::vector<MemberBudgetStatus> checkAllGroupMemberBudgets(const GroupOrder& groupOrder);

bool saveFavoritePresetCombo(BuyerPreferences& prefs,
                             const std::string& comboName,
                             const std::string& shopId,
                             const std::vector<CartItem>& items,
                             std::string& errMsg);

bool applyFavoritePresetComboToCart(const BuyerPreferences& prefs,
                                    const std::string& comboName,
                                    const std::vector<Shop>& shops,
                                    const std::vector<Product>& products,
                                    Cart& cart,
                                    int& addedCount,
                                    std::string& errMsg);

std::vector<ShopDeliveryFeeOption> sortOpenShopsByDeliveryFee(
    const std::vector<Shop>& shops,
    int baseFee,
    int perFeePerItem);

bool addShopReview(std::vector<ShopReview>& reviews,
                   const std::string& shopId,
                   const std::string& buyerId,
                   int rating,
                   const std::string& comment,
                   ShopReview& outReview,
                   std::string& errMsg);

double calculateShopAverageRating(const std::vector<ShopReview>& reviews,
                                  const std::string& shopId);

LoyaltyTier computeLoyaltyTier(long long cumulativeSpend);
int calculateDiscountedDeliveryFee(LoyaltyTier tier, int originalDeliveryFee);
void earnPointsFromOrder(BuyerLoyaltyAccount& account, int orderPaidAmount);
bool redeemPointsForOrder(BuyerLoyaltyAccount& account,
                          int pointsToUse,
                          int orderSubtotal,
                          int& discountAmount,
                          std::string& errMsg);
void refundPointsOnCancelledOrder(BuyerLoyaltyAccount& account,
                                  int earnedPointsToRevoke,
                                  int redeemedPointsToRefund);

} // namespace cpl::food

int main() {
    using namespace cpl::food;
    std::string errMsg;

    std::vector<Shop> shops = {
        {"S0001", "U0010", "台大雞排", "台北市大安區羅斯福路四段1號", true},
        {"S0002", "U0011", "公館手搖", "台北市中正區汀州路三段", false},
        {"S0003", "U0012", "水源便當", "台北市中正區羅斯福路四段92號", true}
    };

    std::vector<Product> products = {
        {"P0001", "S0001", "脆皮雞排", 85, true},
        {"P0002", "S0001", "甜不辣", 40, true},
        {"P0003", "S0001", "隱藏版起司雞排", 95, false},
        {"P0004", "S0002", "珍珠奶茶", 60, true},
        {"P0005", "S0003", "招牌雞腿便當", 110, true},
        {"P0006", "S0003", "炸排骨便當", 95, true},
        {"P0007", "S0003", "古早味紅茶", 25, true},
        {"P0008", "S0003", "無糖四季春", 35, true}
    };

    // P0 測試 + 邊界測試
    assert(getOpenShops(shops).size() == 2);
    assert(getAvailableProductsByShop(products, "S0001").size() == 2);

    Cart cart;
    assert(cart.empty());
    std::vector<Order> emptyOrders;
    std::vector<Delivery> emptyDeliveries;
    Order dummyOrder;
    assert(!checkoutCart("B0001", cart, emptyOrders, emptyDeliveries, dummyOrder, errMsg));
    assert(!addToCart(cart, products[0], 0, "", errMsg)); // 數量 <= 0 失敗
    assert(!removeFromCart(cart, "P9999", errMsg));         // 移除不存在商品失敗

    assert(addToCart(cart, products[0], 2, "加辣", errMsg));
    assert(addToCart(cart, products[0], 1, "加辣", errMsg));
    assert(addToCart(cart, products[1], 1, "", errMsg));
    assert(!addToCart(cart, products[2], 1, "", errMsg));
    assert(!addToCart(cart, products[3], 1, "", errMsg));
    assert(cart.totalPrice() == 295);

    assert(updateCartQuantity(cart, "P0002", 2, errMsg));
    assert(cart.totalPrice() == 335);
    assert(removeFromCart(cart, "P0002", errMsg));
    assert(cart.totalPrice() == 255);

    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    Order createdOrder;
    assert(checkoutCart("B0001", cart, orders, deliveries, createdOrder, errMsg));
    assert(cart.empty());
    assert(createdOrder.orderId == "O0001");
    assert(getOrdersByBuyer(orders, "B0001").size() == 1);

    // P1 測試 + #13 每人預算上限
    GroupOrder groupOrder;
    assert(!createGroupOrder("B0001", shops[1], groupOrder, errMsg));
    assert(createGroupOrder("B0001", shops[0], groupOrder, errMsg));
    assert(addItemToGroupOrder(groupOrder, "B0001", products[0], 1, "不辣", errMsg)); // 85
    assert(addItemToGroupOrder(groupOrder, "B0002", products[1], 2, "", errMsg));   // 80
    assert(groupOrder.totalAmount() == 165);

    assert(setGroupMemberBudget(groupOrder, "B0001", 80, errMsg));
    assert(setGroupMemberBudget(groupOrder, "B0002", 100, errMsg));
    const auto memberBudgets = checkAllGroupMemberBudgets(groupOrder);
    assert(!memberBudgets[0].withinBudget && memberBudgets[0].diffAmount == -5);
    assert(memberBudgets[1].withinBudget && memberBudgets[1].diffAmount == 20);

    // P2 測試 + 邊界測試
    assert(searchOpenShopsByKeyword(shops, "羅斯福路").size() == 2);
    assert(searchAvailableProducts(products, "便當", 100, "S0003").size() == 1);

    BuyerPreferences prefs{"B0001", {}, {"花生"}, false, {"B0002"}, {}};
    bool favState = false;
    assert(toggleFavoriteShop(prefs, "S0001", favState, errMsg) && favState);
    assert(getFavoriteShops(shops, prefs).size() == 1);

    int addedCount = 0;
    Cart reorderCart;
    assert(reorderLastOrder("B0001", orders, shops, products, reorderCart, addedCount, errMsg));
    assert(addedCount == 1 && reorderCart.totalPrice() == 255);

    // 照上次點餐失敗邊界：無歷史訂單者
    Cart failReorderCart;
    assert(!reorderLastOrder("B9999", orders, shops, products, failReorderCart, addedCount, errMsg));

    assert(recordGroupMemberPayment(groupOrder, "B0001", 50, errMsg));
    assert(getGroupDebtRecords(groupOrder)[0].unpaidDebt == 35);
    assert(!checkGroupBudget(groupOrder, 150).withinBudget);

    // #7 跨多筆團體訂單累計欠款
    GroupOrder secondGroup;
    assert(createGroupOrder("B0001", shops[2], secondGroup, errMsg));
    assert(addItemToGroupOrder(secondGroup, "B0001", products[6], 1, "", errMsg)); // 25
    assert(recordGroupMemberPayment(secondGroup, "B0001", 0, errMsg));
    const auto crossDebts = calculateCrossOrderDebts({groupOrder, secondGroup});
    assert(crossDebts[0].memberId == "B0001");
    assert(crossDebts[0].totalOwed == 110 && crossDebts[0].totalPaid == 50 && crossDebts[0].totalUnpaid == 60);

    // 飲食標籤、營養提醒、未標示熱量邊界
    std::vector<ProductDietInfo> dietInfos = {
        {"P0001", false, 2, 620, {"雞肉", "麵粉", "辣椒粉"}, {"麩質"}},
        {"P0002", true, 0, 280, {"魚漿", "花生粉"}, {"花生", "魚類"}},
        {"P0005", false, 0, 750, {"雞腿", "白飯"}, {"花生"}},
        {"P0006", false, 0, 720, {"排骨", "白飯"}, {"麩質"}},
        {"P0007", true, 0, 110, {"紅茶", "蔗糖"}, {}},
        {"P0008", true, 0, 0, {"茶葉"}, {}}
    };

    const std::string badge = formatProductDietBadge(dietInfos[1]);
    assert(badge.find("[素食]") != std::string::npos);

    const auto safeItems = filterProductsByDietPreferences(
        getAvailableProductsByShop(products, "S0001"), dietInfos, prefs, 2);
    assert(safeItems.size() == 1 && safeItems[0].productId == "P0001");

    Cart dietCart;
    assert(addToCart(dietCart, products[0], 1, "", errMsg));
    assert(addToCart(dietCart, products[1], 1, "", errMsg));
    assert(addToCart(dietCart, products[2], 1, "", errMsg) == false); // P0003 未上架
    // 加上一筆無 dietInfos 紀錄的商品（P0004 改為上架測試未標示熱量計數）
    Product unlabelledDrink{"P0004", "S0001", "特調飲", 50, true};
    assert(addToCart(dietCart, unlabelledDrink, 2, "", errMsg));
    const auto dietSummary = evaluateCartDietAndNutrition(dietCart, dietInfos, prefs, 800);
    assert(dietSummary.totalKnownCalories == 900);
    assert(dietSummary.unknownCalorieItemCount == 2);

    // #10 預算配餐推薦 & #12 湊單建議
    std::vector<ProductRoleTag> roleTags = {
        {"P0005", MealRole::Main},
        {"P0006", MealRole::Main},
        {"P0007", MealRole::Drink},
        {"P0008", MealRole::Drink}
    };
    const auto combos = recommendBudgetMealCombos(
        "S0003", products, roleTags, dietInfos, prefs, 130, 1, 5);
    assert(combos.size() == 2 && combos[0].comboPrice == 130);

    Cart thresholdCart;
    assert(addToCart(thresholdCart, products[5], 1, "", errMsg)); // 95
    const auto addOn = suggestItemsForThreshold(thresholdCart, products, 120, 2);
    assert(!addOn.thresholdReached && addOn.amountNeeded == 25);
    assert(addOn.recommendedItems[0].productId == "P0007");

    // #9 常點組合
    assert(saveFavoritePresetCombo(
        prefs, "午餐便當搭紅茶", "S0003",
        {CartItem{"P0006", "炸排骨便當", 95, 1, ""}, CartItem{"P0007", "古早味紅茶", 25, 1, ""}},
        errMsg));
    Cart comboCart;
    int comboAdded = 0;
    assert(applyFavoritePresetComboToCart(prefs, "午餐便當搭紅茶", shops, products, comboCart, comboAdded, errMsg));
    assert(comboAdded == 2 && comboCart.totalPrice() == 120);

    // #15 外送費排序
    const auto feeSorted = sortOpenShopsByDeliveryFee(shops, 30, 5);
    assert(feeSorted.size() == 2 && feeSorted[0].estimatedFee == 35);

    // #16 評價商店
    std::vector<ShopReview> reviews;
    ShopReview r1, r2;
    assert(addShopReview(reviews, "S0001", "B0001", 5, "好吃", r1, errMsg));
    assert(addShopReview(reviews, "S0001", "B0002", 3, "還行", r2, errMsg));
    assert(!addShopReview(reviews, "S0001", "B0001", 6, "超星等", r1, errMsg));
    assert(std::fabs(calculateShopAverageRating(reviews, "S0001") - 4.0) < 1e-9);

    // #18 會員等級與 #19 點數累積、折抵與退單退回
    BuyerLoyaltyAccount loyalty{"B0001", 0, 0, LoyaltyTier::Bronze};
    earnPointsFromOrder(loyalty, 1200); // 累積 1200 -> Silver，得 120 點
    assert(loyalty.tier == LoyaltyTier::Silver && loyalty.pointsBalance == 120);
    assert(calculateDiscountedDeliveryFee(loyalty.tier, 40) == 20);

    int discount = 0;
    assert(redeemPointsForOrder(loyalty, 50, 200, discount, errMsg));
    assert(discount == 50 && loyalty.pointsBalance == 70);

    refundPointsOnCancelledOrder(loyalty, 120, 50); // 撤銷 120 點、退回折抵的 50 點 -> 0 點
    assert(loyalty.pointsBalance == 50);

    std::cout << "[PASS] All Buyer features and edge-case tests passed!\n";
    return 0;
}