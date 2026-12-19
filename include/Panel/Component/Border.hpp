// Adapted from HW5 FoodPanda
/**
 * @file Border.h
 * @brief The Border component.
 *
 * Provided interface: DO NOT MODIFY. Implement Panel/Component/Border.cpp.
 */
#pragma once
#include "Panel/Panel.hpp"

/**
 * @brief A horizontal line: edge, kInnerWidth '-' characters, edge, '\n'.
 */
class Border : public Renderable {
public:
    /// @param edge The character at both ends, for example ' ' or '|'.
    explicit Border(char edge);
    /// @param out The stream to write the line to.
    void render(std::ostream& out) const override;
private:
    char edge_;   ///< The character at both ends.
};
