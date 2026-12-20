// The party walking behind the leader on the field of Golden Sun: Dark
// Dawn, as in the earlier games. Silver Dawn only: the DS has neither the
// time nor the memory for it, so a mod asks for it and the program does it.
//
// How it is done. The field's per-frame function (kHookAddress, slot 4 of
// the field's virtual table kFieldControlTable) moves every character; the
// program runs right after it returns (Machine::CallHook), before the frame
// is drawn. There:
// - the companions are the front row of the party order (kPartyOrder, the
//   first four, 0xff ends) without the leader, up to `count` of them;
// - a companion that is not there is made the way the game puts people into
//   an area (kMakePerson), but into a free townspeople slot (8 to 31,
//   kPeople; kPlace) rather than its party slot, since the game takes the
//   character in a party slot for the player; it is put behind the leader,
//   standing, facing the leader's way; while the game has the character
//   itself (a scene of the story puts it into its party slot), the companion
//   is not drawn;
// - the leader's place is kept as a trail (a point every kTrailStep); each
//   companion stands on the trail kSpacing further back than the one before,
//   turns toward the way it goes, and walks (WALK, RUN when it goes fast)
//   while it moves and stands (STAND) once it has stopped for kStandFrames.
//   Its place is written as both the place now and the one before, as the
//   game would otherwise draw it partly back toward the one before; it is
//   not in the leader's way (kPassOffset), so the leader walks through.
// The game makes the area's people afresh when an area loads, and the
// companions with them: a slot that no longer holds the companion put there
// means it is gone, and it is made again in the next area. (Within an area,
// the game takes a companion's slot only for a person of a scene of the
// story; it is not made again there, since the scene may put more people
// into the free slots, and would find a companion there.) On the world map too; on the ship
// (and while switched off) they are hidden, and come out at the leader's
// place when it goes ashore.
//
// The addresses are those of the European release (BO5P, version 0); with
// any other, nothing is done.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <deque>
#include <vector>

#include "runtime/machine.h"

namespace bd::game {

// A place on the field, in 1/4096ths of a unit.
struct FieldPoint {
  std::int32_t x = 0, y = 0, z = 0;
};

// The game's facing (65536 a turn) for a step of `dx`, `dz` (0: toward +z).
std::uint16_t facing_for(std::int32_t dx, std::int32_t dz);

// The point `distance` back along `trail` (newest last) from `from`, or the
// oldest point if the trail is shorter.
FieldPoint point_back(const FieldPoint& from, const std::deque<FieldPoint>& trail, std::int64_t distance);

class PartyFollow : public runtime::Machine::CallHook {
 public:
  static constexpr std::uint32_t kHookAddress = 0x02149D2D;  // Thumb.
  static constexpr std::uint32_t kHookCode = 0x1C05B5F8;       // Its first two instructions.

  static constexpr std::uint32_t kGameCodeAddress = 0x027FFE0C, kGameCode = 0x50354F42;  // "BO5P".
  static constexpr std::uint32_t kVersionWord = 0x027FFE1C;

  static constexpr std::uint32_t kScenePointer = 0x020792FC, kFieldControlTable = 0x021DCFAC;
  // After the game's own menu has been open, the field's control object has
  // another virtual table (seen on the world map: for hundreds of frames,
  // walking as usual): both are the field.
  static constexpr std::uint32_t kFieldControlTableAfterMenu = 0x021E0E3C;
  static constexpr bool is_field_table(std::uint32_t table) {
    return table == kFieldControlTable || table == kFieldControlTableAfterMenu;
  }
  static constexpr std::uint32_t kState = 0x0207B204, kModeOffset = 0x2C42, kCharacterOffset = 0x2BEC;
  static constexpr std::uint32_t kOtherMode = 4;  // On the ship.
  static constexpr std::uint32_t kPartyOrder = 0x0207DDF2;
  static constexpr std::uint32_t kFlags = 0x0207BD0C, kSixthCharacterFlag = 47, kSixthCharacter = 5;
  static constexpr std::uint32_t kCharacters = 0x021ED664;  // Party slots 0 to 7.
  static constexpr std::uint32_t kPeople = 0x021ED6F8;      // Indexed by slot, 8 to 31.
  static constexpr std::uint32_t kFirstPeopleSlot = 8, kLastPeopleSlot = 31;

  // The game's functions.
  static constexpr std::uint32_t kMakePerson = 0x0214658C;    // (scene, character) -> actor
  static constexpr std::uint32_t kPlace = 0x021468FC;         // (scene, slot, actor, kind)
  static constexpr std::uint32_t kSetPosition = 0x021114E8;   // (actor + 0x5c, x, y, z)
  static constexpr std::uint32_t kSetFacing = 0x021117DC;     // (actor + 0x5c, facing)
  static constexpr std::uint32_t kSetMotionFlags = 0x02111844;  // (actor + 0x5c, flags)
  static constexpr std::uint32_t kSetHome = 0x0211D7D8;       // (actor, x, y, z)
  static constexpr std::uint32_t kSetBehaviour = 0x0211D6A0;  // (actor, kind)
  static constexpr std::uint32_t kPlayAnimation = 0x0210F600;  // (actor + 0x164, index, 1, 1)

