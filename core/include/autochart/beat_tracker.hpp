#pragma once

#include <vector>

namespace autochart {

// The frames of a song's beats, evenly spaced as far as the song allows. The probabilities say how sure the model
// is of a beat at each frame. Without any clear beat the spacing is that of 120 beats a minute.
std::vector<int> trackBeats(const std::vector<float>& probabilities, int framesPerSecond);

}
