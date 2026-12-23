#include "ui/detail.hpp"

#include "text.hpp"

#include <algorithm>
#include <sstream>

namespace cpl::food::ui {

using text::stripCr;
using text::toLowerAscii;
using text::trim;

// Interactive 4-page Usage Tutorial (accessible via `h` / `help` / `?` from any menu).
void runTutorialFlow(std::istream& input, std::ostream& output, TutorialPage startPage) {
    constexpr int kPageCount = 4;
    int page = static_cast<int>(startPage);
    const int innerW = kTotalW - 2;

    auto cmdLine = [&](const std::string& cmd, const std::string& example, const std::string& desc) {
        return std::string(ansi::kAccent) + ansi::kBold + padRight(cmd, 12) + ansi::kReset +
               ansi::kPrice + padRight(example, 18) + ansi::kReset +
               ansi::kText + desc + ansi::kReset;
    };

    while (true) {
        std::ostringstream frame;
        const std::string pageBadge = "第 " + std::to_string(page + 1) + " / " + std::to_string(kPageCount) + " 頁";
        frame << renderBanner("使用教學  •  快速上手", pageBadge);

        if (page == 0) {
            frame << boxTop(std::string(ansi::kBadgeGreen) + ansi::kBold + " GUIDE 1 " + ansi::kReset +
                            ansi::kGreen + " 系統總覽・30 秒跑完一筆訂單" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("", innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(std::string(ansi::kBold) + ansi::kText + "  完整外送生命週期（三個角色共用同一份即時資料）：" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("", innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("  " + std::string(ansi::kBadgeBlue) + ansi::kBold + " ① 買家 [1] " + ansi::kReset +
                            ansi::kMuted + " ──▶ " + ansi::kReset +
                            ansi::kBadgeAmber + ansi::kBold + " ② 賣家 [2] " + ansi::kReset +
                            ansi::kMuted + " ──▶ " + ansi::kReset +
                            ansi::kBadgeGreen + ansi::kBold + " ③ 外送員 [3] " + ansi::kReset +
                            ansi::kMuted + " ──▶ " + ansi::kReset +
                            ansi::kGreen + ansi::kBold + "✔ 已送達完成" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(std::string(ansi::kMuted) +
                            "    選餐並結帳          接單並備餐完成        接單・取餐・配送・送達        自動寫入 data/*.txt" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxDivider(innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(std::string(ansi::kBold) + ansi::kPrice + "  快速體驗 4 步驟：" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("  " + std::string(ansi::kAccent) + "Step 1" + ansi::kReset + "  主選單按 " + ansi::kBold + "1" + ansi::kReset +
                            " → 選店家編號 → 輸入 " + ansi::kPrice + "a 1 2 少冰" + ansi::kReset + " → " + ansi::kPrice + "c" + ansi::kReset + " 結帳並選送達地點 → " + ansi::kPrice + "q" + ansi::kReset + " 返回",
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("  " + std::string(ansi::kPrice) + "Step 2" + ansi::kReset + "  主選單按 " + ansi::kBold + "2" + ansi::kReset +
                            " → 按 " + ansi::kPrice + "2" + ansi::kReset + " 看預設店家 → 輸入 " + ansi::kPrice + "y 1" + ansi::kReset + " 接單（1-5 秒自動備餐完成）→ " + ansi::kPrice + "q" + ansi::kReset + " 返回",
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("  " + std::string(ansi::kGreen) + "Step 3" + ansi::kReset + "  主選單按 " + ansi::kBold + "3" + ansi::kReset +
                            " 進外送員 → 輸入 " + ansi::kPrice + "a 1" + ansi::kReset + " 接單 → 連輸三次 " + ansi::kPrice + "n 1" + ansi::kReset + "，看外送員跑地圖送達！",
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("  " + std::string(ansi::kSnowIce) + "Step 4" + ansi::kReset + "  滿 " + ansi::kPrice +
                            "$250" + ansi::kReset +
                            " 自動免運費；重開程式資料也會自動保留！",
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxDivider(innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(std::string(ansi::kMuted) + "  預設展示帳號：" + ansi::kText + "buyer / seller / driver" +
                            ansi::kMuted + "（密碼皆為 " + ansi::kText + "1234" + ansi::kMuted + "）｜按 " +
                            ansi::kSnowIce + "*" + ansi::kMuted + " 切換聖誕雪景" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxBottom(innerW, ansi::kBorderCart) << "\n\n";
        } else if (page == 1) {
            frame << boxTop(std::string(ansi::kBadgeBlue) + ansi::kBold + " GUIDE 2 " + ansi::kReset +
                            ansi::kAccent + " 買家端教學（點餐・篩選・結帳）" + ansi::kReset,
                            innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(std::string(ansi::kMuted) + padRight("指令格式", 12) + padRight("輸入範例", 18) + "效果說明" + ansi::kReset,
                            innerW, ansi::kBorderAccent) << '\n';
            frame << boxDivider(innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("a 編號 量 備註", "a 1 2 少冰", "加入餐點到購物車（數量預設 1、備註可省略）"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("m 編號 量", "m 1 3", "修改購物車品項數量（輸入 0 代表移除）"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("r 編號", "r 1", "從購物車移除指定品項（多筆備註可加備註文字）"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("x", "x", "清空整個購物車"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("i 編號", "i 1", "查看餐點分類、素食／辣度標籤與過敏原資訊"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("f 關鍵字", "f soy / f 素", "搜尋名稱、分類、素／辣或過敏原（單獨 f 清除）"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("z", "z", "切換菜單排序（預設 → 價格低→高 → 高→低 → 名稱）"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("p 目標金額", "p (或 p 300)", "顯示差多少免運（預設 $250），推薦最多 3 項湊單"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("s / v / g", "s 2 / g", "s 切換店家｜v 收藏｜g 隨機抽店與餐點 x1 入車"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("地圖上", "z / dd / n / +", "z 放大｜w a s d 移動｜n 下一區｜+ - 大小｜l 清單"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxRow(cmdLine("c", "c", "結帳：選常用地點或按 m 在地圖上選，再送出訂單"), innerW, ansi::kBorderAccent) << '\n';
            frame << boxBottom(innerW, ansi::kBorderAccent) << "\n\n";
        } else if (page == 2) {
            frame << boxTop(std::string(ansi::kBadgeAmber) + ansi::kBold + " GUIDE 3 " + ansi::kReset +
                            ansi::kPrice + " 賣家端教學（接單・菜單管理・營收）" + ansi::kReset,
                            innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(std::string(ansi::kMuted) + padRight("指令格式", 12) + padRight("輸入範例", 18) + "效果說明" + ansi::kReset,
                            innerW, ansi::kBorderAmber) << '\n';
            frame << boxDivider(innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("y 單號", "y 1", "接受訂單並自動備餐（1-5 秒後自動備餐完成）"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("n 單號", "n 1", "拒絕訂單（訂單與外送紀錄同步取消）"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("d 單號", "d 1", "備餐完成（備餐中 ──▶ 等待外送員接單）"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("f / i 單號", "i 1", "f 切換「只看進行中／全部」｜i 看訂單完整明細"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxDivider(innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("a", "a", "新增商品（依序輸入名稱與單價）"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("e 編號", "e 1", "修改商品名稱與單價（按 Enter 保留原值）"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("m 編號", "m 1", "編輯商品屬性：分類、素食(y/n)、辣度與過敏原"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("u / x 編號", "u 1 / x 1", "u 切換上架／下架｜x 永久刪除商品"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("p 百分比", "p 10 / p -10", "全店批次調價（+10% 漲價、-10% 折扣）"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxRow(cmdLine("t / w / s / o", "o", "t 開關店｜w 改店資訊與地圖位置｜s 切分店｜o 切自己/預設店家"), innerW, ansi::kBorderAmber) << '\n';
            frame << boxBottom(innerW, ansi::kBorderAmber) << "\n\n";
        } else {
            frame << boxTop(std::string(ansi::kBadgeGreen) + ansi::kBold + " GUIDE 4 " + ansi::kReset +
                            ansi::kGreen + " 外送員端教學（接單・循序配送・收益）" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("  " + std::string(ansi::kMuted) + "配送狀態機（嚴格依序推進，不可跳步或倒退）：" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxRow("  " + std::string(ansi::kAccent) + "待接單" + ansi::kReset + " ─(a 1)─▶ " +
                            ansi::kPrice + "已接單" + ansi::kReset + " ─(p 1)─▶ " +
                            ansi::kAccent + "已取餐" + ansi::kReset + " ─(g 1)─▶ " +
                            ansi::kSnowIce + "配送中" + ansi::kReset + " ─(d 1)─▶ " +
                            ansi::kGreen + ansi::kBold + "已送達" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxDivider(innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(std::string(ansi::kMuted) + padRight("指令格式", 12) + padRight("輸入範例", 18) + "效果說明" + ansi::kReset,
                            innerW, ansi::kBorderCart) << '\n';
            frame << boxDivider(innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(cmdLine("a 編號", "a 1", "從左側「待接訂單池」接取訂單（防重複接單）"), innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(cmdLine("n 單號", "n 1", "★ 推薦！自動推進到下一步（配送時會播放地圖動畫）"), innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(cmdLine("p / g / d", "p 1", "手動指定狀態：p 已取餐｜g 配送中｜d 已送達"), innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(cmdLine("x 單號", "x 1", "取餐前棄單（將訂單退回待接池；取餐後不可棄單）"), innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(cmdLine("i 單號", "i 1", "查看店家名稱、取餐地址、餐點與預估外送費"), innerW, ansi::kBorderCart) << '\n';
            frame << boxRow(cmdLine("z / f / k", "k", "z 排序待接單｜f 篩選進行中｜k 查看收益統計報表"), innerW, ansi::kBorderCart) << '\n';
            frame << boxBottom(innerW, ansi::kBorderCart) << "\n\n";
        }

        frame << renderSnowGround(kTotalW) << '\n';
        frame << " "
              << keycap("1-4", "跳頁")
              << keycap("b", "上一頁")
              << keycap("Enter / n", page + 1 < kPageCount ? "下一頁" : "完成返回")
              << keycap("q", "離開教學") << "\n\n"
              << ansi::kAccent << ansi::kBold << "❯ " << ansi::kReset;

        {
            std::lock_guard<std::mutex> ioLock(consoleMutex());
            output << frame.str() << std::flush;
        }
        std::string line;
        {
            ScopedSnowAnimator animator(output, kTotalW, false);
            if (!std::getline(input, line)) {
                return;
            }
        }
        const std::string cmd = toLowerAscii(trim(stripCr(line)));
        if (cmd == "q" || cmd == "quit") {
            return;
        } else if (cmd == "b" || cmd == "prev") {
            page = std::max(0, page - 1);
        } else if (cmd == "1" || cmd == "2" || cmd == "3" || cmd == "4") {
            page = (cmd[0] - '1');
        } else {
            if (page + 1 < kPageCount) {
                ++page;
            } else {
                return;
            }
        }
    }
}

} // namespace cpl::food::ui
