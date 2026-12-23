#pragma once

#include "domain/common.hpp"
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

// ============================================================================
// buyer.hpp
// 買家組核心商業邏輯介面（純資料處理，不可在此檔案的實作中直接呼叫 cin / cout）。
// 負責：瀏覽營業中店家與菜單、購物車增刪改與計價、結帳建立訂單、查詢個人訂單、
//       以及 P1/P2 團體訂餐、偏好篩選、預算配餐、湊單建議、評價、會員與點數邏輯。
// ============================================================================

namespace cpl::food {

// ==========================================
// P0：買家基本瀏覽、購物車、結帳與訂單查詢
// ==========================================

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
// - 若 newQuantity <= 0，直接移除該商品
// - 若找不到 productId，回傳 false 並設定 errMsg
// - 不帶 note 的版本：若同一 productId 有多筆不同備註，回傳 false 並要求指定備註
// - 帶 note 的版本：只修改 productId 與 note 皆相符的那一筆
bool updateCartQuantity(Cart& cart, const std::string& productId, int newQuantity, std::string& errMsg);
bool updateCartQuantity(Cart& cart, const std::string& productId, const std::string& note, int newQuantity, std::string& errMsg);

// 從購物車移除指定商品；若購物車因此清空，需同時重設 cart.shopId = ""
// - 備註比對規則同 updateCartQuantity
bool removeFromCart(Cart& cart, const std::string& productId, std::string& errMsg);
bool removeFromCart(Cart& cart, const std::string& productId, const std::string& note, std::string& errMsg);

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

// 買家取消尚未被賣家接單（PendingSeller）的訂單，並同步將外送紀錄標記為 Cancelled
bool cancelBuyerOrder(const std::string& buyerId,
                      Order& order,
                      Delivery& delivery,
                      std::string& errMsg);

// 買家個人訂單統計資訊
struct BuyerOrderStats {
    int totalOrders = 0;
    int activeOrders = 0;
    int completedOrders = 0;
    int cancelledOrders = 0;
    long long totalSpend = 0;   // 非取消訂單的總消費金額
    std::string favoriteShopId; // 非取消訂單中下單次數最多的店家 ID（無則為空字串）
};

BuyerOrderStats summarizeBuyerOrders(const std::vector<Order>& orders,
                                     const std::string& buyerId);

// 商品排序方式
enum class ProductSortOrder {
    PriceAsc,
    PriceDesc,
    NameAsc
};

// 依指定順序排序商品（同順位以 productId 遞增確保結果穩定可預測）
std::vector<Product> sortProducts(const std::vector<Product>& products,
                                  ProductSortOrder order);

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

// ==========================================
// 擴充功能：飲食標籤、過敏原與營養資訊提醒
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

std::string formatProductDietBadge(const ProductDietInfo& info);

std::vector<Product> filterProductsByDietPreferences(const std::vector<Product>& products,
                                                     const std::vector<ProductDietInfo>& dietInfos,
                                                     const BuyerPreferences& prefs,
                                                     int maxSpicyLevel);

CartDietSummary evaluateCartDietAndNutrition(const Cart& cart,
                                             const std::vector<ProductDietInfo>& dietInfos,
                                             const BuyerPreferences& prefs,
                                             int calorieWarningLimit);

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
    size_t maxResults);

AddOnRecommendation suggestItemsForThreshold(const Cart& cart,
                                             const std::vector<Product>& products,
                                             int targetThreshold,
                                             size_t maxSuggestions);

// ==========================================
// 其餘買家延伸功能：跨單欠款、每人預算、常點組合、外送費排序、評價、選擇困難轉盤、會員與點數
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
    int perFeePerItem,
    int itemCount = 1);

bool addShopReview(std::vector<ShopReview>& reviews,
                   const std::vector<Order>& orders,
                   const std::string& shopId,
                   const std::string& buyerId,
                   int rating,
                   const std::string& comment,
                   ShopReview& outReview,
                   std::string& errMsg);

double calculateShopAverageRating(const std::vector<ShopReview>& reviews,
                                  const std::string& shopId);

// #17 選擇困難轉盤：從營業中店家隨機抽選一家（純邏輯，終端機動畫由 UI 層負責）
bool pickRandomOpenShop(const std::vector<Shop>& shops,
                        Shop& outShop,
                        std::string& errMsg);

// 從已有且營業中、至少有一項上架商品的店家中，隨機抽選一家與該店一項上架商品
bool pickRandomOpenShopProduct(const std::vector<Shop>& shops,
                               const std::vector<Product>& products,
                               Shop& outShop,
                               Product& outProduct,
                               std::string& errMsg);

LoyaltyTier computeLoyaltyTier(long long cumulativeSpend);

int calculateDiscountedDeliveryFee(LoyaltyTier tier, int originalDeliveryFee);

void earnPointsFromOrder(BuyerLoyaltyAccount& account, int orderPaidAmount);

bool redeemPointsForOrder(BuyerLoyaltyAccount& account,
                          int pointsToUse,
                          int orderSubtotal,
                          int& discountAmount,
                          std::string& errMsg);

void refundPointsOnCancelledOrder(BuyerLoyaltyAccount& account,
                                  int orderPaidAmount,
                                  int earnedPointsToRevoke,
                                  int redeemedPointsToRefund);

void refundPointsOnCancelledOrder(BuyerLoyaltyAccount& account,
                                  int earnedPointsToRevoke,
                                  int redeemedPointsToRefund);

} // namespace cpl::food