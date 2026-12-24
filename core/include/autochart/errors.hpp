#pragma once

#include <stdexcept>

namespace autochart {

// The message is shown to the player as it is.
class UserError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

}
