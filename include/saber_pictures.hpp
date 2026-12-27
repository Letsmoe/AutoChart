#pragma once

#include "decoration/saber_shelf.hpp"

#include "beatsaber-hook/shared/safeptr.hpp"

#include "UnityEngine/Sprite.hpp"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace autochart {

// Small pictures of sabers for the list, taken by the game itself. Main thread only.
class SaberPictures {
public:
    static SaberPictures& instance();

    // Null until it is taken. Pictures are taken one at a time, so that the menu does not stutter.
    UnityEngine::Sprite* picture(const SaberChoice& choice);

    // Called when all that were asked for are there.
    std::function<void()> onTaken;

private:
    void takeNext();

    std::map<std::string, safe_ptr<UnityEngine::Sprite*>> taken;
    std::vector<SaberChoice> wanted;
};

}
