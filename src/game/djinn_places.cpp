#include "game/djinn_places.h"

#include <array>

namespace bd::game {

namespace {

// By the bit of each Djinn: Venus 0-22, Mercury 23-40, Mars 41-64,
// Jupiter 65-82; the first 18 of each element stay with the party.
constexpr std::array<const char*, 83> kPlaces = {
    "Joins on its own as you leave the Goma Plateau.",  // 0
    "Kaocho: from the palace stairs, use Grip on the left flagpole.",  // 1
    "Comes with Himi in Yamata.",  // 2
    "Warrior's Hill.",  // 3
    "Comes with Himi in Yamata.",  // 4
    "Kolima Forest, at the end of the scene there.",  // 5
    "A battle on the world map north of Border Town.",  // 6
    "A battle on the world map southeast of Belinsk.",  // 7
    "Passaj Mountain Climb: in a cave along the way up.",  // 8
    "Belinsk Ruins: break the pillars with Crush.",  // 9
    "Konpa Gate: use Whirlwind on the flower.",  // 10
    "Kolima: in the tree maze, once the village is healed.",  // 11
    "Passaj, after the Grave Eclipse: a side quest there.",  // 12
    "Teppe Ruins.",  // 13
    "Harapa: the western building, after the Harapa Ruins.",  // 14
    "Comes with Himi in Yamata.",  // 15
    "Comes with Himi in Yamata.",  // 16
    "Yamata Ruins.",  // 17
    nullptr,  // 18, only for a while
    nullptr,  // 19, only for a while
    nullptr,  // 20, only for a while
    nullptr,  // 21, only for a while
    nullptr,  // 22, only for a while
    "Comes with Rief at the Konpa Cave.",  // 23
    "Comes with Amiti in Ayuthay.",  // 24
    "Carver's Camp: use Growth below the broken bridge.",  // 25
    "Harapa Ruins.",  // 26
    "Belinsk: the house above the kitchen; freeze a puddle.",  // 27
    "Comes with Amiti in Ayuthay.",  // 28
    "Belinsk Ruins, before going in.",  // 29
    "Snowdrift Shrine.",  // 30
    "Gaia Falls Islet: use Grip.",  // 31
    "Kolima Junction: behind the waterfall.",  // 32
    "Harun Village: in the cave.",  // 33
    "Barai Temple: use Fireball.",  // 34
    "Port Rago: below ground, once the water is lowered.",  // 35
    "Comes with Amiti in Ayuthay.",  // 36
    "Iceberg Outpost.",  // 37
    "A battle on the world map southwest of Tonfon.",  // 38
    "Belinsk: the upper right of the port.",  // 39
    "Outside the Teppe Ruins, on the ice: help the fisherman.",  // 40
    "A battle on the world map, on the dirt road south to Konpa Gate.",  // 41
    "Te Rya.",  // 42
    "A battle on the world map in Nihan, below the mountain near Yamata.",  // 43
    "Phantasmal Bog.",  // 44
    "Comes with Eoleo in Belinsk.",  // 45
    "Kaocho.",  // 46
    "Comes with Himi in Yamata.",  // 47
    "Comes with Eoleo in Belinsk.",  // 48
    "Tonfon.",  // 49
    "Comes with Eoleo in Belinsk.",  // 50
    "Harapa.",  // 51
    "Burning Island Cave.",  // 52
    "Patcher's Place.",  // 53
    "Comes with Eoleo in Belinsk.",  // 54
    "Passaj Mountain Climb.",  // 55
    "Comes with Eoleo in Belinsk.",  // 56
    "Champa.",  // 57
    "Apollo Sanctum.",  // 58
    nullptr,  // 59, only for a while
    nullptr,  // 60, only for a while
    nullptr,  // 61, only for a while
    nullptr,  // 62, only for a while
    nullptr,  // 63, only for a while
    nullptr,  // 64, only for a while
    "Goma Highlands Road: the raised part, reached from Carver's Camp.",  // 65
    "Comes with Sveta in the Belinsk Ruins.",  // 66
    "Comes with Sveta in the Belinsk Ruins.",  // 67
    "Talon Peak, after the Mountain Roc.",  // 68
    "Ouroboros.",  // 69
    "Border Town: the wooden building; use Grip from the stone gate.",  // 70
    "A battle on the world map, on the largest sandy island southeast of the main continent.",  // 71
    "Comes with Himi in Yamata.",  // 72
    "Comes with Sveta in the Belinsk Ruins.",  // 73
    "Konpa Ruins: on the roof, with Grip.",  // 74
    "Outside Ayuthay, by raft.",  // 75
    "Otka Island, on the first screen.",  // 76
    "Craggy Peak.",  // 77
    "A battle on the world map in the forest west of Kaocho.",  // 78
    "Saha Cistern: use Move and Crush.",  // 79
    "Comes with Sveta in the Belinsk Ruins.",  // 80
    "Comes with Sveta in the Belinsk Ruins.",  // 81
    "Yamata: move the northwest pillar, then use Crush.",  // 82
};

}  // namespace

const char* djinn_place(int bit) {
  if (bit < 0 || bit >= static_cast<int>(kPlaces.size())) return nullptr;
  return kPlaces[static_cast<std::size_t>(bit)];
}

}  // namespace bd::game
