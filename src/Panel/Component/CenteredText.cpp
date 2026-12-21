// Adapted from HW5 FoodPanda
#include "Panel/Component/CenteredText.hpp"
#include <string>

// The README gives the exact text each component must print.
// The placeholder (void) cast only makes this skeleton compile.

CenteredText::CenteredText(const std::string& text) : text_(text) {}

void CenteredText::render(std::ostream& out) const {
    // TODO 6: Print '|', text_ centered in kInnerWidth columns, "|\n".
    // Extra space goes to the right. If text_ is too long, use no padding.
    out << '|';
    int pad = kInnerWidth - static_cast<int>(text_.size());
    if (pad > 0) {
        int leftPad = pad / 2;
        int rightPad = pad - leftPad;
        out << std::string(leftPad, ' ') << text_ << std::string(rightPad, ' ');
    } else {
        out << text_;
    }
    out << "|\n";
}
