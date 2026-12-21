#pragma once

#include "models.hpp"
#include <vector>

namespace scarab {

std::vector<GameSystem> buildDefaultSystemsCatalog();
std::vector<RomEntry> buildDemoCatalog();

} // namespace scarab
