#include "storage/storage.hpp"
#include "domain/id.hpp"
#include "text.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>

namespace cpl::food {

namespace {

constexpr std::array<std::pair<Role, std::string_view>, 3> kRoles{{
    {Role::Buyer, "Buyer"}, {Role::Seller, "Seller"}, {Role::Driver, "Driver"}}};

constexpr std::array<std::pair<OrderStatus, std::string_view>, 7> kOrderStatuses{{
    {OrderStatus::PendingSeller, "PendingSeller"},
    {OrderStatus::Preparing, "Preparing"},
    {OrderStatus::WaitingDriver, "WaitingDriver"},
    {OrderStatus::AcceptedByDriver, "AcceptedByDriver"},
    {OrderStatus::Delivering, "Delivering"},
    {OrderStatus::Completed, "Completed"},
    {OrderStatus::Cancelled, "Cancelled"}}};

constexpr std::array<std::pair<DeliveryStatus, std::string_view>, 5> kDeliveryStatuses{{
    {DeliveryStatus::Assigned, "Assigned"},
    {DeliveryStatus::PickedUp, "PickedUp"},
    {DeliveryStatus::Delivering, "Delivering"},
    {DeliveryStatus::Delivered, "Delivered"},
    {DeliveryStatus::Cancelled, "Cancelled"}}};

template <typename Enum, std::size_t N>
std::string enumName(const std::array<std::pair<Enum, std::string_view>, N>& table, Enum value) {
    for (const auto& [e, name] : table) {
        if (e == value) {
            return std::string(name);
        }
    }
    return "";
}

template <typename Enum, std::size_t N>
bool parseEnum(const std::array<std::pair<Enum, std::string_view>, N>& table,
               const std::string& str, Enum& out) {
    for (const auto& [e, name] : table) {
        if (name == str) {
            out = e;
            return true;
        }
    }
    return false;
}

// Escapes the field, item and sub-field separators, newlines and the backslash.
std::string escape(const std::string& text) {
    std::string out;
    for (const char c : text) {
        if (c == '\n') {
            out += "\\n";
        } else if (c == '\r') {
            out += "\\r";
        } else {
            if (c == '\\' || c == '|' || c == ';' || c == '^') {
                out += '\\';
            }
            out += c;
        }
    }
    return out;
}

std::string unescape(const std::string& text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\\' && i + 1 < text.size()) {
            const char next = text[++i];
            out += next == 'n' ? '\n' : next == 'r' ? '\r' : next;
        } else {
            out += text[i];
        }
    }
    return out;
}

// Splits on unescaped separators. Escapes are kept so the result can be split again.
std::vector<std::string> split(const std::string& text, char sep) {
    std::vector<std::string> parts(1);
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == sep) {
            parts.emplace_back();
            continue;
        }
        parts.back() += text[i];
        if (text[i] == '\\' && i + 1 < text.size()) {
            parts.back() += text[++i];
        }
    }
    return parts;
}

std::string join(const std::vector<std::string>& parts, char sep) {
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            out += sep;
        }
        out += parts[i];
    }
    return out;
}

bool parseInt(const std::string& str, int& out) {
    const char* last = str.data() + str.size();
    const auto [ptr, ec] = std::from_chars(str.data(), last, out);
    return ec == std::errc{} && ptr == last;
}

// std::from_chars for double is still missing from some standard libraries.
bool parseCoordinates(const std::string& latText, const std::string& lngText, double& lat, double& lng) {
    const auto parse = [](const std::string& text, double limit, double& out) {
        std::istringstream in(text);
        return static_cast<bool>(in >> out) && in.peek() == std::istringstream::traits_type::eof() &&
               out >= -limit && out <= limit;
    };
    return parse(latText, 90, lat) && parse(lngText, 180, lng);
}

bool validOrderAmounts(const Order& order) {
    return order.totalPrice >= 0 && std::ranges::all_of(order.items, [](const OrderItem& item) {
        return item.quantity > 0 && item.unitPrice >= 0;
    });
}

