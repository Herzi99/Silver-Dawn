#include "game/party_follow.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace bd::game {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr std::uint32_t kMainMemory = 0x02000000, kMainMemorySize = 0x00400000;

bool in_main_memory(std::uint32_t address) {
  return address >= kMainMemory && address < kMainMemory + kMainMemorySize && (address & 3) == 0;
}

std::uint32_t read16(runtime::Bus& bus, std::uint32_t address) {
  return (bus.read32(address & ~3u) >> ((address & 2) * 8)) & 0xFFFF;
}

std::uint32_t read8(runtime::Bus& bus, std::uint32_t address) {
  return (bus.read32(address & ~3u) >> ((address & 3) * 8)) & 0xFF;
}

void write16(runtime::Bus& bus, std::uint32_t address, std::uint32_t value) {
  const std::uint32_t word = address & ~3u, shift = (address & 2) * 8;
  bus.write32(word, (bus.read32(word) & ~(0xFFFFu << shift)) | ((value & 0xFFFF) << shift));
}

void write8(runtime::Bus& bus, std::uint32_t address, std::uint32_t value) {
  const std::uint32_t word = address & ~3u, shift = (address & 3) * 8;
  bus.write32(word, (bus.read32(word) & ~(0xFFu << shift)) | ((value & 0xFF) << shift));
}

bool flag_set(runtime::Bus& bus, std::uint32_t flag) {
  return ((read8(bus, PartyFollow::kFlags + (flag >> 3)) >> (flag & 7)) & 1) != 0;
}

FieldPoint place_of(runtime::Bus& bus, std::uint32_t actor) {
  const std::uint32_t p = actor + PartyFollow::kPositionOffset;
  return {static_cast<std::int32_t>(bus.read32(p)), static_cast<std::int32_t>(bus.read32(p + 4)),
          static_cast<std::int32_t>(bus.read32(p + 8))};
}

double distance(const FieldPoint& a, const FieldPoint& b) {
  return std::hypot(static_cast<double>(a.x) - b.x, static_cast<double>(a.z) - b.z);
}

}  // namespace

std::uint16_t facing_for(std::int32_t dx, std::int32_t dz) {
  const double angle = std::atan2(static_cast<double>(dx), static_cast<double>(dz));
  return static_cast<std::uint16_t>(static_cast<std::int32_t>(std::lround(angle * 65536.0 / (2 * kPi))) & 0xFFFF);
}

FieldPoint point_back(const FieldPoint& from, const std::deque<FieldPoint>& trail, std::int64_t back) {
  FieldPoint here = from;
  double left = static_cast<double>(back);
  for (auto it = trail.rbegin(); it != trail.rend(); ++it) {
    const double step = distance(here, *it);
    if (step >= left && step > 0) {
      const double t = left / step;
      return {static_cast<std::int32_t>(std::lround(here.x + (it->x - here.x) * t)),
              static_cast<std::int32_t>(std::lround(here.y + (it->y - here.y) * t)),
              static_cast<std::int32_t>(std::lround(here.z + (it->z - here.z) * t))};
    }
    left -= step;
    here = *it;
  }
  return here;
}

bool PartyFollow::on_field(runtime::Bus& bus, std::uint32_t& scene, std::uint32_t& leader) const {
  if (bus.read32(kGameCodeAddress) != kGameCode || ((bus.read32(kVersionWord) >> 16) & 0xFF) != 0) return false;
  // The hooked address holds the field's function only while the field's
  // overlay is in memory.
  if (bus.read32(kHookAddress & ~1u) != kHookCode) return false;
  scene = bus.read32(kScenePointer);
  if (!in_main_memory(scene) || bus.read32(scene) != kFieldControlTable) return false;
  const std::uint32_t number =
      flag_set(bus, kSixthCharacterFlag) ? kSixthCharacter : read16(bus, kState + kCharacterOffset);
  if (number >= 8) return false;
  leader = bus.read32(kCharacters + 4 * number);
  return in_main_memory(leader);
}

void PartyFollow::before(runtime::Machine&) {}

