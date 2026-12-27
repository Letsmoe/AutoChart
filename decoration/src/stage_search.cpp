#include "decoration/stage_search.hpp"

#include <algorithm>

namespace autochart {
namespace {

bool isDigit(char character) {
    return character >= '0' && character <= '9';
}

// The text with a star for every number and every star in it.
std::string shapeOfPath(std::string_view text) {
    std::string shape;
    for (const char character : text) {
        const bool isNumber = isDigit(character) || character == '*';
        if (!isNumber) {
            shape += character;
        } else if (shape.empty() || shape.back() != '*') {
            shape += '*';
        }
    }
    return shape;
}

std::string_view longestTextWithoutStar(std::string_view search) {
    std::string_view longest;
    while (!search.empty()) {
        const std::string_view piece = search.substr(0, search.find('*'));
        if (piece.size() > longest.size()) {
            longest = piece;
        }
        search.remove_prefix(std::min(search.size(), piece.size() + 1));
    }
    return longest;
}

// Every place in the pattern up to which the path may have been read. The time it takes does not depend on how
// the pattern is made, because anybody can write it.
class PossiblePlaces {
public:
    explicit PossiblePlaces(std::string_view pattern) : pattern(pattern), places(pattern.size() + 1, false), next(places) {}

    void begin() {
        places.front() = true;
    }

    void read(char character) {
        next.assign(places.size(), false);
        for (std::size_t place = 0; place < pattern.size(); place++) {
            if (places[place]) {
                follow(place, character);
            }
        }
        places.swap(next);
    }

    bool isAtEnd() const {
        return places.back();
    }

private:
    void follow(std::size_t place, char character) {
        const bool isNumber = pattern[place] == '*' && isDigit(character);
        if (isNumber) {
            next[place] = true;
        }
        if (isNumber || pattern[place] == character) {
            next[place + 1] = true;
        }
    }

    std::string_view pattern;
    std::vector<bool> places;
    std::vector<bool> next;
};

}

bool isFoundBy(const StageSearch& search, std::string_view path) {
    if (search.path.size() > path.size()) {
        return false;
    }
    const bool mayBeginLater = search.place == FindPlace::End || search.place == FindPlace::Anywhere;
    const bool mayEndEarlier = search.place == FindPlace::Start || search.place == FindPlace::Anywhere;
    PossiblePlaces places(search.path);
    places.begin();
    for (const char character : path) {
        places.read(character);
        if (mayEndEarlier && places.isAtEnd()) {
            return true;
        }
        if (mayBeginLater) {
            places.begin();
        }
    }
    return places.isAtEnd();
}

void StagePaths::add(std::string path) {
    byShape[shapeOfPath(path)].push_back(paths.size());
    paths.push_back(std::move(path));
}

std::vector<std::size_t> StagePaths::find(const StageSearch& search) const {
    std::vector<std::size_t> found = candidates(search);
    std::erase_if(found, [&](std::size_t index) { return !isFoundBy(search, paths[index]); });
    return found;
}

std::vector<std::size_t> StagePaths::candidates(const StageSearch& search) const {
    if (search.place == FindPlace::Whole) {
        const auto sameShape = byShape.find(shapeOfPath(search.path));
        if (sameShape == byShape.end()) {
            return {};
        }
        return sameShape->second;
    }
    const std::string_view text = longestTextWithoutStar(search.path);
    std::vector<std::size_t> withText;
    for (std::size_t index = 0; index < paths.size(); index++) {
        if (paths[index].find(text) != std::string::npos) {
            withText.push_back(index);
        }
    }
    return withText;
}

}
