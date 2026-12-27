#include "decoration/light_elements.hpp"

#include "cue_reader.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iterator>
#include <unordered_map>

namespace autochart {
namespace {

constexpr int formatVersion = 1;
constexpr std::size_t mostCopies = 100'000;
constexpr std::size_t mostMemberships = 1'000'000;
// Of kinds that leave the number of channels to the show.
constexpr std::size_t mostFreeChannels = 2;
constexpr double largestSeed = 4'294'967'295;

// How many colour channels each of the ready-made shapes has.
constexpr std::array<std::size_t, builtInKindCount - pieceKindCount> shapeChannels{2, 2, 2, 3, 3, 3, 2, 3, 3, 3,
                                                                                   3, 2, 3, 2, 2, 3, 3, 3, 3, 3};

constexpr std::array<std::string_view, lookCount> lookNames{"light", "lamp", "solid", "glass"};
constexpr std::array<std::string_view, 4> arrangementNames{"single", "row", "ring", "fan"};
constexpr std::array<std::string_view, 3> mirrorNames{"none", "same", "swapped"};
constexpr std::array<std::string_view, 7> motionNames{"still", "spin", "sway", "float", "rings", "leftLasers", "rightLasers"};
constexpr std::array<std::string_view, 3> axisNames{"x", "y", "z"};
constexpr std::array<std::string_view, 6> effectNames{"steady", "pulse", "breathe", "chase", "sweep", "flow"};
constexpr std::array<std::string_view, 4> orderNames{"listed", "middle", "distance", "random"};
constexpr std::array<std::string_view, 4> placeNames{"whole", "start", "end", "anywhere"};

// How addresses of files on somebody's own device begin, besides those with a drive letter.
constexpr std::array<std::string_view, 9> localPathStarts{"file:",     "\\\\",  "~/",      "/home/",   "/users/",
                                                          "/storage/", "/mnt/", "/media/", "/volumes/"};

struct ChannelRange {
    std::size_t fewest;
    std::size_t most;
};

ChannelRange channelRange(std::size_t kind) {
    if (isPiece(kind) || kind == uploadedKind) {
        return {.fewest = 1, .most = mostFreeChannels};
    }
    const std::size_t count = shapeChannels.at(kind - pieceKindCount);
    return {.fewest = count, .most = count};
}

char inLowerCase(char letter) {
    if (letter >= 'A' && letter <= 'Z') {
        return static_cast<char>(letter - 'A' + 'a');
    }
    return letter;
}

bool isLocalPath(std::string_view text) {
    std::string start(text.substr(0, 9));
    std::ranges::transform(start, start.begin(), inLowerCase);
    const bool hasDrive =
        start.size() >= 3 && start[0] >= 'a' && start[0] <= 'z' && start[1] == ':' && (start[2] == '/' || start[2] == '\\');
    return hasDrive || std::ranges::any_of(localPathStarts, [&](std::string_view other) { return start.starts_with(other); });
}

template <typename Choice, std::size_t count>
void readChoice(const Json& source, const char* name, const std::array<std::string_view, count>& names, Choice& choice) {
    if (const Json* value = fieldOf(source, name)) {
        choice = static_cast<Choice>(indexOf(names, *value));
    }
}

void readNumber(const Json& source, const char* name, float& number) {
    if (const Json* value = fieldOf(source, name)) {
        number = toFloat(finiteNumber(*value));
    }
}

void readNumberFromZero(const Json& source, const char* name, float& number) {
    if (const Json* value = fieldOf(source, name)) {
        number = toFloat(numberFromZero(*value));
    }
}

void readShare(const Json& source, const char* name, float& number) {
    readNumberFromZero(source, name, number);
    assertThat(number <= 1);
}

void readTriple(const Json& source, const char* name, Triple& triple) {
    if (const Json* value = fieldOf(source, name)) {
        triple = tripleOf(*value);
    }
}

std::optional<Triple> tripleIfGiven(const Json& source, const char* name) {
    const Json* value = fieldOf(source, name);
    if (!value) {
        return std::nullopt;
    }
    return tripleOf(*value);
}

std::optional<float> numberFromZeroIfGiven(const Json& source, const char* name) {
    const Json* value = fieldOf(source, name);
    if (!value) {
        return std::nullopt;
    }
    return toFloat(numberFromZero(*value));
}

Arrangement readArrangement(const Json& source) {
    Arrangement arrangement;
    const Json* given = fieldOf(source, "arrangement");
    if (!given) {
        return arrangement;
    }
    assertThat(given->is_object());
    readChoice(*given, "type", arrangementNames, arrangement.type);
    if (arrangement.type == ArrangementType::Single) {
        return arrangement;
    }
    if (const Json* count = fieldOf(*given, "count")) {
        arrangement.count = static_cast<int>(wholeNumber(*count, 1, mostCopies));
    }
    readTriple(*given, "spacing", arrangement.spacing);
    readNumber(*given, "twist", arrangement.twist);
    readNumber(*given, "radius", arrangement.radius);
    readNumber(*given, "degrees", arrangement.degrees);
    return arrangement;
}

Motion readMotion(const Json& source) {
    Motion motion;
    const Json* given = fieldOf(source, "motion");
    if (!given) {
        return motion;
    }
    assertThat(given->is_object());
    readChoice(*given, "type", motionNames, motion.type);
    readChoice(*given, "axis", axisNames, motion.axis);
    readNumber(*given, "speed", motion.speed);
    readNumber(*given, "amount", motion.amount);
    const Json* each = fieldOf(*given, "each");
    motion.isEachByItself = !each || *each != false;
    return motion;
}

LightDriver readDriver(const Json& source) {
    if (source == "always") {
        return AlwaysLit{};
    }
    assertThat(source.is_object());
    if (const Json* group = fieldOf(source, "group")) {
        return LightGroupId{static_cast<int>(wholeNumber(*group, 0, 255))};
    }
    return LightEventId{static_cast<int>(wholeNumber(source.at("event"), 0, 4))};
}

Channel plainChannel() {
    Channel channel;
    channel.color = colorMixOf(NamedColor::White);
    return channel;
}

Channel readChannel(const Json& source) {
    assertThat(source.is_object());
    Channel channel = plainChannel();
    if (const Json* light = fieldOf(source, "light")) {
        channel.light = readDriver(*light);
    }
    if (const Json* color = fieldOf(source, "color")) {
        channel.color = readChannelColor(*color);
    }
    readNumberFromZero(source, "brightness", channel.brightness);
    readShare(source, "rest", channel.rest);
    readChoice(source, "effect", effectNames, channel.effect);
    readNumber(source, "speed", channel.speed);
    readShare(source, "offset", channel.offset);
    return channel;
}

std::vector<Channel> readChannels(const Json& source, const ChannelRange& range) {
    const Json* given = fieldOf(source, "channels");
    if (!given) {
        return std::vector<Channel>(range.fewest, plainChannel());
    }
    assertThat(given->is_array() && given->size() >= range.fewest && given->size() <= range.most);
    std::vector<Channel> channels;
    std::ranges::transform(*given, std::back_inserter(channels), readChannel);
    return channels;
}

// As the site counts them: characters beyond the first 65536 are two.
std::size_t lengthOf(const std::string& text) {
    std::size_t length = 0;
    for (const char character : text) {
        const auto byte = static_cast<unsigned char>(character);
        length += static_cast<std::size_t>((byte & 0xC0) != 0x80) + static_cast<std::size_t>(byte >= 0xF0);
    }
    return length;
}

class ShowReader {
public:
    explicit ShowReader(const Json& source) : source(source), cues(show.paths) {}

