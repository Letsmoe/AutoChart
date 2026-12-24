#include "thermal_status.hpp"

#include <dlfcn.h>

namespace autochart {

std::optional<int> thermalStatus() {
    // AThermal exists from API 30, above the level the mod is built for.
    using Acquire = void* (*)();
    using Status = int (*)(void*);
    using Release = void (*)(void*);
    static const auto acquire = reinterpret_cast<Acquire>(dlsym(RTLD_DEFAULT, "AThermal_acquireManager"));
    static const auto readStatus = reinterpret_cast<Status>(dlsym(RTLD_DEFAULT, "AThermal_getCurrentThermalStatus"));
    static const auto release = reinterpret_cast<Release>(dlsym(RTLD_DEFAULT, "AThermal_releaseManager"));
    if (!acquire || !readStatus || !release) {
        return std::nullopt;
    }
    void* manager = acquire();
    if (!manager) {
        return std::nullopt;
    }
    const int status = readStatus(manager);
    release(manager);
    if (status < 0) {
        return std::nullopt;
    }
    return status;
}

}