  // In an actor.
  static constexpr std::uint32_t kPositionOffset = 0x5C, kFacingOffset = 0x110;
  static constexpr std::uint32_t kAnimationPlayerOffset = 0x164;
  static constexpr std::uint32_t kDrawnOffset = 0x220;  // Drawn while set.
  static constexpr std::uint32_t kPassOffset = 0x2F;    // Set: not in the way, not talked to.
  static constexpr std::uint32_t kCharacterNumberOffset = 0x158;  // As made by kMakePerson.
  // The game's heap that kMakePerson takes people from (it makes none with
  // less than 0x22000 bytes free): its free blocks are a list (0x0203B308).
  static constexpr std::uint32_t kHeapPointer = 0x02079278, kFreeListOffset = 0x24;
  static constexpr std::uint32_t kBlockSizeOffset = 0x4, kBlockNextOffset = 0xC;
  static constexpr std::uint32_t kAnimationsOffset = 0x1E8, kAnimationCountOffset = 0x1F8;
  // While not 0, the game picks the animation itself each frame from how the
  // person moves (STAND for one whose place now and before are the same). The
  // game's own "play this animation" sets it to 0 first.
  static constexpr std::uint32_t kAutoAnimationOffset = 0x28;
  // In the animation player: the index playing (16 bits, signed).
  static constexpr std::uint32_t kPlayingOffset = 0xA0;
  static constexpr const char* kClimb = "TSUTA";  // The animation of climbing a vine.

  static constexpr std::int32_t kTrailStep = 0x600;   // 0.375 units.
  static constexpr std::int32_t kSpacing = 0x1800;    // 1.5 units.
  // A frame's move: up to kStillStep is standing; a walk turns into a run
  // above kRunStep, and back below kWalkStep.
  static constexpr std::int32_t kStillStep = 16, kRunStep = 0x300, kWalkStep = 0x280;
  static constexpr int kMostTurn = 0x1800;  // A frame's turn, of 65536.
  static constexpr int kStandFrames = 3;
  static constexpr int kMostCompanions = 3;
  // Field frames to wait for a companion asked for before asking again.
  static constexpr int kMostWait = 600;

  // Up to how many walk behind the leader, 0 for none. Any thread.
  void set_count(int count) { count_.store(count); }

  // A battle ended: the game makes the field again around the same leader,
  // without the companions, which are made again then (not taken for the
  // rest of the area, as a scene of the story takes them). Any thread.
  void battle_ended() { battle_ended_.store(true); }

  void before(runtime::Machine& machine) override;
  void after(runtime::Machine& machine) override;

 private:
  struct Companion {
    std::uint32_t character = 0xFF;
    std::uint32_t slot = 0, actor = 0;
    FieldPoint place;
    int animation = -1;   // Index playing, as set here.
    std::uint16_t facing = 0;
    bool running = false;
    int still_frames = 0;
    std::uint32_t drawn = 1;  // Its draw byte as made.
    bool hidden = false;   // Not drawn (show).
    bool resting = false;  // Hidden while switched off or on the ship.
    bool making = false;   // Asked for: the game makes it before its next field frame.
    int start = -1;        // An animation to start, before the next field frame.
    bool game_had = false; // The game had the character last frame (game_has).
  };
  bool present(runtime::Bus& bus, const Companion& c) const;
  // Draws it or not.
  static void show(runtime::Bus& bus, Companion& c, bool shown);

  bool on_field(runtime::Bus& bus, std::uint32_t& scene, std::uint32_t& leader) const;
  // The field's control (the scene the people are in), or 0 when the field
  // is not there.
  std::uint32_t field_scene(runtime::Bus& bus) const;
  // Why on_field is false, for the log.
  const char* off_field_reason(runtime::Bus& bus) const;
  // Logs what the companions do when it changes (following, or why not).
  void note(const std::string& doing);
  // Whether the game has a person of its own for the companion's character
  // (in a scene of the story): in a party slot, or among the people.
  bool game_has(runtime::Bus& bus, const Companion& c) const;
  // Puts the person the game made (`actor`) into a free slot behind the
  // leader as companion `place`; false when there is no free slot.
  bool make(runtime::Machine& machine, std::uint32_t leader, std::uint32_t actor, Companion& companion, int place);
  // The game made companion `k`'s person (call_guest_first in before).
  void made(runtime::Machine& machine, std::size_t k, std::uint32_t area, std::uint32_t actor);
  void play(runtime::Machine& machine, Companion& companion, const char* name);
  // Whether `actor` plays the animation `name` now.
  static bool playing(runtime::Bus& bus, std::uint32_t actor, const char* name);

  std::atomic<int> count_{0};
  std::array<Companion, kMostCompanions> companions_{};
  // By character: the game took the companion's slot in this area.
  std::array<bool, 8> taken_{};
  // Companions hidden and left behind in this area (no longer wanted): they
  // are not taken for persons of the game's own.
  std::vector<std::uint32_t> left_;
  std::atomic<bool> battle_ended_{false};
  std::deque<FieldPoint> trail_;  // Oldest first.
  std::uint32_t leader_ = 0;      // The leader's actor the trail is of.
  std::uint32_t area_ = 0;        // Counts the areas: one made for an earlier one is not placed.
  int ask_ = -1;                  // The companion to ask the game to make in before, or -1.
  int waited_ = 0;                // Field frames the asked-for one has been waited for.
  std::string doing_;             // What note last logged.
  mutable std::uint32_t field_ = 0;  // The field's control, as last seen at the scene pointer.
  int without_after_ = 0;         // Field frames begun (before) without coming back (after).
  FieldPoint last_leader_;
};

}  // namespace bd::game
