#pragma once

#include "autochart/cancellation.hpp"
#include "autochart/extras.hpp"
#include "autochart/light_show.hpp"
#include "autochart/song_plan.hpp"
#include "model/charter.hpp"
#include "model/event_graphs.hpp"
#include "model/manifest.hpp"

#include <vector>

namespace autochart {

// The light show, the same for all difficulties.
std::vector<LightEvent> lightSong(SongMemory& memory, int songFrames, const SongPlan& plan, const Manifest& manifest, EventGraphs& graphs,
                                  const CancellationToken& cancellation, unsigned seed);

// Arcs, chains, bombs and walls for a finished chart.
ChartExtras addExtras(const std::vector<Instant>& instants, Difficulty difficulty, SongMemory& memory, int songFrames,
                      const ExtraSwitches& switches, const ExtraAmounts& amounts, const Manifest& manifest, EventGraphs& graphs,
                      const CancellationToken& cancellation, unsigned seed);

}
