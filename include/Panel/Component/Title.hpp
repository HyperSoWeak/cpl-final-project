// Adapted from HW5 FoodPanda
/**
 * @file Title.h
 * @brief The Title component.
 *
 * Provided interface: DO NOT MODIFY. Implement Panel/Component/Title.cpp.
 */
#pragma once
#include "Panel/Panel.hpp"
#include <string>

/**
 * @brief The title box at the top of a panel.
 *
 * Three lines: exactly what Border(' '), CenteredText(text), and Border('|') print.
 */
class Title : public Renderable {
public:
    /// @param text The title; a copy is stored.
    explicit Title(const std::string& text);
    /// @param out The stream to write the three lines to.
    void render(std::ostream& out) const override;
private:
    std::string text_;   ///< The title.
};
