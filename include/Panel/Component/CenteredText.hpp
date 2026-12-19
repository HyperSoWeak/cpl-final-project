// Adapted from HW5 FoodPanda
/**
 * @file CenteredText.h
 * @brief The CenteredText component.
 *
 * Provided interface: DO NOT MODIFY. Implement Panel/Component/CenteredText.cpp.
 */
#pragma once
#include "Panel/Panel.hpp"
#include <string>

/**
 * @brief One line of text centered between two edges: '|', text, '|', '\n'.
 *
 * The text is centered in kInnerWidth columns. Extra space goes to the right;
 * text that is too long gets no padding.
 */
class CenteredText : public Renderable {
public:
    /// @param text The text to show; a copy is stored.
    explicit CenteredText(const std::string& text);
    /// @param out The stream to write the line to.
    void render(std::ostream& out) const override;
private:
    std::string text_;   ///< The text to show.
};
