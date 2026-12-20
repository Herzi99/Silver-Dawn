#include "game/party_follow.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>

#include "core/log.h"

namespace bd::game {

namespace {

std::string hex(std::uint32_t value) {
  char text[12];
  std::snprintf(text, sizeof text, "0x%08X", value);
  return text;
}

constexpr double kPi = 3.14159265358979323846;
constexpr std::uint32_t kMainMemory = 0x02000000, kMainMemorySize = 0x00400000;

// The DS's 4 MiB, or the extra memory the game's heap may be given
// (nds::Arm9Bus::kExtraRamBase, 6 MiB).
bool in_main_memory(std::uint32_t address) {
  return ((address >= kMainMemory && address < kMainMemory + kMainMemorySize) ||
          (address >= 0x02800000u && address < 0x02E00000u)) && (address & 3) == 0;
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

// The game's heap's free bytes, and its largest free block, for the log.
std::pair<std::uint32_t, std::uint32_t> heap_free(runtime::Bus& bus) {
  const std::uint32_t heap = bus.read32(PartyFollow::kHeapPointer);
  if (!in_main_memory(heap)) return {0, 0};
  std::uint32_t total = 0, largest = 0;
  std::uint32_t block = bus.read32(heap + PartyFollow::kFreeListOffset);
  for (int i = 0; i < 4096 && in_main_memory(block); ++i) {
    const std::uint32_t size = bus.read32(block + PartyFollow::kBlockSizeOffset);
    total += size;
    largest = std::max(largest, size);
    block = bus.read32(block + PartyFollow::kBlockNextOffset);
  }
  return {total, largest};
}


// Temporary: what the leader does, for finding jumps and rides.
std::string anim_name(runtime::Bus& bus, std::uint32_t actor, int index) {
  const std::uint32_t list = bus.read32(actor + PartyFollow::kAnimationsOffset);
  const std::uint32_t count = bus.read32(actor + PartyFollow::kAnimationCountOffset);
  if (!in_main_memory(list) || index < 0 || static_cast<std::uint32_t>(index) >= count || count > 256) return "?";
  const std::uint32_t entry = bus.read32(list + 12 * static_cast<std::uint32_t>(index));
  if (!in_main_memory(entry)) return "?";
  const std::uint32_t text = bus.read32(entry + 4);
  if (!in_main_memory(text)) return "?";
  std::string out;
  for (std::uint32_t k = 0; k < 24; ++k) {
    const std::uint32_t c = read8(bus, text + k);
    if (c == 0) break;
    out += static_cast<char>(c);
  }
  return out;
}

struct Tracer {
  bool on = std::getenv("BD_PARTY_TRACE") != nullptr;
  std::uint32_t leader = 0, frame = 0;
  int anim = -999;
  std::array<std::uint32_t, 0xC0> words{};
  std::array<std::uint32_t, 0x40> state{};
  FieldPoint last;
  void run(runtime::Bus& bus, std::uint32_t actor) {
    if (!on) return;
    ++frame;
    const std::uint32_t count = bus.read32(actor + PartyFollow::kAnimationCountOffset);
    if (actor != leader) {
      leader = actor;
      std::string names;
      for (std::uint32_t i = 0; i < count && i < 256; ++i)
        names += " " + std::to_string(i) + ":" + anim_name(bus, actor, static_cast<int>(i));
      log::info("party", "TRACE leader " + hex(actor) + " animations" + names);
      for (std::uint32_t i = 0; i < words.size(); ++i) words[i] = bus.read32(actor + 4 * i);
      for (std::uint32_t i = 0; i < state.size(); ++i) state[i] = bus.read32(PartyFollow::kState + 0x2C00 + 4 * i);
    }
    const auto index = static_cast<std::int16_t>(read16(bus, actor + PartyFollow::kAnimationPlayerOffset + PartyFollow::kPlayingOffset));
    const FieldPoint at = place_of(bus, actor);
    const bool moved_up = std::abs(at.y - last.y) > 0x40;
    if (index != anim || moved_up || frame % 60 == 0) {
      std::string diff;
      for (std::uint32_t i = 0; i < words.size(); ++i) {
        const std::uint32_t w = bus.read32(actor + 4 * i);
        if (w != words[i] && !(i >= 0x17 && i < 0x26)) diff += " +" + hex(4 * i).substr(6) + "=" + hex(w);
        words[i] = w;
      }
      std::string sdiff;
      for (std::uint32_t i = 0; i < state.size(); ++i) {
        const std::uint32_t w = bus.read32(PartyFollow::kState + 0x2C00 + 4 * i);
        if (w != state[i]) sdiff += " s" + hex(0x2C00 + 4 * i).substr(4) + "=" + hex(w);
        state[i] = w;
      }
      log::info("party", "TRACE f" + std::to_string(frame) + " anim " + std::to_string(index) + " " +
                             anim_name(bus, actor, index) + " at " + std::to_string(at.x) + "," + std::to_string(at.y) +
                             "," + std::to_string(at.z) + " dy " + std::to_string(at.y - last.y) +
                             " mode " + std::to_string(read16(bus, PartyFollow::kState + PartyFollow::kModeOffset)) +
                             " drawn " + std::to_string(read8(bus, actor + PartyFollow::kDrawnOffset)) + " |" + diff + " |" + sdiff);
      anim = index;
    }
    last = at;
  }
};
Tracer tracer;

}  // namespace

std::uint16_t facing_for(std::int32_t dx, std::int32_t dz) {
  const double angle = std::atan2(static_cast<double>(dx), static_cast<double>(dz));
  return static_cast<std::uint16_t>(static_cast<std::int32_t>(std::lround(angle * 65536.0 / (2 * kPi))) & 0xFFFF);
}

double trail_length(const FieldPoint& a, const FieldPoint& b) {
  return std::max(distance(a, b), std::abs(static_cast<double>(a.y) - b.y));
}

FieldPoint point_back(const FieldPoint& from, const std::deque<FieldPoint>& trail, std::int64_t back,
                      std::size_t* leg) {
  FieldPoint here = from;
  double left = static_cast<double>(back);
  if (leg) *leg = trail.size();
  for (auto it = trail.rbegin(); it != trail.rend(); ++it) {
    const double step = trail_length(here, *it);
    if (step >= left && step > 0) {
      if (leg) *leg = static_cast<std::size_t>(trail.rend() - it) - 1;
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

const char* trail_move(const std::string& name) {
  for (const char* move : PartyFollow::kMoves)
    if (name == move) return move;
  return nullptr;
}

bool in_air(const char* move) {
  return move && std::any_of(PartyFollow::kAirMoves.begin(), PartyFollow::kAirMoves.end(),
                             [move](const char* air) { return std::strcmp(move, air) == 0; });
}

bool walk_animation(const std::string& name) {
  return std::any_of(PartyFollow::kWalks.begin(), PartyFollow::kWalks.end(),
                     [&name](const char* walk) { return name == walk; });
}

std::uint32_t PartyFollow::field_scene(runtime::Bus& bus) const {
  const std::uint32_t scene = bus.read32(kScenePointer);
  if (in_main_memory(scene) && bus.read32(scene) == kFieldControlTable) {
    field_ = scene;
    return scene;
  }
  // After a menu (the game's, or a message: searching a barrel), the scene
  // pointer still points to it, while the field goes on: the field's own,
  // as long as it is there.
  if (in_main_memory(field_) && bus.read32(field_) == kFieldControlTable) return field_;
  field_ = 0;
  return 0;
}

bool PartyFollow::on_field(runtime::Bus& bus, std::uint32_t& scene, std::uint32_t& leader) const {
  if (bus.read32(kGameCodeAddress) != kGameCode || ((bus.read32(kVersionWord) >> 16) & 0xFF) != 0) return false;
  // The hooked address holds the field's function only while the field's
  // overlay is in memory.
  if (bus.read32(kHookAddress & ~1u) != kHookCode) return false;
  scene = field_scene(bus);
  if (scene == 0) return false;
  const std::uint32_t number =
      flag_set(bus, kSixthCharacterFlag) ? kSixthCharacter : read16(bus, kState + kCharacterOffset);
  if (number >= 8) return false;
  leader = bus.read32(kCharacters + 4 * number);
  return in_main_memory(leader);
}

const char* PartyFollow::off_field_reason(runtime::Bus& bus) const {
  if (bus.read32(kGameCodeAddress) != kGameCode || ((bus.read32(kVersionWord) >> 16) & 0xFF) != 0)
    return "not the European game";
  if (bus.read32(kHookAddress & ~1u) != kHookCode) return "the field's code is not in memory";
  const std::uint32_t scene = bus.read32(kScenePointer);
  if (field_scene(bus) == 0) {
    static std::string text;
    text = "another scene than the field (" + hex(scene) + ", " + hex(in_main_memory(scene) ? bus.read32(scene) : 0) + ")";
    return text.c_str();
  }
  const std::uint32_t number =
      flag_set(bus, kSixthCharacterFlag) ? kSixthCharacter : read16(bus, kState + kCharacterOffset);
  if (number >= 8) return "no leader";
  return "the leader has no person";
}

void PartyFollow::note(const std::string& doing) {
  if (doing_ == doing) return;
  doing_ = doing;
  log::info("party", std::string("the companions: ") + doing);
}

void PartyFollow::before(runtime::Machine& machine) {
  runtime::Bus& bus = machine.bus();
  // A field frame that does not come back to its caller leaves the
  // companions standing: logged, to find out when.
  if (++without_after_ == 120) log::info("party", "120 field frames begun without coming back to their caller");
  // The animations chosen in after, started as the game's own calls.
  for (Companion& c : companions_) {
    if (c.start < 0) continue;
    const int start = c.start;
    c.start = -1;
    if (c.making || !present(bus, c)) continue;
    const std::uint32_t player = c.actor + kAnimationPlayerOffset;
    if (!machine.call_guest_first(kPlayAnimation, {player, static_cast<std::uint32_t>(start), 1, 1}, nullptr))
      c.animation = -1;  // Chosen again in after.
  }
  // A companion asked for in after: the game makes its person before this
  // field frame, as its own call (it may have to read the model from the
  // cartridge, and wait for that), and made places it.
  if (ask_ < 0) return;
  const auto k = static_cast<std::size_t>(ask_);
  ask_ = -1;
  std::uint32_t scene = 0, leader = 0;
  if (!on_field(bus, scene, leader) || leader != leader_ || !companions_[k].making) {
    if (companions_[k].making) companions_[k] = Companion{};
    return;
  }
  const std::uint32_t area = area_;
  if (!machine.call_guest_first(kMakePerson, {scene, companions_[k].character},
                                [this, k, area](runtime::Machine& m, std::uint32_t actor) { made(m, k, area, actor); }))
    companions_[k].making = false;
}

bool PartyFollow::make(runtime::Machine& machine, std::uint32_t leader, std::uint32_t actor, Companion& companion,
                       int place) {
  runtime::Bus& bus = machine.bus();
  std::uint32_t slot = 0;
  for (std::uint32_t s = kLastPeopleSlot; s >= kFirstPeopleSlot; --s) {
    if (bus.read32(kPeople + 4 * s) == 0) {
      slot = s;
      break;
    }
  }
  if (slot == 0) return false;
  std::uint32_t scene = 0, lead_actor = 0;
  if (!on_field(bus, scene, lead_actor) || lead_actor != leader) return false;
  machine.call_guest(kPlace, {scene, slot, actor, 0xFFFFFFFFu});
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
  companion.slot = slot;
  companion.actor = actor;
  companion.place = at;
  companion.facing = facing;
  companion.animation = -1;
  companion.still_frames = kStandFrames;
  companion.drawn = read8(bus, actor + kDrawnOffset);
  companion.hidden = false;
  companion.making = false;
  play(machine, companion, "STAND");
  return true;
}

void PartyFollow::made(runtime::Machine& machine, std::size_t k, std::uint32_t area, std::uint32_t actor) {
  runtime::Bus& bus = machine.bus();
  Companion& c = companions_[k];
  waited_ = 0;
  if (!in_main_memory(actor)) {
    log::warning("party", "companion " + std::to_string(c.character) + " was not made");
    c = Companion{};
    return;
  }
  if (area != area_ || !c.making) {
    // Another area by now: it is not placed (it goes with that area).
    if (area != area_) {
      log::warning("party", "a companion made for an area left: not placed");
      return;
    }
    // No longer wanted (the party's order changed while it was made, as
    // after a practice battle): a person the game made but nobody placed
    // stands frozen where it was made, so it is placed and hidden, and goes
    // with the area like the others that are no longer wanted.
    Companion unwanted;
    unwanted.character = c.character;
    if (make(machine, leader_, actor, unwanted, static_cast<int>(k))) {
      show(bus, unwanted, false);
      left_.push_back(actor);
    }
    log::info("party", "a companion made but no longer wanted: placed hidden");
    return;
  }
  if (!make(machine, leader_, actor, c, static_cast<int>(k))) {
    log::warning("party", "companion " + std::to_string(c.character) + " made, but there is no free slot: not placed");
    c = Companion{};
    return;
  }
  const auto [free_bytes, largest] = heap_free(bus);
  log::info("party", "companion " + std::to_string(c.character) + " made in slot " + std::to_string(c.slot) +
                         "; the game's heap has " + std::to_string(free_bytes / 1024) + " KB free, the largest block " +
                         std::to_string(largest / 1024) + " KB");
  // The trail behind the leader starts where the companions stand, once the
  // last of them is out.
  if (std::none_of(companions_.begin(), companions_.end(), [](const Companion& o) { return o.making; })) {
    trail_.clear();
    moves_.clear();
    for (std::size_t j = companions_.size(); j-- > 0;)
      if (companions_[j].actor != 0) trail_.push_back(companions_[j].place);
    trail_.push_back(place_of(bus, leader_));
    moves_.resize(trail_.size(), nullptr);
  }
}

std::string PartyFollow::playing(runtime::Bus& bus, std::uint32_t actor) {
  const std::uint32_t list = bus.read32(actor + kAnimationsOffset);
  const std::uint32_t count = bus.read32(actor + kAnimationCountOffset);
  const auto index = static_cast<std::int16_t>(read16(bus, actor + kAnimationPlayerOffset + kPlayingOffset));
  if (!in_main_memory(list) || index < 0 || static_cast<std::uint32_t>(index) >= count || count > 256) return "";
  const std::uint32_t entry = bus.read32(list + 12 * static_cast<std::uint32_t>(index));
  if (!in_main_memory(entry)) return "";
  const std::uint32_t text = bus.read32(entry + 4);
  if (!in_main_memory(text)) return "";
  std::string name;
  for (std::uint32_t k = 0; k < 32; ++k) {
    const std::uint32_t c = read8(bus, text + k);
    if (c == 0) break;
    name += static_cast<char>(c);
  }
  return name;
}

bool RideWatch::update(double step, bool walking) {
  if (step > kMostStep) {
    moved_frames_ = 0;
    return true;
  }
  const bool moved = step > kStillStep;
  if (moved && !walking) {
    if (++moved_frames_ >= kCarriedFrames) riding_ = true;
  } else {
    moved_frames_ = 0;
  }
  if (!riding_) return false;
  if (moved && !walking) {
    still_ = 0;
    return true;
  }
  // Off again: walking, or standing still long enough.
  if ((moved && walking) || (!moved && ++still_ >= kRideEndFrames)) {
    riding_ = false;
    still_ = 0;
    return false;
  }
  return true;
}

bool PartyFollow::play(runtime::Machine& machine, Companion& companion, const char* name) {
  runtime::Bus& bus = machine.bus();
  const std::uint32_t list = bus.read32(companion.actor + kAnimationsOffset);
  const std::uint32_t count = bus.read32(companion.actor + kAnimationCountOffset);
  if (!in_main_memory(list) || count > 256) return false;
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
    // Started before the next field frame, as the game's own call: it may
    // have to read the animation from the cartridge, and wait for that.
    companion.start = playing != static_cast<int>(i) ? static_cast<int>(i) : -1;
    companion.animation = static_cast<int>(i);
    return true;
  }
  return false;
}

bool PartyFollow::present(runtime::Bus& bus, const Companion& c) const {
  return c.actor != 0 && bus.read32(kPeople + 4 * c.slot) == c.actor;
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
    // One of ours, hidden and left in this area: not the game's.
    if (std::find(left_.begin(), left_.end(), other) != left_.end()) continue;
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
  if (without_after_ >= 120) log::info("party", "a field frame came back to its caller again");
  without_after_ = 0;
  // Another scene (a menu, a battle): the companions are kept as they are.
  if (!on_field(bus, scene, leader)) {
    note(off_field_reason(bus));
    return;
  }

  const FieldPoint lead = place_of(bus, leader);
  tracer.run(bus, leader);
  if (battle_ended_.exchange(false) && leader == leader_) {
    // Back from a battle: the field was made again without them.
    log::info("party", "back from a battle: the companions are made again");
    // Some may have been made in the new field already, before this was
    // known (the battle's end is seen a frame or two late): they are
    // hidden and left, not left standing.
    for (Companion& c : companions_) {
      if (present(bus, c)) {
        show(bus, c, false);
        left_.push_back(c.actor);
      }
      c = Companion{};
    }
    taken_.fill(false);
    ask_ = -1;
  }
  if (leader != leader_) {
    // Another area: the companions went with the old one.
    log::info("party", "another leader's person: " + hex(leader) + ", character " +
                           std::to_string(flag_set(bus, kSixthCharacterFlag) ? kSixthCharacter
                                                                             : read16(bus, kState + kCharacterOffset)));
    for (Companion& c : companions_) c = Companion{};
    taken_.fill(false);
    left_.clear();
    trail_.clear();
    moves_.clear();
    ride_.reset();
    leader_ = leader;
    last_leader_ = lead;
    ++area_;
    ask_ = -1;
  }
  // One asked for that never came back (the game started again).
  if (machine.guest_first_waiting() && ++waited_ > kMostWait) {
    log::warning("party", "a companion asked for did not come; asked again");
    machine.forget_guest_first();
    waited_ = 0;
    for (Companion& c : companions_)
      if (c.making) c = Companion{};
  }

  // Switched off, on the ship, the leader climbs (a vine), or it is carried
  // (a gondola, a lift): those made are hidden until they are wanted again;
  // then they come out where the leader is, at the top or the bottom, or
  // where it got off.
  const std::string animation = playing(bus, leader);
  const bool climbing = animation == kClimb;
  const bool ride = ride_.update(trail_length(last_leader_, lead),
                                 walk_animation(animation) || trail_move(animation) != nullptr);
  // Not drawn itself (gone into something the game draws in its place): nor
  // are they.
  const bool unseen = read8(bus, leader + kDrawnOffset) == 0;
  if (count <= 0 || read16(bus, kState + kModeOffset) == kOtherMode || climbing || ride || unseen) {
    note(count <= 0                 ? "switched off"
         : climbing                 ? "hidden while the leader climbs"
         : unseen                   ? "hidden while the leader is not drawn"
         : ride && !ride_.riding()         ? "hidden: the leader was put elsewhere"
         : ride                     ? "hidden while the leader is carried (" + (animation.empty() ? std::string("no animation") : animation) + ")"
                                    : "on the ship");
    for (Companion& c : companions_) {
      if (!present(bus, c)) continue;
      show(bus, c, false);
      c.resting = true;
    }
    trail_.clear();
    moves_.clear();
    lead_move_ = nullptr;
    last_leader_ = lead;
    return;
  }

  note("following");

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

  // A point every kTrailStep; through a move (a jump), one each frame it
  // moved, and one where it starts and ends, for its arc and its animation.
  const char* move = trail_move(animation);
  const double moved = trail_length(lead, last_leader_);
  last_leader_ = lead;
  if (move != lead_move_ && move) log::info("party", std::string("the leader: ") + move);
  if (trail_.empty() || trail_length(lead, trail_.back()) >= kTrailStep || move != lead_move_ ||
      (move && moved > 0)) {
    // As it got there: the move it was in up to here.
    trail_.push_back(lead);
    moves_.push_back(move != lead_move_ && lead_move_ ? lead_move_ : move);
    while (trail_.size() > kMostTrail) {
      trail_.pop_front();
      moves_.pop_front();
    }
  }
  lead_move_ = move;

  for (std::size_t k = 0; k < companions_.size(); ++k) {
    Companion& c = companions_[k];
    if (c.making) {
      if (c.character != wanted[k]) c.making = false;  // Not wanted now: not placed when it comes.
      else continue;
    }
    const bool there = present(bus, c);
    if (c.actor != 0 && c.character == wanted[k] && !there) {
      // The game took its slot in this area (a scene of the story puts its
      // own person there): it is not made again before the next area, as a
      // scene may put more people into the free slots and find it there.
      taken_[c.character & 7] = true;
      log::info("party", "companion " + std::to_string(c.character) + " taken from slot " +
                             std::to_string(c.slot) + " by the game; back in the next area");
    }
    if (c.character != wanted[k] || !there) {
      // Another character now (or none), or gone: one still there is no
      // longer drawn, and goes with the area.
      if (there) {
        show(bus, c, false);
        left_.push_back(c.actor);
      }
      c = Companion{};
      if (wanted[k] == 0xFF || taken_[wanted[k] & 7]) continue;
      c.character = wanted[k];
      // Asked for, one at a time: the game makes it before its next field
      // frame (before), and it is placed then (made).
      if (ask_ < 0 && !machine.guest_first_waiting()) {
        c.making = true;
        ask_ = static_cast<int>(k);
      } else {
        c = Companion{};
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
    if (game_has_it != c.game_had) {
      c.game_had = game_has_it;
      log::info("party", "companion " + std::to_string(c.character) +
                             (game_has_it ? ": the game has the character itself; it stands" : ": free again"));
    }
    if (game_has_it) {
      show(bus, c, false);
      continue;
    }
    std::size_t leg = 0;
    const FieldPoint want =
        point_back(lead, trail_, static_cast<std::int64_t>(kSpacing) * static_cast<std::int64_t>(k + 1), &leg);
    // The leader's move on the leg the companion is on: the newer end's.
    const char* on_move = leg >= trail_.size() ? nullptr : leg + 1 < moves_.size() ? moves_[leg + 1] : lead_move_;
    const std::int32_t dx = want.x - c.place.x, dz = want.z - c.place.z;
    const double step = std::hypot(static_cast<double>(dx), static_cast<double>(dz));
    const std::uint32_t p = c.actor + kPositionOffset;
    bool shown = true;
    if (step > kStillStep) {
      // Turns toward the way it goes, a little each frame.
      const auto turn = static_cast<std::int16_t>(facing_for(dx, dz) - c.facing);
      c.facing = static_cast<std::uint16_t>(c.facing + std::clamp<int>(turn, -kMostTurn, kMostTurn));
    }
    if (on_move && trail_length(want, c.place) > kStillStep) {
      // Where the leader jumped (or slid): the same, through the same arc.
      // One that cannot is not drawn there, rather than walking on air.
      c.still_frames = 0;
      shown = play(machine, c, on_move);
    } else if (step > kStillStep) {
      c.still_frames = 0;
      // Runs above kRunStep a frame, walks again below kWalkStep.
      c.running = c.running ? step > kWalkStep : step > kRunStep;
      play(machine, c, c.running ? "RUN" : "WALK");
    } else if (on_move && in_air(on_move)) {
      // Stopped in the air (the leader stopped right after it landed): not
      // drawn hanging there; out again when the leader goes on.
      shown = false;
    } else if (++c.still_frames >= kStandFrames) {
      c.running = false;
      play(machine, c, "STAND");
    }
    show(bus, c, shown);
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
