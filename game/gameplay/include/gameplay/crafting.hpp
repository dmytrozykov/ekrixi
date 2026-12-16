#ifndef EKRIXI_GAMEPLAY_CRAFTING_HPP
#define EKRIXI_GAMEPLAY_CRAFTING_HPP

#include <vector>

#include "content/block_registry.hpp"
#include "gameplay/inventory.hpp"

namespace ekrixi::gameplay
{

// One item that can be crafted and what it takes.
struct Recipe
{
    content::BlockId result = content::kAir;
    std::vector<content::Ingredient> ingredients;
};

// Every item of `registry` that has a "recipe", in block id order.
std::vector<Recipe> recipes(const content::BlockRegistry& registry);

// Whether the inventory holds all the ingredients.
bool canCraft(const Inventory& inventory, const Recipe& recipe);

// Takes the ingredients and puts the result in. False, and nothing changes, if
// an ingredient is missing or the result does not fit.
bool craft(Inventory& inventory, const Recipe& recipe);

} // namespace ekrixi::gameplay

#endif // EKRIXI_GAMEPLAY_CRAFTING_HPP
