// Adapted from HW5 FoodPanda
/**
 * @file RestaurantList.h
 * @brief The restaurant table: TableHeader, RestaurantRow, and RestaurantList.
 *
 * Provided interface: DO NOT MODIFY. Implement Panel/Restaurant/RestaurantList.cpp.
 */
#pragma once
#include "Panel/Panel.hpp"
#include "Restaurant/Restaurant.hpp"
#include "Restaurant/RestaurantData.hpp"
#include <vector>

/**
 * @brief The column titles of the restaurant table: ID, Restaurant, Fee, Rating.
 */
class TableHeader : public Renderable {
public:
    /// @param out The stream to write the line to.
    void render(std::ostream& out) const override;
};

/**
 * @brief One row of the restaurant table.
 */
class RestaurantRow : public Renderable {
public:
    /// @param restaurant The restaurant to show; a copy is stored.
    explicit RestaurantRow(const Restaurant& restaurant);
    /// @param out The stream to write the row to.
    void render(std::ostream& out) const override;
private:
    Restaurant restaurant_;   ///< The restaurant to show.
};

/**
 * @brief The restaurant table: shows one page and handles the pages.
 *
 * It shows one page of data.getFilteredAndSorted() (the page handling from HW4).
 * It reads the data each time it is asked, so it always reflects the current
 * filters and sort mode.
 * @warning It keeps a reference to the data, so the data must outlive the table.
 */
class RestaurantList : public Renderable {
public:
    /**
     * @brief Creates a table on page 1.
     * @param data     The restaurants to show.
     * @param pageSize Rows per page, 1..8.
     * @throws std::invalid_argument if @p pageSize is outside 1..8.
     */
    RestaurantList(const RestaurantData& data, int pageSize);

    /// @brief Goes to the next page, unless already on the last page.
    void nextPage();
    /// @brief Goes to the previous page, unless already on page 1.
    void prevPage();
    /// @brief Goes to page 1.
    void firstPage();
    /**
     * @brief The current page.
     * @return The page, never more than getTotalPages(): if the data changed so
     *         that the page no longer exists, the last page.
     */
    int getCurrentPage() const;
    /// @return The number of rows per page.
    int getPageSize() const { return pageSize_; }
    /**
     * @brief The number of pages.
     * @return The number of filtered restaurants divided by the page size, rounded
     *         up, but at least 1.
     */
    int getTotalPages() const;
    /**
     * @brief The restaurants on the current page.
     * @return Copies of the records, in order; empty if nothing matches.
     */
    std::vector<Restaurant> getCurrentItems() const;
    /**
     * @brief Draws the current page.
     *
     * TableHeader, Border('|'), one RestaurantRow per current item (or
     * CenteredText("No matching restaurants")), Border('|'),
     * CenteredText("Page <current> / <total>"), Border(' ').
     * @param out The stream to write the table to.
     */
    void render(std::ostream& out) const override;
private:
    const RestaurantData& data_;   ///< Read every time the table is asked.
    int pageSize_;                 ///< Rows per page, 1..8.
    int page_ = 1;                 ///< The chosen page; see getCurrentPage().
};