    ElementShow read() {
        assertThat(source.at("elements").is_array());
        if (const Json* paths = fieldOf(source, "paths")) {
            cues.readNamedPaths(*paths);
        }
        readElements(source.at("elements"));
        if (const Json* groups = fieldOf(source, "groups")) {
            readGroups(*groups);
        }
        if (const Json* stage = fieldOf(source, "stage")) {
            readStage(*stage);
        }
        return std::move(show);
    }

private:
    void readElements(const Json& list) {
        std::size_t copies = 0;
        show.elements.reserve(list.size());
        for (const Json& element : list) {
            show.elements.push_back(readElement(element));
            copies += static_cast<std::size_t>(copyCount(show.elements.back()));
            assertThat(copies <= mostCopies);
        }
    }

    void readGroups(const Json& list) {
        assertThat(list.is_array());
        for (const Json& group : list) {
            show.groups.push_back(readGroup(group));
        }
        checkMemberships();
    }

    void readStage(const Json& stage) {
        assertThat(stage.is_object());
        if (const Json* list = fieldOf(stage, "cues")) {
            show.stage = cues.readList(*list, {.isStage = true}).own;
        }
    }

    LightElement readElement(const Json& entry) {
        assertThat(entry.is_object());
        const std::size_t kind = indexOf(elementKinds, entry.at("kind"));
        LightElement element{.kind = kind};
        takeId(entry);
        element.position = tripleIfGiven(entry, "position");
        element.rotation = tripleIfGiven(entry, "rotation");
        element.scale = tripleIfGiven(entry, "scale");
        element.brightness = numberFromZeroIfGiven(entry, "brightness");
        element.glow = numberFromZeroIfGiven(entry, "glow");
        if (kind == stageObjectKind) {
            readStageObject(entry, element);
        } else {
            readShape(entry, element);
        }
        const std::size_t channels = element.channels.size();
        if (const Json* color = fieldOf(entry, "color")) {
            element.color = cues.readColors(*color, channels);
        }
        if (const Json* list = fieldOf(entry, "cues")) {
            element.cues = cues.readList(*list, {.channels = channels});
        }
        return element;
    }