bool PartyFollow::make(runtime::Machine& machine, std::uint32_t scene, std::uint32_t leader, Companion& companion,
                       int place) {
  runtime::Bus& bus = machine.bus();
  // Not put into a townspeople slot (0x021468FC): the game's scenes of the story
  // put their own people into those slots by number, and one put where a
  // companion was would end it, or a scene would find a companion where it
  // looks for its own person. kMakePerson has put it into the area's list of
  // things already (under kSceneListOffset), which moves and draws it.
  const std::uint32_t actor = machine.call_guest(kMakePerson, {scene, companion.character});
  if (!in_main_memory(actor)) return false;
  // Behind the leader, the way it faces.
  const FieldPoint lead = place_of(bus, leader);
  const std::uint16_t facing = static_cast<std::uint16_t>(read16(bus, leader + kFacingOffset));
  const double angle = facing * 2 * kPi / 65536.0, back = static_cast<double>(kSpacing) * (place + 1);
  const FieldPoint at{static_cast<std::int32_t>(std::lround(lead.x - std::sin(angle) * back)), lead.y,
                      static_cast<std::int32_t>(std::lround(lead.z - std::cos(angle) * back))};
  const auto u = [](std::int32_t v) { return static_cast<std::uint32_t>(v); };
  machine.call_guest(kSetPosition, {actor + kPositionOffset, u(at.x), u(at.y), u(at.z)});
  machine.call_guest(kSetFacing, {actor + kPositionOffset, facing});
  bus.write32(actor + kFacingOffset, facing | (static_cast<std::uint32_t>(facing) << 16));
  machine.call_guest(kSetMotionFlags, {actor + kPositionOffset, 4});
  machine.call_guest(kSetHome, {actor, u(at.x), u(at.y), u(at.z)});
  write8(bus, actor + 0x33, 1);
  write8(bus, actor + 0x34, 1);
  // Not in the way: the leader walks through, and nothing to talk to.
  write8(bus, actor + kPassOffset, 1);
  machine.call_guest(kSetBehaviour, {actor, 0});
  companion.actor = actor;
  companion.kind = bus.read32(actor);
  companion.place = at;
  companion.facing = facing;
  companion.animation = -1;
  companion.still_frames = kStandFrames;
  companion.drawn = read8(bus, actor + kDrawnOffset);
  companion.hidden = false;
  play(machine, companion, "STAND");
  return true;
}

void PartyFollow::play(runtime::Machine& machine, Companion& companion, const char* name) {
  runtime::Bus& bus = machine.bus();
  const std::uint32_t list = bus.read32(companion.actor + kAnimationsOffset);
  const std::uint32_t count = bus.read32(companion.actor + kAnimationCountOffset);
  if (!in_main_memory(list) || count > 256) return;
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint32_t entry = bus.read32(list + 12 * i);
    if (!in_main_memory(entry)) continue;
    const std::uint32_t text = bus.read32(entry + 4);
    if (text < kMainMemory || text >= kMainMemory + kMainMemorySize) continue;
    bool same = true;
    for (std::size_t k = 0; k <= std::strlen(name); ++k) {
      const std::uint32_t c = read8(bus, text + static_cast<std::uint32_t>(k));
      if (c != static_cast<std::uint8_t>(name[k])) {
        same = false;
        break;
      }
    }
    if (!same) continue;
    // Chosen here, not by the game from how the companion moves: its place
    // now and before are written the same, so the game would pick STAND.
    write16(bus, companion.actor + kAutoAnimationOffset, 0);
    // The index playing, as the player has it: the game may have changed it.
    const auto playing = static_cast<std::int16_t>(
        read16(bus, companion.actor + kAnimationPlayerOffset + kPlayingOffset));
    if (playing != static_cast<int>(i)) {
      machine.call_guest(kPlayAnimation, {companion.actor + kAnimationPlayerOffset, i, 1, 1});
    }
    companion.animation = static_cast<int>(i);
    return;
  }
}

bool PartyFollow::present(runtime::Bus& bus, std::uint32_t scene, const Companion& c) const {
  if (c.actor == 0 || !in_main_memory(c.actor) || bus.read32(c.actor) != c.kind) return false;
  // Still in the area's list of things, where kMakePerson put it: next to
  // the list's node in the scene (kListNext, kListPrevious), or under it
  // (kListFirstChild). An area that loads anew has a list of its own.
  const std::uint32_t node = scene + kSceneListOffset;
  const auto walk = [&](std::uint32_t from, std::uint32_t link) {
    std::uint32_t at = from;
    for (int i = 0; i < kLongestList && in_main_memory(at); ++i) {
      if (at == c.actor) return true;
      at = bus.read32(at + link);
    }
    return false;
  };
  return walk(bus.read32(node + kListNext), kListNext) || walk(bus.read32(node + kListPrevious), kListPrevious) ||
         walk(bus.read32(node + kListFirstChild), kListNext);
}

bool PartyFollow::game_has(runtime::Bus& bus, const Companion& c) const {
  if (bus.read32(kCharacters + 4 * c.character) != 0) return true;
  // A person of the same kind as the companion (its first word, the class),
  // with the same character, that is not one of the companions.
  const std::uint32_t kind = bus.read32(c.actor);
  for (std::uint32_t s = kFirstPeopleSlot; s <= kLastPeopleSlot; ++s) {
    const std::uint32_t other = bus.read32(kPeople + 4 * s);
    if (!in_main_memory(other) || bus.read32(other) != kind) continue;
    if (std::any_of(companions_.begin(), companions_.end(),
                    [other](const Companion& k) { return k.actor == other; }))
      continue;
    if (bus.read32(other + kCharacterNumberOffset) == c.character) return true;
  }
  return false;
}

void PartyFollow::show(runtime::Bus& bus, Companion& c, bool shown) {
  if (c.hidden == !shown) return;
  write8(bus, c.actor + kDrawnOffset, shown ? c.drawn : 0);
  c.hidden = !shown;
}