bool validDeliveryForOrder(const Order& order, const Delivery* delivery) {
    if (delivery == nullptr) {
        // Older files can keep closed orders without a delivery record.
        return order.status == OrderStatus::Completed || order.status == OrderStatus::Cancelled;
    }

    const bool assigned = !delivery->driverId.empty();
    switch (order.status) {
        case OrderStatus::PendingSeller:
        case OrderStatus::Preparing:
        case OrderStatus::WaitingDriver:
            return !assigned && delivery->deliveryStatus == DeliveryStatus::Assigned;
        case OrderStatus::AcceptedByDriver:
            return assigned && (delivery->deliveryStatus == DeliveryStatus::Assigned ||
                                delivery->deliveryStatus == DeliveryStatus::PickedUp);
        case OrderStatus::Delivering:
            return assigned && delivery->deliveryStatus == DeliveryStatus::Delivering;
        case OrderStatus::Completed:
            return assigned && delivery->deliveryStatus == DeliveryStatus::Delivered;
        case OrderStatus::Cancelled:
            return delivery->deliveryStatus == DeliveryStatus::Cancelled;
    }
    return false;
}

bool parseBool(const std::string& str, bool& out) {
    out = str == "1";
    return str == "1" || str == "0";
}

// A missing file is treated as empty data (first run).
template <typename ParseLine>
bool readLines(const std::filesystem::path& path, std::string& errMsg, ParseLine parseLine) {
    errMsg.clear();
    std::error_code ec;
    const bool exists = std::filesystem::exists(path, ec);
    if (!exists && !ec) {
        return true;
    }
    std::ifstream in(path);
    if (!in) {
        errMsg = "無法開啟檔案：" + path.string();
        return false;
    }
    std::string line;
    for (int number = 1; std::getline(in, line); ++number) {
        if (number == 1) {
            line = text::stripCr(std::move(line));
        } else if (line.ends_with('\r')) {
            line.pop_back();
        }
        if (!line.empty() && !parseLine(split(line, '|'))) {
            errMsg = path.string() + " 第 " + std::to_string(number) + " 行格式錯誤";
            return false;
        }
    }
    if (in.bad()) {
        errMsg = "讀取失敗：" + path.string();
        return false;
    }
    return true;
}

// Writes to a temporary file first so a failed save keeps the old data.
bool writeFile(const std::filesystem::path& path, const std::string& content, std::string& errMsg) {
    errMsg.clear();
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::filesystem::path temp = path;
    temp += ".tmp";
    std::ofstream out(temp, std::ios::trunc);
    out << content;
    out.close();
    if (!out) {
        std::error_code rmEc;
        std::filesystem::remove(temp, rmEc);
        errMsg = "寫入失敗：" + temp.string();
        return false;
    }
    std::filesystem::rename(temp, path, ec);
    if (ec) {
        // Some Windows toolchains cannot rename over an existing file.
        ec.clear();
        std::filesystem::copy_file(temp, path, std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            std::error_code rmEc;
            std::filesystem::remove(temp, rmEc);
            errMsg = "無法更新檔案：" + path.string() + "（" + ec.message() + "）";
            return false;
        }
        std::filesystem::remove(temp, ec);
    }
    return true;
}

} // namespace

std::string toString(Role role) { return enumName(kRoles, role); }
bool tryParseRole(const std::string& str, Role& outRole) { return parseEnum(kRoles, str, outRole); }

std::string toString(OrderStatus status) { return enumName(kOrderStatuses, status); }
bool tryParseOrderStatus(const std::string& str, OrderStatus& outStatus) {
    return parseEnum(kOrderStatuses, str, outStatus);
}

std::string toString(DeliveryStatus status) { return enumName(kDeliveryStatuses, status); }
bool tryParseDeliveryStatus(const std::string& str, DeliveryStatus& outStatus) {
    return parseEnum(kDeliveryStatuses, str, outStatus);
}

Storage::Storage(StoragePaths paths) : paths_(std::move(paths)) {}

bool Storage::ensureDataDir() const {
    for (const auto& file : {paths_.usersFile, paths_.shopsFile, paths_.productsFile, paths_.ordersFile}) {
        const auto dir = file.parent_path();
        if (dir.empty()) {
            continue;
        }
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        if (ec || !std::filesystem::is_directory(dir, ec)) {
            return false;
        }
    }
    return true;
}

bool Storage::loadUsers(std::vector<User>& outUsers, std::string& errMsg) const {
    std::vector<User> users;
    const bool ok = readLines(paths_.usersFile, errMsg, [&](const std::vector<std::string>& f) {
        User u;
        if (f.size() != 4 || !tryParseRole(f[3], u.role)) {
            return false;
        }
        u.userId = unescape(f[0]);
        u.username = unescape(f[1]);
        u.password = unescape(f[2]);
        users.push_back(std::move(u));
        return true;
    });
    outUsers = ok ? std::move(users) : std::vector<User>{};
    return ok;
}