    static void readShape(const Json& entry, LightElement& element) {
        element.channels = readChannels(entry, channelRange(element.kind));
        element.arrangement = readArrangement(entry);
        element.motion = readMotion(entry);
        readChoice(entry, "mirror", mirrorNames, element.mirror);
        if (isPiece(element.kind)) {
            readChoice(entry, "look", lookNames, element.look);
        }
        if (element.kind == uploadedKind) {
            checkName(entry.at("shape"));
        }
    }

    static void readStageObject(const Json& entry, LightElement& element) {
        StageSearch& stage = element.stage;
        stage.path = entry.at("find").get<std::string>();
        assertThat(!stage.path.empty() && !isLocalPath(stage.path));
        readChoice(entry, "where", placeNames, stage.place);
        if (const Json* duplicates = fieldOf(entry, "duplicates")) {
            stage.duplicates = static_cast<int>(wholeNumber(*duplicates, 1, mostCopies));
        }
        const Json* relit = fieldOf(entry, "relit");
        stage.isRelit = relit && *relit == true;
    }

    ElementGroup readGroup(const Json& entry) {
        assertThat(entry.is_object());
        ElementGroup group;
        assertThat(entry.at("members").is_array());
        for (const Json& member : entry.at("members")) {
            group.members.push_back(readMember(member));
        }
        // Only now, so that it cannot hold itself.
        takeId(entry);
        readTriple(entry, "position", group.position);
        readTriple(entry, "rotation", group.rotation);
        readTriple(entry, "scale", group.scale);
        readTriple(entry, "pivot", group.pivot);
        readNumberFromZero(entry, "brightness", group.brightness);
        readNumberFromZero(entry, "glow", group.glow);
        if (const Json* color = fieldOf(entry, "color")) {
            group.color = cues.readColors(*color, 0);
        }
        group.motion = readMotion(entry);
        readChoice(entry, "order", orderNames, group.order);
        if (const Json* seed = fieldOf(entry, "seed")) {
            group.seed = static_cast<std::uint32_t>(wholeNumber(*seed, 0, largestSeed));
        }
        if (const Json* list = fieldOf(entry, "cues")) {
            group.cues = cues.readList(*list, {.isGroup = true});
        }
        return group;
    }

    Membership readMember(const Json& entry) {
        if (entry.is_string()) {
            return {.thing = thingNamed(entry)};
        }
        assertThat(entry.is_object());
        Membership membership{.thing = thingNamed(entry.at("id"))};
        if (const Json* from = fieldOf(entry, "from")) {
            membership.from = finiteNumber(*from);
        }
        if (const Json* to = fieldOf(entry, "to")) {
            membership.to = finiteNumber(*to);
        }
        return membership;
    }

    std::size_t thingNamed(const Json& id) {
        const auto found = things.find(id.get_ref<const std::string&>());
        assertThat(found != things.end());
        return found->second;
    }

    static const std::string& checkName(const Json& value) {
        const std::string& name = value.get_ref<const std::string&>();
        assertThat(!name.empty() && lengthOf(name) <= mostNameLength && !isLocalPath(name));
        return name;
    }

    void takeId(const Json& entry) {
        const bool isNew = things.emplace(checkName(entry.at("id")), things.size()).second;
        assertThat(isNew);
    }

    // Counts from the outside in, so that groups in groups cannot take long.
    void checkMemberships() const {
        std::vector<std::size_t> above(things.size(), 0);
        std::size_t total = 0;
        for (std::size_t index = show.groups.size(); index-- > 0;) {
            const std::size_t ofMember = above[show.elements.size() + index] + 1;
            const std::vector<Membership>& members = show.groups[index].members;
            total += ofMember * members.size();
            assertThat(total <= mostMemberships);
            std::ranges::for_each(members, [&](const Membership& member) { above[member.thing] += ofMember; });
        }
    }

    const Json& source;
    ElementShow show;
    CueReader cues;
    // By id: the elements, then the groups.
    std::unordered_map<std::string, std::size_t> things;
};

}

ShowFile readShow(std::string_view file) {
    if (file.size() > mostShowBytes) {
        throw UserError("The light show of this level is too large");
    }
    try {
        const Json source = Json::parse(file);
        assertThat(source.is_object() && source.at("version") == formatVersion);
        if (const Json* beatmap = fieldOf(source, "sameAs")) {
            return SharedShow{.beatmap = beatmap->get<std::string>()};
        }
        return ShowReader(source).read();
    } catch (const Json::exception&) {
        throw UserError("The light show of this level cannot be read");
    }
}

int copiesOnOneSide(const LightElement& element) {
    if (element.kind == stageObjectKind) {
        return element.stage.duplicates.value_or(1);
    }
    if (element.arrangement.type == ArrangementType::Single) {
        return 1;
    }
    return element.arrangement.count;
}

int copyCount(const LightElement& element) {
    if (element.mirror == MirrorType::None) {
        return copiesOnOneSide(element);
    }
    return 2 * copiesOnOneSide(element);
}

}
