# How the light show is made

Before lighting a song, the mod splits it where its sound changes, into quiet and steady parts, build-ups and
peaks. Each kind of part has its own light groups, brightness, colours and speed; parts that sound alike look
alike. Parts begin with a bar: of the four beats, the one where the sound changes most is taken for the first, which
is right for about three of four songs. The stage goes dark before a drop, and the lights come on at it. The model decides when lights change
and which, and the plan turns its wishes into what the part allows.

The back lights, which colour the air all around, are left out of that: they only fade slowly, over a second or
more, between the colours and brightness of the parts (`core/src/background_glow.cpp`).

Lights may flash most of the stage at most twice in any second. That
is counted from the level's light events, not from what the headset shows, and is no medical guarantee.

**Stages:** The First, Origins, Triangle, Nice, Big Mirror, Dragons, Panic, Timbaland, FitBeat, BTS, Billie and
Kaleidoscope. **Auto stage** compares a song's pace, brightness and contrast between quiet and loud with the
music each stage suits (`core/src/stage.cpp`, a matter of taste).

**Dragons 2.0** is one of the game's newer stages, whose lamps are lit, turned and moved one by one. Auto stage does
not pick it; choose it with the arrows. Its show follows the song's beats (`core/src/beat_tracker.cpp`) instead of
the model's wishes: white laser walls breathe in quiet parts, laser fans and pulsing edges keep the beat in steady
ones, and at a drop three sets of blades fly in and spin inside circling rings (`core/src/dragons_show.cpp`). The
flash limit counts its edges, chevron, lasers and blades; small lamps that light up in a wave are not counted. The
other newer stages have other lamps and would each need a show of their own.

**Colours:** the stage and the notes take their colours from the song's cover (`core/src/stage_colors.cpp`). The
strongest one leads the lights, with a second pair for the peaks, and is always on one hand. The other hand gets the
strongest colour that cannot be mixed up with it, or blue, pink or orange if the cover has none. Covers that are all but
grey, and songs with the mod's own cover, get the pink and blue of AutoChart. Walls stay red.
The colours are part of the level (`_colorSchemes` in `Info.dat`), so they
do not depend on where it is started from. The player's own **override environment** and **override colours**
settings are meant to win over the level's.

Levels from before the light shows were planned count as finished. To get a new show, delete the level in the
game and choose **Import now**, or choose another stage.