void PartyFollow::after(runtime::Machine& machine) {
  const int count = count_.load();
  runtime::Bus& bus = machine.bus();
  std::uint32_t scene = 0, leader = 0;
  // Another scene (a menu, a battle): the companions are kept as they are.
  if (!on_field(bus, scene, leader)) return;
  // Too deep in nested calls for the game's functions called here: the
  // machine would cut them off. The companions wait for the next frame.
  if (machine.nesting_room() < kNestingNeeded) return;

  const FieldPoint lead = place_of(bus, leader);
  if (leader != leader_) {
    // Another area: the companions went with the old one.
    for (Companion& c : companions_) c = Companion{};
    trail_.clear();
    leader_ = leader;
    last_leader_ = lead;
  }

  // Switched off, or on the ship: those made are hidden until they are
  // wanted again; then they come out where the leader is.
  if (count <= 0 || read16(bus, kState + kModeOffset) == kOtherMode) {
    for (Companion& c : companions_) {
      if (!present(bus, scene, c)) continue;
      show(bus, c, false);
      c.resting = true;
    }
    trail_.clear();
    last_leader_ = lead;
    return;
  }

  // Who walks behind: the front row without the leader.
  const std::uint32_t leader_character =
      flag_set(bus, kSixthCharacterFlag) ? kSixthCharacter : read16(bus, kState + kCharacterOffset);
  std::array<std::uint32_t, kMostCompanions> wanted;
  wanted.fill(0xFF);
  int n = 0;
  for (std::uint32_t i = 0; i < 4 && n < std::min(count, kMostCompanions); ++i) {
    const std::uint32_t character = read8(bus, kPartyOrder + i);
    if (character == 0xFF) break;
    if (character >= 8 || character == leader_character) continue;
    wanted[static_cast<std::size_t>(n++)] = character;
  }

  last_leader_ = lead;
  if (trail_.empty() || distance(lead, trail_.back()) >= kTrailStep) {
    trail_.push_back(lead);
    while (trail_.size() > 64) trail_.pop_front();
  }

  for (std::size_t k = 0; k < companions_.size(); ++k) {
    Companion& c = companions_[k];
    const bool there = present(bus, scene, c);
    if (c.character != wanted[k] || !there) {
      // Another character now (or none), or gone: one still there is no
      // longer drawn, and goes with the area.
      if (there) show(bus, c, false);
      c = Companion{};
      c.character = wanted[k];
      if (c.character == 0xFF) continue;
      if (!make(machine, scene, leader, c, static_cast<int>(k))) {
        c = Companion{};
        continue;
      }
      // The trail behind the leader starts where the companions stand.
      if (k + 1 == static_cast<std::size_t>(n) || k + 1 == companions_.size()) {
        trail_.clear();
        for (std::size_t j = k + 1; j-- > 0;) trail_.push_back(companions_[j].place);
        trail_.push_back(lead);
      }
      continue;
    }
    if (c.resting) {
      // Out again (off the ship, or switched on): at the leader's place.
      c.resting = false;
      c.place = lead;
    }

    // The game has the character itself (in a scene of the story): it is
    // not drawn twice; it stands where it is until it is free again.
    const bool game_has_it = game_has(bus, c);
    show(bus, c, !game_has_it);
    if (game_has_it) continue;
    const FieldPoint want = point_back(lead, trail_, static_cast<std::int64_t>(kSpacing) * static_cast<std::int64_t>(k + 1));
    const std::int32_t dx = want.x - c.place.x, dz = want.z - c.place.z;
    const double step = std::hypot(static_cast<double>(dx), static_cast<double>(dz));
    const std::uint32_t p = c.actor + kPositionOffset;
    if (step > kStillStep) {
      // Turns toward the way it goes, a little each frame.
      const auto turn = static_cast<std::int16_t>(facing_for(dx, dz) - c.facing);
      c.facing = static_cast<std::uint16_t>(c.facing + std::clamp<int>(turn, -kMostTurn, kMostTurn));
      c.still_frames = 0;
      // Runs above kRunStep a frame, walks again below kWalkStep.
      c.running = c.running ? step > kWalkStep : step > kRunStep;
      play(machine, c, c.running ? "RUN" : "WALK");
    } else if (++c.still_frames >= kStandFrames) {
      c.running = false;
      play(machine, c, "STAND");
    }
    bus.write32(c.actor + kFacingOffset, c.facing | (static_cast<std::uint32_t>(c.facing) << 16));
    // Where it is, as the place now and before: the game moves a person from
    // the one toward the other, and is to move this one not at all.
    for (const std::uint32_t at : {p, p + 0xC}) {
      bus.write32(at, static_cast<std::uint32_t>(want.x));
      bus.write32(at + 4, static_cast<std::uint32_t>(want.y));
      bus.write32(at + 8, static_cast<std::uint32_t>(want.z));
    }
    c.place = want;
  }
}

}  // namespace bd::game
