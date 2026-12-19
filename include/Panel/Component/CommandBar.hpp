// Adapted from HW5 FoodPanda
/**
 * @file CommandBar.h
 * @brief The CommandBar component.
 *
 * Provided interface: DO NOT MODIFY. Implement Panel/Component/CommandBar.cpp.
 */
#pragma once
#include "Panel/Panel.hpp"
#include <string>

/**
 * @brief The command help, the last message, and the input prompt.
 *
 * Unlike the other components, its text does not end with '\n'.
 */
class CommandBar : public Renderable {
public:
    /// @param message The message to show after ">> "; a copy is stored.
    explicit CommandBar(const std::string& message);
    /// @param message The new message; a copy is stored.
    void setMessage(const std::string& message) { message_ = message; }
    /// @param out The stream to write the help, the message, and the prompt to.
    void render(std::ostream& out) const override;
private:
    std::string message_;   ///< The message to show.
};