bool Storage::saveUsers(const std::vector<User>& users, std::string& errMsg) const {
    std::string content;
    for (const auto& u : users) {
        content += join({escape(u.userId), escape(u.username), escape(u.password), toString(u.role)}, '|') + '\n';
    }
    return writeFile(paths_.usersFile, content, errMsg);
}

bool Storage::loadShops(std::vector<Shop>& outShops, std::string& errMsg,
                       std::vector<std::string>* legacyIds) const {
    std::vector<std::string> legacy;
    std::vector<Shop> shops;
    const bool ok = readLines(paths_.shopsFile, errMsg, [&](const std::vector<std::string>& f) {
        Shop s;
        if ((f.size() != 5 && f.size() != 6 && f.size() != 8) || !parseBool(f[4], s.isOpen) ||
            (f.size() == 8 && !parseCoordinates(f[6], f[7], s.lat, s.lng))) {
            return false;
        }
        s.shopId = unescape(f[0]);
        s.sellerId = unescape(f[1]);
        s.name = unescape(f[2]);
        s.address = unescape(f[3]);
        if (f.size() >= 6) {
            s.category = unescape(f[5]);
        } else if (legacyIds) {
            legacy.push_back(s.shopId);
        }
        shops.push_back(std::move(s));
        return true;
    });
    outShops = ok ? std::move(shops) : std::vector<Shop>{};
    if (legacyIds) {
        *legacyIds = ok ? std::move(legacy) : std::vector<std::string>{};
    }
    return ok;
}

bool Storage::saveShops(const std::vector<Shop>& shops, std::string& errMsg) const {
    std::string content;
    for (const auto& s : shops) {
        content += join({escape(s.shopId), escape(s.sellerId), escape(s.name), escape(s.address),
                         s.isOpen ? "1" : "0", escape(s.category), std::to_string(s.lat), std::to_string(s.lng)}, '|') + '\n';
    }
    return writeFile(paths_.shopsFile, content, errMsg);
}

bool Storage::loadProducts(std::vector<Product>& outProducts, std::string& errMsg,
                          std::vector<std::string>* legacyIds) const {
    std::vector<std::string> legacy;
    std::vector<Product> products;
    const bool ok = readLines(paths_.productsFile, errMsg, [&](const std::vector<std::string>& f) {
        Product p;
        if ((f.size() != 5 && f.size() != 9) || !parseInt(f[3], p.price) ||
            p.price <= 0 || !parseBool(f[4], p.isAvailable)) {
            return false;
        }
        p.productId = unescape(f[0]);
        p.shopId = unescape(f[1]);
        p.name = unescape(f[2]);
        if (f.size() == 9) {
            if (!parseBool(f[6], p.isVegetarian) || !parseInt(f[7], p.spicyLevel) || p.spicyLevel < 0) {
                return false;
            }
            p.category = unescape(f[5]);
            p.allergens = unescape(f[8]);
        } else if (legacyIds) {
            legacy.push_back(p.productId);
        }
        products.push_back(std::move(p));
        return true;
    });
    outProducts = ok ? std::move(products) : std::vector<Product>{};
    if (legacyIds) {
        *legacyIds = ok ? std::move(legacy) : std::vector<std::string>{};
    }
    return ok;
}

bool Storage::saveProducts(const std::vector<Product>& products, std::string& errMsg) const {
    std::string content;
    for (const auto& p : products) {
        if (p.price <= 0 || p.spicyLevel < 0) {
            errMsg = "商品價格或辣度無效：" + p.productId;
            return false;
        }
        content += join({escape(p.productId), escape(p.shopId), escape(p.name), std::to_string(p.price),
                         p.isAvailable ? "1" : "0", escape(p.category), p.isVegetarian ? "1" : "0",
                         std::to_string(p.spicyLevel), escape(p.allergens)}, '|') + '\n';
    }
    return writeFile(paths_.productsFile, content, errMsg);
}

