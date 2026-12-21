// Adapted from HW5 FoodPanda
#include "Panel/Component/Title.hpp"
#include "Panel/Component/Border.hpp"
#include "Panel/Component/CenteredText.hpp"

// The placeholder (void) cast only makes this skeleton compile.

Title::Title(const std::string& text) : text_(text) {}

void Title::render(std::ostream& out) const {
    // TODO 7: Print the same text as Border(' '), CenteredText(text_), Border('|').
    // Hint: a component may create other components and call their render(out).
    Border(' ').render(out);
    CenteredText(text_).render(out);
    Border('|').render(out);
}
