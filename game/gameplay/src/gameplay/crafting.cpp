#include "gameplay/crafting.hpp"

#include <algorithm>
#include <utility>

namespace ekrixi::gameplay
{

std::vector<Recipe> recipes(const content::BlockRegistry& registry)
{
    std::vector<Recipe> result;
    for (std::size_t id = 1; id < registry.blockCount(); ++id)
    {
        const auto block = static_cast<content::BlockId>(id);
        const auto ingredients = registry.recipe(block);
        if (!ingredients.empty())
        {
            result.push_back(
                {.result = block,
                 .ingredients = {ingredients.begin(), ingredients.end()}});
        }
    }
    return result;
}

bool canCraft(const Inventory& inventory, const Recipe& recipe)
{
    return std::ranges::all_of(
        recipe.ingredients, [&inventory](const content::Ingredient& need)
        { return inventory.count(need.item) >= need.count; });
}

bool craft(Inventory& inventory, const Recipe& recipe)
{
    if (!canCraft(inventory, recipe))
    {
        return false;
    }
    // On a copy, so a result that does not fit costs nothing.
    Inventory next = inventory;
    for (const content::Ingredient& need : recipe.ingredients)
    {
        next.remove(need.item, need.count);
    }
    if (next.add(recipe.result, 1) != 0)
    {
        return false;
    }
    inventory = std::move(next);
    return true;
}

} // namespace ekrixi::gameplay
