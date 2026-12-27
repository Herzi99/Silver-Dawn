#include "game/party_follow.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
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

bool flag_set(runtime::Bus& bus, const PartyFollow::Addresses& at, std::uint32_t flag) {
  return ((read8(bus, at.flags + (flag >> 3)) >> (flag & 7)) & 1) != 0;
}

// The release that runs, from the header's copy in main memory.
const PartyFollow::Addresses* addresses_on(runtime::Bus& bus) {
  return PartyFollow::addresses(release_of(bus.read32(kGameCodeAddress), bus.read32(kVersionWord)));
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
std::pair<std::uint32_t, std::uint32_t> heap_free(runtime::Bus& bus, const PartyFollow::Addresses& at) {
  const std::uint32_t heap = bus.read32(at.heap_pointer);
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

std::array<std::uint32_t, PartyFollow::kMostCompanions> following(const std::array<std::uint8_t, 4>& order,
                                                                  std::uint32_t leader, int count,
                                                                  const std::array<bool, 8>& downed) {
  std::array<std::uint32_t, PartyFollow::kMostCompanions> wanted;
  wanted.fill(0xFF);
  std::size_t n = 0;
  const auto most = static_cast<std::size_t>(std::clamp(count, 0, PartyFollow::kMostCompanions));
  for (const std::uint8_t character : order) {
    if (n >= most || character == 0xFF) break;
    if (character >= 8 || character == leader || downed[character]) continue;
    wanted[n++] = character;
  }
  return wanted;
}

std::uint32_t companion_slot(const std::array<std::uint32_t, PartyFollow::kLastOtherSlot + 1>& slots,
                             const std::array<bool, PartyFollow::kLastOtherSlot + 1>& companions) {
  // The last free one, above the last one the game has.
  for (std::uint32_t s = PartyFollow::kLastOtherSlot; s >= PartyFollow::kFirstOtherSlot; --s) {
    if (slots[s] == 0) return s;
    if (!companions[s]) return 0;
  }
  return 0;
}

bool walk_animation(const std::string& name) {
  return std::any_of(PartyFollow::kWalks.begin(), PartyFollow::kWalks.end(),
                     [&name](const char* walk) { return name == walk; });
}

bool ride_animation(const std::string& name) {
  return std::any_of(PartyFollow::kRides.begin(), PartyFollow::kRides.end(),
                     [&name](const char* ride) { return name == ride; });
}

bool climb_animation(const std::string& name) {
  return std::any_of(PartyFollow::kClimbs.begin(), PartyFollow::kClimbs.end(),
                     [&name](const char* climb) { return name == climb; });
}

bool steep(const FieldPoint& a, const FieldPoint& b) {
  const double up = std::abs(static_cast<double>(a.y) - b.y);
  return up > PartyFollow::kTrailStep && up > 2 * distance(a, b);
}

std::uint32_t PartyFollow::field_scene(runtime::Bus& bus) const {
  const std::uint32_t scene = bus.read32(at_->scene_pointer);
  if (in_main_memory(scene) && at_->is_field_table(bus.read32(scene))) {
    field_ = scene;
    return scene;
  }
  // After a menu (the game's, or a message: searching a barrel), the scene
  // pointer still points to it, while the field goes on: the field's own,
  // as long as it is there.
  if (in_main_memory(field_) && at_->is_field_table(bus.read32(field_))) return field_;
  field_ = 0;
  return 0;
}

bool PartyFollow::field_in_front(runtime::Bus& bus) const {
  const std::uint32_t scene = bus.read32(at_->scene_pointer);
  return in_main_memory(scene) && at_->is_field_table(bus.read32(scene));
}

bool PartyFollow::on_field(runtime::Bus& bus, std::uint32_t& scene, std::uint32_t& leader) const {
  if (at_ == nullptr) return false;
  // The hooked address holds the field's function only while the field's
  // overlay is in memory.
  if (bus.read32(at_->hook & ~1u) != kHookCode) return false;
  scene = field_scene(bus);
  if (scene == 0) return false;
  const std::uint32_t number =
      flag_set(bus, *at_, kSixthCharacterFlag) ? kSixthCharacter : read16(bus, at_->state + kCharacterOffset);
  if (number >= 8) return false;
  leader = bus.read32(at_->characters + 4 * number);
  return in_main_memory(leader);
}

const char* PartyFollow::off_field_reason(runtime::Bus& bus) const {
  if (at_ == nullptr) return "not the European or the American game";
  if (bus.read32(at_->hook & ~1u) != kHookCode) return "the field's code is not in memory";
  const std::uint32_t scene = bus.read32(at_->scene_pointer);
  if (field_scene(bus) == 0) {
    static std::string text;
    text = "another scene than the field (" + hex(scene) + ", " + hex(in_main_memory(scene) ? bus.read32(scene) : 0) + ")";
    return text.c_str();
  }
  const std::uint32_t number =
      flag_set(bus, *at_, kSixthCharacterFlag) ? kSixthCharacter : read16(bus, at_->state + kCharacterOffset);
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
  at_ = addresses_on(bus);
  if (at_ == nullptr) return;
  // A field frame that does not come back to its caller leaves the
  // companions standing: logged, to find out when.
  if (++without_after_ == 120) log::info("party", "120 field frames begun without coming back to their caller");
  // Calls into the game only on the field, in front, with the same leader,
  // and not while a battle begins (the game takes the field down for it):
  // those asked for are dropped then.
  {
    std::uint32_t scene = 0, leader = 0;
    if (!on_field(bus, scene, leader) || leader != leader_ || !field_in_front(bus) || battle_.load()) {
      shows_.clear();
      for (Companion& c : companions_) c.start = -1;
      if (ask_ >= 0 && companions_[static_cast<std::size_t>(ask_)].making)
        companions_[static_cast<std::size_t>(ask_)] = Companion{};
      ask_ = -1;
      return;
    }
  }
  // The companions shown or hidden in after, as the game's own calls:
  // showing a person may have to wait for its model (another thread runs
  // meanwhile), which a call from the program cannot.
  for (auto it = shows_.begin(); it != shows_.end();) {
    const std::uint32_t actor = it->first;
    const bool shown = it->second;
    bool in_slot = false;
    for (std::uint32_t s = kFirstPeopleSlot; s <= kLastOtherSlot && !in_slot; ++s)
      in_slot = bus.read32(slot_address(s)) == actor;
    // Still one of the companions', of the kind it was made (not deleted
    // and its memory another's).
    const bool same = std::any_of(companions_.begin(), companions_.end(), [&](const Companion& c) {
      return c.actor == actor && c.kind != 0 && bus.read32(actor) == c.kind;
    }) || (std::find(left_.begin(), left_.end(), actor) != left_.end());
    if (!in_slot || !same || (read8(bus, actor + kShownOffset) != 0) == shown) {
      it = shows_.erase(it);
      continue;
    }
    if (!machine.call_guest_first(shown ? at_->show_person : at_->hide_person, {actor}, nullptr)) break;
    it = shows_.erase(it);
  }
  // The animations chosen in after, started as the game's own calls.
  for (Companion& c : companions_) {
    if (c.start < 0) continue;
    const int start = c.start;
    c.start = -1;
    if (c.making || !present(bus, c) || bus.read32(c.actor) != c.kind) continue;
    const std::uint32_t player = c.actor + kAnimationPlayerOffset;
    if (!machine.call_guest_first(at_->play_animation, {player, static_cast<std::uint32_t>(start), 1, 1}, nullptr))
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
  if (!machine.call_guest_first(at_->make_person, {scene, companions_[k].character},
                                [this, k, area](runtime::Machine& m, std::uint32_t actor) { made(m, k, area, actor); }))
    companions_[k].making = false;
}

bool PartyFollow::make(runtime::Machine& machine, std::uint32_t leader, std::uint32_t actor, Companion& companion,
                       int place) {
  runtime::Bus& bus = machine.bus();
  const std::uint32_t slot = free_slot(bus);
  if (slot == 0) return false;
  std::uint32_t scene = 0, lead_actor = 0;
  if (!on_field(bus, scene, lead_actor) || lead_actor != leader) return false;
  machine.call_guest(at_->place, {scene, slot, actor, 0xFFFFFFFFu});
  // Where the leader is, facing its way: behind it there may be no ground
  // (a door in a wall, the edge of a cliff). It comes out of the leader
  // once the leader walks, along its way.
  (void)place;
  const FieldPoint at = place_of(bus, leader);
  const std::uint16_t facing = static_cast<std::uint16_t>(read16(bus, leader + kFacingOffset));
  const auto u = [](std::int32_t v) { return static_cast<std::uint32_t>(v); };
  machine.call_guest(at_->set_position, {actor + kPositionOffset, u(at.x), u(at.y), u(at.z)});
  machine.call_guest(at_->set_facing, {actor + kPositionOffset, facing});
  bus.write32(actor + kFacingOffset, facing | (static_cast<std::uint32_t>(facing) << 16));
  machine.call_guest(at_->set_motion_flags, {actor + kPositionOffset, 4});
  machine.call_guest(at_->set_home, {actor, u(at.x), u(at.y), u(at.z)});
  write8(bus, actor + 0x33, 1);
  write8(bus, actor + 0x34, 1);
  // Not in the way: the leader walks through, and nothing to talk to.
  write8(bus, actor + kPassOffset, 1);
  machine.call_guest(at_->set_behaviour, {actor, 0});
  companion.slot = slot;
  companion.actor = actor;
  companion.kind = bus.read32(actor);
  companion.place = at;
  companion.facing = facing;
  companion.animation = -1;
  companion.still_frames = kStandFrames;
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
    log::warning("party", "companion " + std::to_string(c.character) + " made, but there is no room: not placed");
    c = Companion{};
    return;
  }
  const auto [free_bytes, largest] = heap_free(bus, *at_);
  log::info("party", "companion " + std::to_string(c.character) + " made in slot " + std::to_string(c.slot) +
                         "; the game's heap has " + std::to_string(free_bytes / 1024) + " KB free, the largest block " +
                         std::to_string(largest / 1024) + " KB");
  // The trail behind the leader starts where it stands (and the companions
  // with it), once the last of them is out.
  if (std::none_of(companions_.begin(), companions_.end(), [](const Companion& o) { return o.making; })) {
    trail_.clear();
    moves_.clear();
    trail_.push_back(place_of(bus, leader_));
    moves_.push_back(nullptr);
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

bool RideWatch::update(double along, double up, bool walking, bool held, bool move, bool air) {
  // A jump through the air soon after the one before: a chain of them (from
  // one cloud or platform to the next). Away as while climbing, until the
  // leader has walked on the ground (or stood) long enough.
  if (air && !in_air_ && since_air_ < kChainFrames) {
    riding_ = held_ = chained_ = true;
    moved_frames_ = walked_frames_ = still_ = 0;
  }
  if (air) since_air_ = 0;
  else if (since_air_ < kChainFrames) ++since_air_;
  in_air_ = air;
  if (std::max(along, up) > kMostStep) {
    moved_frames_ = 0;
    return true;
  }
  const bool moved = std::max(along, up) > kStillStep;
  if (held) {
    // Climbing, or in something it rides: away at once, and until it has
    // walked off.
    riding_ = held_ = true;
    chained_ = false;
    moved_frames_ = walked_frames_ = still_ = 0;
    return true;
  }
  if (move && chained_) {
    // A jump of the chain (or its landing): not walked on the ground.
    walked_frames_ = still_ = 0;
    return true;
  }
  if (move) {
    // A jump (or a slide) is the leader's own: no ride, and the end of one
    // it was only thought to be carried in (moved into place for the jump,
    // standing).
    since_move_ = 0;
    moved_frames_ = 0;
    if (riding_ && !held_) riding_ = false;
  } else if (since_move_ < kAfterMoveFrames) {
    ++since_move_;
  }
  if (moved && !walking && since_move_ >= kAfterMoveFrames) {
    if (++moved_frames_ >= kCarriedFrames) riding_ = true;
  } else {
    moved_frames_ = 0;
  }
  if (!riding_) {
    held_ = chained_ = false;
    walked_frames_ = still_ = 0;
    return false;
  }
  // Off again: walked on the ground (along more than up) for a while, or
  // stood still long enough.
  if (moved && walking && along > kStillStep && up <= along) {
    still_ = 0;
    if (++walked_frames_ >= kWalkedFrames) riding_ = false;
  } else if (!moved) {
    walked_frames_ = 0;
    if (++still_ >= kRideEndFrames) riding_ = false;
  } else {
    walked_frames_ = still_ = 0;
  }
  if (riding_) return true;
  held_ = chained_ = false;
  walked_frames_ = still_ = 0;
  return false;
}

const char* no_follow_reason(std::string_view folder) {
  for (const PartyFollow::NoFollow& place : PartyFollow::kNoFollow) {
    const std::string_view code(place.folder);
    if (folder.substr(0, code.size()) == code && (folder.size() == code.size() || folder[code.size()] == '_'))
      return place.reason;
  }
  return nullptr;
}

void PartyFollow::set_area_folders(const std::vector<std::string>& folders) {
  std::vector<const char*> reasons(folders.size(), nullptr);
  for (std::size_t a = 0; a < folders.size(); ++a) reasons[a] = no_follow_reason(folders[a]);
  const std::lock_guard<std::mutex> lock(areas_mutex_);
  no_follow_ = std::move(reasons);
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

std::uint32_t PartyFollow::slot_address(std::uint32_t slot) const {
  return (slot < kFirstPeopleSlot ? at_->characters : slot < kFirstOtherSlot ? at_->people : at_->others) + 4 * slot;
}

std::array<std::uint32_t, PartyFollow::kLastOtherSlot + 1> PartyFollow::slots(runtime::Bus& bus) const {
  std::array<std::uint32_t, kLastOtherSlot + 1> all{};
  for (std::uint32_t s = 0; s <= kLastOtherSlot; ++s) all[s] = bus.read32(slot_address(s));
  return all;
}

bool PartyFollow::ours(std::uint32_t actor) const {
  return actor != 0 && (std::any_of(companions_.begin(), companions_.end(),
                                    [actor](const Companion& c) { return c.actor == actor; }) ||
                        std::find(left_.begin(), left_.end(), actor) != left_.end());
}

std::uint32_t PartyFollow::free_slot(runtime::Bus& bus) const {
  const std::array<std::uint32_t, kLastOtherSlot + 1> all = slots(bus);
  std::array<bool, kLastOtherSlot + 1> companions{};
  for (std::uint32_t s = 0; s <= kLastOtherSlot; ++s) companions[s] = ours(all[s]);
  return companion_slot(all, companions);
}

bool PartyFollow::present(runtime::Bus& bus, const Companion& c) const {
  return c.actor != 0 && bus.read32(slot_address(c.slot)) == c.actor;
}

bool PartyFollow::game_has(runtime::Bus& bus, const Companion& c) const {
  if (bus.read32(at_->characters + 4 * c.character) != 0) return true;
  // A person of the same kind as the companion (its first word, the class),
  // with the same character, that is not one of the companions.
  const std::uint32_t kind = bus.read32(c.actor);
  for (std::uint32_t s = kFirstPeopleSlot; s <= kLastPeopleSlot; ++s) {
    const std::uint32_t other = bus.read32(at_->people + 4 * s);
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
  // As the game itself shows and hides a person (a scene's), whenever it is
  // not as wanted: the game may have shown it again meanwhile. Before the
  // next field frame, as the game's own call (in before).
  c.hidden = !shown;
  auto it = std::find_if(shows_.begin(), shows_.end(), [&c](const auto& s) { return s.first == c.actor; });
  if ((read8(bus, c.actor + kShownOffset) != 0) == shown) {
    if (it != shows_.end()) shows_.erase(it);
    return;
  }
  if (it != shows_.end()) it->second = shown;
  else shows_.emplace_back(c.actor, shown);
}

void PartyFollow::after(runtime::Machine& machine) {
  const int count = count_.load();
  runtime::Bus& bus = machine.bus();
  at_ = addresses_on(bus);
  std::uint32_t scene = 0, leader = 0;
  if (without_after_ >= 120) log::info("party", "a field frame came back to its caller again");
  without_after_ = 0;
  // Another scene (a menu, a battle): the companions are kept as they are.
  if (!on_field(bus, scene, leader)) {
    note(off_field_reason(bus));
    return;
  }
  // A battle begins (its music has begun): the game takes the field down,
  // so nothing more is asked of it until the battle is over.
  if (battle_.load()) {
    note("kept as they are while a battle begins");
    return;
  }

  // The game's people (not the companions): while they change, the game is
  // still putting them in (two a frame), and a companion made meanwhile
  // could take the slot one of them is to have.
  {
    std::array<std::uint32_t, kLastOtherSlot + 1> people = slots(bus);
    for (std::uint32_t& a : people)
      if (ours(a)) a = 0;
    if (people != people_) {
      people_ = people;
      settled_ = 0;
    } else if (settled_ < kSettleFrames) {
      ++settled_;
    }
  }

  const FieldPoint lead = place_of(bus, leader);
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
    ask_ = -1;
  }
  if (leader != leader_) {
    // Another area: the companions went with the old one.
    const std::uint32_t area = read16(bus, at_->state + kAreaOffset);
    log::info("party", "another leader's person: " + hex(leader) + ", character " +
                           std::to_string(flag_set(bus, *at_, kSixthCharacterFlag) ? kSixthCharacter
                                                                             : read16(bus, at_->state + kCharacterOffset)) +
                           ", area " + std::to_string(area));
    for (Companion& c : companions_) c = Companion{};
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
  const bool climbing = climb_animation(animation) || read16(bus, at_->state + kModeOffset) == kClimbMode;
  const bool was_riding = ride_.riding();
  const bool ride = ride_.update(distance(last_leader_, lead), std::abs(static_cast<double>(lead.y) - last_leader_.y),
                                 walk_animation(animation) || trail_move(animation) != nullptr,
                                 climbing || ride_animation(animation), trail_move(animation) != nullptr,
                                 in_air(trail_move(animation)));
  if (ride_.riding() && !was_riding)
    log::info("party", ride_.chained() ? "the leader jumps again right after a jump: a chain of jumps"
                                       : "the leader rides or is carried (" +
                                             (animation.empty() ? "no animation" : animation) + ")");
  // A place where they are not shown at all (kNoFollow).
  const std::uint32_t area = read16(bus, at_->state + kAreaOffset);
  const char* no_follow = nullptr;
  {
    const std::lock_guard<std::mutex> lock(areas_mutex_);
    if (area < no_follow_.size()) no_follow = no_follow_[area];
  }
  // Not drawn itself (gone into something the game draws in its place): nor
  // are they.
  const bool unseen = read8(bus, leader + kDrawnOffset) == 0 || read8(bus, leader + kShownOffset) == 0;
  if (count <= 0 || read16(bus, at_->state + kModeOffset) == kOtherMode || climbing || ride || unseen ||
      no_follow) {
    std::string why = "on the ship";
    if (count <= 0) why = "switched off";
    else if (no_follow) why = std::string("hidden here (not shown in this place: ") + no_follow + ")";
    else if (climbing) why = "hidden while the leader climbs";
    else if (unseen) why = "hidden while the leader is not drawn";
    else if (ride && !ride_.riding()) why = "hidden: the leader was put elsewhere";
    else if (ride_.chained()) why = "hidden while the leader jumps from place to place, until it walks on";
    else if (ride) why = "hidden while the leader rides, until it walks on";
    note(why);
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
  const bool in_front = field_in_front(bus);

  // Who walks behind: the front row without the leader, and without those
  // downed (HP 0) until they are revived.
  const std::uint32_t leader_character =
      flag_set(bus, *at_, kSixthCharacterFlag) ? kSixthCharacter : read16(bus, at_->state + kCharacterOffset);
  std::array<std::uint8_t, 4> order{};
  std::array<bool, 8> down{};
  for (std::uint32_t i = 0; i < 4; ++i) order[i] = static_cast<std::uint8_t>(read8(bus, at_->party_order + i));
  for (std::uint32_t c = 0; c < 8; ++c)
    down[c] = read16(bus, at_->state + kCharacterRecords + kCharacterRecordSize * c + kHpOffset) == 0;
  const std::array<std::uint32_t, kMostCompanions> wanted = following(order, leader_character, count, down);
  for (const std::uint8_t character : order) {
    if (character >= 8 || character == leader_character) continue;
    if (down[character] != downed_[character])
      log::info("party", "companion " + std::to_string(character) +
                             (down[character] ? ": downed, left out" : ": revived, follows again"));
    downed_[character] = down[character];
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

  // One already out that is wanted at another place in the row (one before
  // it was downed, or is back): it moves up or back there, not made anew.
  for (std::size_t k = 0; k < companions_.size(); ++k) {
    if (wanted[k] == 0xFF || companions_[k].character == wanted[k] || companions_[k].making) continue;
    for (std::size_t j = 0; j < companions_.size(); ++j)
      if (j != k && companions_[j].character == wanted[k] && !companions_[j].making && companions_[j].actor != 0) {
        std::swap(companions_[j], companions_[k]);
        break;
      }
  }
  FieldPoint before = lead;  // Where the one before stands.
  for (std::size_t k = 0; k < companions_.size(); ++k) {
    Companion& c = companions_[k];
    if (c.making) {
      if (c.character != wanted[k]) c.making = false;  // Not wanted now: not placed when it comes.
      else continue;
    }
    const bool there = present(bus, c);
    if (c.actor != 0 && c.character == wanted[k] && !there)
      // The game put a person of its own into its slot (and deleted it): it
      // is made again once the game's people are in.
      log::info("party", "companion " + std::to_string(c.character) + " taken from slot " +
                             std::to_string(c.slot) + " by the game; made again after its people");
    if (c.character != wanted[k] || !there) {
      // Another character now (or none), or gone: one still there is no
      // longer drawn, and goes with the area.
      if (there) {
        show(bus, c, false);
        left_.push_back(c.actor);
      }
      c = Companion{};
      if (wanted[k] == 0xFF) continue;
      c.character = wanted[k];
      // Asked for, one at a time: the game makes it before its next field
      // frame (before), and it is placed then (made). Only while the field
      // itself is the scene: not under another one (the file chosen at the
      // start, whose party is read in while the title's field is still
      // there, behind the loading screen); once the game's people are in,
      // and while there is room for it (companion_slot).
      if (ask_ < 0 && !machine.guest_first_waiting() && in_front && settled_ >= kSettleFrames &&
          free_slot(bus) != 0) {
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
      c.after_scene = true;
      continue;
    }
    // Free again after a scene: out once the game's people have stayed the
    // same for a while (the scene may end in a battle, or in another area,
    // and the game take the field down meanwhile).
    if (c.after_scene) {
      if (settled_ < kSettleFrames) {
        show(bus, c, false);
        continue;
      }
      c.after_scene = false;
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
      if (on_move != c.move)
        log::info("party", "companion " + std::to_string(c.character) + ": " + on_move +
                               (shown ? " where the leader did it" : ", which it has not: hidden there"));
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
    // Up or down a wall (the leader was moved there, not in a move the
    // companion can copy): not drawn there, rather than hang on it.
    if (!on_move && leg < trail_.size() && steep(trail_[leg], leg + 1 < trail_.size() ? trail_[leg + 1] : lead))
      shown = false;
    // In the one before it (the trail is short: the leader has only come
    // out of a door, or stands with a wall behind it): not drawn inside it,
    // nor anywhere off the leader's own way; out once there is room.
    if (!on_move && leg >= trail_.size() && distance(want, before) < kSpacing / 2.0 &&
        std::abs(static_cast<double>(want.y) - before.y) < kSpacing)
      shown = false;
    before = want;
    c.move = on_move && trail_length(want, c.place) > kStillStep ? on_move : nullptr;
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
