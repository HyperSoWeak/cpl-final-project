#include "buyer.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

// P1 團體訂餐結構與函式前向宣告（對應 src/buyer.cpp 內的實作）
namespace cpl::food {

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

} // namespace cpl::food

int main() {
    using namespace cpl::food;
    std::string errMsg;

    // 1. 準備測試店家與商品資料
    std::vector<Shop> shops = {
        {"S0001", "U0010", "台大雞排", "台北市大安區羅斯福路四段1號", true},
        {"S0002", "U0011", "公館手搖", "台北市中正區汀州路三段", false}
    };

    std::vector<Product> products = {
        {"P0001", "S0001", "脆皮雞排", 85, true},
        {"P0002", "S0001", "甜不辣", 40, true},
        {"P0003", "S0001", "隱藏版起司雞排", 95, false},
        {"P0004", "S0002", "珍珠奶茶", 60, true}
    };

    // 2. 測試 P0：瀏覽營業中店家與上架商品
    const auto openShops = getOpenShops(shops);
    assert(openShops.size() == 1);
    assert(openShops[0].shopId == "S0001");

    const auto availableMenu = getAvailableProductsByShop(products, "S0001");
    assert(availableMenu.size() == 2); // P0003 未上架應被過濾

    // 3. 測試 P0：購物車新增、數量累加、錯誤防呆與總價計算
    Cart cart;
    assert(cart.empty());

    // 正常加入：雞排 x 2（加辣）
    assert(addToCart(cart, products[0], 2, "加辣", errMsg));
    assert(cart.totalPrice() == 170);

    // 相同商品與相同備註應累加數量 -> 雞排 x 3
    assert(addToCart(cart, products[0], 1, "加辣", errMsg));
    assert(cart.items.size() == 1);
    assert(cart.items[0].quantity == 3);
    assert(cart.totalPrice() == 255);

    // 正常加入：甜不辣 x 1
    assert(addToCart(cart, products[1], 1, "", errMsg));
    assert(cart.totalPrice() == 295);

    // 錯誤情境：未上架商品應失敗
    assert(!addToCart(cart, products[2], 1, "", errMsg));
    assert(!errMsg.empty());

    // 錯誤情境：跨店加購應失敗
    assert(!addToCart(cart, products[3], 1, "", errMsg));
    assert(!errMsg.empty());

    // 修改數量與移除品項
    assert(updateCartQuantity(cart, "P0002", 2, errMsg)); // 甜不辣改為 2 份
    assert(cart.totalPrice() == 255 + 80);               // 335
    assert(removeFromCart(cart, "P0002", errMsg));
    assert(cart.totalPrice() == 255);

    // 4. 測試 P0：結帳建立 Order 與初始 Delivery，以及查詢訂單
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    Order createdOrder;

    // 空購物車結帳應被擋下
    Cart emptyCart;
    assert(!checkoutCart("B0001", emptyCart, orders, deliveries, createdOrder, errMsg));

    // 正式結帳
    assert(checkoutCart("B0001", cart, orders, deliveries, createdOrder, errMsg));
    assert(cart.empty());
    assert(orders.size() == 1);
    assert(deliveries.size() == 1);
    assert(createdOrder.orderId == "O0001");
    assert(createdOrder.totalPrice == 255);
    assert(createdOrder.status == OrderStatus::PendingSeller);
    assert(deliveries[0].deliveryId == "D0001");
    assert(deliveries[0].orderId == "O0001");
    assert(deliveries[0].driverId.empty());

    const auto buyerOrders = getOrdersByBuyer(orders, "B0001");
    assert(buyerOrders.size() == 1);
    assert(buyerOrders[0].items.size() == 1);
    assert(buyerOrders[0].items[0].productName == "脆皮雞排");

    // 5. 測試 P1：團體訂餐與自動分帳計算
    GroupOrder groupOrder;
    // 未營業店家開團應失敗
    assert(!createGroupOrder("B0001", shops[1], groupOrder, errMsg));
    // 營業中店家開團成功
    assert(createGroupOrder("B0001", shops[0], groupOrder, errMsg));

    // 成員 B0001 點雞排 x 1（85）
    assert(addItemToGroupOrder(groupOrder, "B0001", products[0], 1, "不辣", errMsg));
    // 成員 B0002 加入並點雞排 x 1（85）+ 甜不辣 x 2（80）= 165
    assert(addItemToGroupOrder(groupOrder, "B0002", products[0], 1, "小辣", errMsg));
    assert(addItemToGroupOrder(groupOrder, "B0002", products[1], 2, "", errMsg));

    const auto splitResult = calculateGroupSplit(groupOrder);
    assert(splitResult.size() == 2);
    assert(splitResult[0].first == "B0001" && splitResult[0].second == 85);
    assert(splitResult[1].first == "B0002" && splitResult[1].second == 165);
    assert(groupOrder.totalAmount() == 250);

    std::cout << "[PASS] All Buyer P0 & P1 tests passed successfully!\n";
    std::cout << "  - Order ID: " << createdOrder.orderId
              << ", Total: $" << createdOrder.totalPrice << "\n";
    std::cout << "  - Group Order Total: $" << groupOrder.totalAmount()
              << " (B0001: $" << splitResult[0].second
              << ", B0002: $" << splitResult[1].second << ")\n";
    return 0;
}