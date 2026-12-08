#pragma once

// What a shop item is called, says and looks like (hud.cpp), shared with the shop.

#include "game/hud_icons.h"
#include "sim/fitting.h"

#include <string>

namespace cr {

std::string itemName(const ShopItem& it);
std::string itemLine(const ShopItem& it);
Icon itemIcon(const ShopItem& it);

} // namespace cr