bool Storage::loadOrders(std::vector<Order>& outOrders, std::vector<Delivery>& outDeliveries,
                         std::string& errMsg) const {
    std::vector<Order> orders;
    std::vector<Delivery> deliveries;
    std::set<std::string> seenOrderIds;
    const bool ok = readLines(paths_.ordersFile, errMsg, [&](const std::vector<std::string>& f) {
        Order o;
        if ((f.size() != 10 && f.size() != 13) || !parseInt(f[3], o.totalPrice) ||
            !tryParseOrderStatus(f[4], o.status) ||
            (f.size() == 13 && !parseCoordinates(f[11], f[12], o.destinationLat, o.destinationLng))) {
            return false;
        }
        o.orderId = unescape(f[0]);
        if (o.orderId.empty() || !seenOrderIds.insert(o.orderId).second) {
            return false;
        }
        o.buyerId = unescape(f[1]);
        o.shopId = unescape(f[2]);
        o.createdAt = unescape(f[5]);
        if (f.size() == 13) {
            o.destination = unescape(f[10]);
        }
        if (!f[9].empty()) {
            for (const auto& encoded : split(f[9], ';')) {
                const auto part = split(encoded, '^');
                OrderItem item;
                if (part.size() != 5 || !parseInt(part[2], item.quantity) ||
                    !parseInt(part[3], item.unitPrice)) {
                    return false;
                }
                item.productId = unescape(part[0]);
                item.productName = unescape(part[1]);
                item.note = unescape(part[4]);
                o.items.push_back(std::move(item));
            }
        }
        if (!validOrderAmounts(o)) {
            return false;
        }
        if (!f[6].empty()) {
            Delivery d;
            if (!tryParseDeliveryStatus(f[8], d.deliveryStatus)) {
                return false;
            }
            d.deliveryId = unescape(f[6]);
            d.orderId = o.orderId;
            d.driverId = unescape(f[7]);
            if (!validDeliveryForOrder(o, &d)) {
                return false;
            }
            deliveries.push_back(std::move(d));
        } else if (!f[7].empty() || !f[8].empty() || !validDeliveryForOrder(o, nullptr)) {
            return false;
        }
        orders.push_back(std::move(o));
        return true;
    });
    outOrders = ok ? std::move(orders) : std::vector<Order>{};
    outDeliveries = ok ? std::move(deliveries) : std::vector<Delivery>{};
    return ok;
}

bool Storage::saveOrders(const std::vector<Order>& orders, const std::vector<Delivery>& deliveries,
                         std::string& errMsg) const {
    std::map<std::string, const Delivery*> byOrder;
    for (const auto& d : deliveries) {
        if (d.deliveryId.empty() || !byOrder.emplace(d.orderId, &d).second) {
            errMsg = "外送紀錄缺少 ID 或訂單重複：" + d.orderId;
            return false;
        }
    }
    std::string content;
    std::size_t matched = 0;
    std::set<std::string> seenOrderIds;
    for (const auto& o : orders) {
        if (o.orderId.empty() || !seenOrderIds.insert(o.orderId).second) {
            errMsg = "訂單缺少 ID 或重複：" + o.orderId;
            return false;
        }
        if (!validOrderAmounts(o)) {
            errMsg = "訂單價格或數量無效：" + o.orderId;
            return false;
        }
        std::vector<std::string> items;
        for (const auto& i : o.items) {
            items.push_back(join({escape(i.productId), escape(i.productName), std::to_string(i.quantity),
                                  std::to_string(i.unitPrice), escape(i.note)}, '^'));
        }
        std::string deliveryId, driverId, deliveryStatus;
        const auto it = byOrder.find(o.orderId);
        const Delivery* delivery = it == byOrder.end() ? nullptr : it->second;
        if (!validDeliveryForOrder(o, delivery)) {
            errMsg = "訂單與配送狀態不符：" + o.orderId;
            return false;
        }
        if (delivery != nullptr) {
            deliveryId = escape(delivery->deliveryId);
            driverId = escape(delivery->driverId);
            deliveryStatus = toString(delivery->deliveryStatus);
            ++matched;
        }
        content += join({escape(o.orderId), escape(o.buyerId), escape(o.shopId), std::to_string(o.totalPrice),
                         toString(o.status), escape(o.createdAt), deliveryId, driverId, deliveryStatus,
                         join(items, ';'), escape(o.destination), std::to_string(o.destinationLat),
                         std::to_string(o.destinationLng)}, '|') + '\n';
    }
    if (matched != byOrder.size()) {
        errMsg = "有外送紀錄找不到對應的訂單";
        return false;
    }
    return writeFile(paths_.ordersFile, content, errMsg);
}

std::string Storage::nextId(const std::string& prefix, const std::vector<std::string>& existingIds) {
    return cpl::food::nextId(prefix, existingIds);
}

} // namespace cpl::food
