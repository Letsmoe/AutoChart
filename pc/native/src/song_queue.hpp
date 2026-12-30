#pragma once

#include "autochart/import_queue.hpp"

#include <nlohmann/json.hpp>

namespace autochart::pc {

// The import queue, spoken to in JSON.
class SongQueue {
public:
    explicit SongQueue(const nlohmann::json& request);

    // Throws UserError for an unknown command.
    void apply(const nlohmann::json& command);
    // Its songs with their states, and which one is next.
    nlohmann::json content() const;

private:
    ImportQueue queue;
};

}
