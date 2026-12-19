// Adapted from NTU HW5 FoodPanda Browser
/**
 * @file Panel.h
 * @brief Renderable and Panel: the Composite design pattern for the screen.
 *
 * Provided interface: DO NOT MODIFY. Implement Panel/Panel.cpp.
 *
 * @verbatim
   Renderable                anything that can be drawn
   ├── Panel                 holds child Renderable objects
   │   └── RestaurantPanel   (Panel/Restaurant/)
   └── Border, CenteredText, Title, StatusBar, CommandBar   (Panel/Component/)
       TableHeader, RestaurantRow, RestaurantList           (Panel/Restaurant/)
                             components: draw themselves, hold no children
   @endverbatim
 *
 * A Panel may contain components and other panels, so the screen is a tree.
 * Callers draw any node of the tree the same way: node.render(out).
 */
#pragma once
#include <cstddef>
#include <memory>
#include <ostream>
#include <vector>

/// Screen width between the two edges, in characters.
inline constexpr int kInnerWidth = 60;

/**
 * @brief Anything that can be drawn on the screen.
 */
class Renderable {
public:
  virtual ~Renderable() = default;
  /**
   * @brief Writes this object to @p out.
   * @param out The stream to write to; never write to std::cout directly.
   */
  virtual void render(std::ostream &out) const = 0;
};

/**
 * @brief A Renderable that holds other Renderable objects and draws them in
 * order.
 *
 * A child may be a component or another Panel, so panels form a tree.
 */
class Panel : public Renderable {
public:
  /**
   * @brief Takes ownership of @p child and appends it after the existing
   * children.
   * @param child A component or another Panel.
   * @throws std::invalid_argument if @p child is null; the panel is unchanged.
   */
  void addComponent(std::unique_ptr<Renderable> child);
  /**
   * @brief The number of direct children.
   * @return The count; children of nested panels are not counted.
   */
  std::size_t childCount() const;
  /**
   * @brief Renders every direct child in the order it was added.
   * @param out The stream to write to. An empty panel writes nothing.
   */
  void render(std::ostream &out) const override;

private:
  std::vector<std::unique_ptr<Renderable>>
      children_; ///< Owned children, in order.
};
