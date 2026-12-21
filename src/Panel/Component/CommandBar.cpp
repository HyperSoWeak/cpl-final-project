// Adapted from HW5 FoodPanda
#include "Panel/Component/CommandBar.hpp"

// The placeholder (void) cast only makes this skeleton compile.

CommandBar::CommandBar(const std::string& message) : message_(message) {}

void CommandBar::render(std::ostream& out) const {
    // TODO 9: Print the command help, ">> " + message_, and "command> ".
    out << "\n[n] next page    [p] previous page    [q] quit\n"
        << "[fee N] max fee    [rating N] min rating    [clear] reset filters\n"
        << "[sort id/fee/rating] sort    [update ID FEE RATING] update restaurant\n"
        << ">> " << message_ << "\n\ncommand> ";
}
