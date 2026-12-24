#pragma once

#include <optional>

namespace autochart {

// The headset's heat by Android's AThermalStatus, 0 for none; nothing if it is not readable.
std::optional<int> thermalStatus();

}
