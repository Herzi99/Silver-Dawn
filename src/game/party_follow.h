// The party walking behind the leader on the field of Golden Sun: Dark
// Dawn, as in the earlier games. Silver Dawn only: the DS has neither the
// time nor the memory for it, so a mod asks for it and the program does it.
//
// How it is done. The field's per-frame function (Addresses::hook, slot 4 of
// the field's virtual table, field_tables) moves every character; the
// program runs right after it returns (Machine::CallHook), before the frame
// is drawn. There:
// - the companions are the front row of the party order (kPartyOrder, the
//   first four, 0xff ends) without the leader and those downed (HP 0: they
//   follow again once revived), up to `count` of them, closed up (one out
//   already moves up into the place of one downed);
// - a companion that is not there is made the way the game puts people into
//   an area (Addresses::make_person), but not into its party slot, since the game takes
//   the character in a party slot for the player, nor into a townspeople
//   slot (8 to 31, kPeople): the game numbers its people by those slots.
//   Its people routine (kPeopleRoutine: the area's people, and those a
//   scene of the story brings in with script command 0x3B) puts them one
//   after another from the slot after the last one taken, and stops once
//   that is past slot 31; and a scene's script names a person by its slot
//   (8 to 31: the 0x0A of a command is the person in slot 10). A companion
//   among them would move a scene's people to other slots (and the scene
//   would show, move and hide the companion, or nobody, in place of its
//   own: they stayed away), and one at the end would leave none for them.
//   So it goes into one of the slots after them (32 to 39, kOthers), which
//   the people routine gives the rows of characters 0x1000 and 0x1001 (its
//   own things: one is at slot 32 in the areas seen), from 32 on: from
//   the last one down, above those the game has (companion_slot). Scripts
//   hardly name the last ones, and of the game's 193 scenes with command
//   0x3B one has a row of 0x1000. The game draws them, and deletes them with
//   an area's people, as the others. None
//   is made while the game is still putting its people in (the slots have
//   not stayed the same for kSettleFrames: the routine makes two a frame);
//   one the game put its own person over (it deletes the one there) is
//   made again once its people are in. It is put behind the leader,
//   standing, facing the leader's way; while the game has the character
//   itself (a scene of the story puts it into its party slot), the companion
//   is not drawn; it is made only while the field is the scene itself (the
//   scene pointer's), not while it is still there under another one: when a
//   file is chosen at the start, its party is read in while the title's
//   field is still behind the loading screen;
// - the leader's place is kept as a trail (a point every kTrailStep); each
//   companion stands on the trail kSpacing further back than the one before,
//   turns toward the way it goes, and walks (WALK, RUN when it goes fast)
//   while it moves and stands (STAND) once it has stopped for kStandFrames.
//   Its place is written as both the place now and the one before, as the
//   game would otherwise draw it partly back toward the one before; it is
//   not in the leader's way (kPassOffset), so the leader walks through.
// - the leader's moves through the air or on the slide (JUMP, LAND, FALL,
//   DROP, ...: kMoves) are kept on the trail with the place: a companion
//   plays the same animation where the leader played it, and goes through
//   the same arc (the trail holds a point each frame of such a move, and a
//   leg's length counts its height when that is more than the way along, so
//   that a drop straight down is gone through, not skipped); one that has
//   not that animation, or stops in the air (the leader stopped right after
//   it landed: kAirMoves), is not drawn there rather than walk on air;
// - the leader climbs (kClimbs: a vine, a tree; or the game's control is
//   that of climbing, kClimbMode: a ladder), or rides something (kRides:
//   sits in a gondola across a gorge, a cart), or is carried (a lift: it
//   moves, but not in an animation of its own moving, kWalks or kMoves, for
//   RideWatch::kCarriedFrames, and not about a jump: the game moves it into
//   place for one, standing; a jump ends such a ride, not one in something
//   or a climb): the companions are hidden from then on, and
//   stay hidden until the leader has walked on the ground (along more than
//   up) for RideWatch::kWalkedFrames, or has stood still, in nothing it
//   rides or climbs, for RideWatch::kRideEndFrames; then they come out at
//   the leader's place. A step between two parts of a climb or a ride does
//   not bring them out. Moved more than RideWatch::kMostStep in one frame
//   (put elsewhere), they are hidden that frame and come out where it is.
//   Nor are they drawn while the leader is not (kDrawnOffset, kShownOffset):
//   it went into something, or the game hid it;
// - a companion stands only where the leader went: made, it is put at the
//   leader's place, not behind it (where there may be no ground: a door in
//   a wall, the edge of a cliff), and it is not drawn while it is inside
//   the one before it (the trail is shorter than its place in the row), nor
//   on a leg of the trail up or down a wall (steep) that is none of kMoves.
// - hidden, a companion is hidden as the game hides a person in a scene of
//   the story (Addresses::hide_person): neither it nor its shadow is drawn; it is shown
//   again the same way (Addresses::show_person). Both are called before the next field
//   frame as the game's own calls: showing a person may wait for its model
//   (another thread runs meanwhile), which a call from the program cannot
//   (the game stopped at show_person, in Barai's pond). Nothing is asked of
//   the game (made, shown, hidden, animated) but on the field, in front,
//   for the same leader, and not from a battle's music on (set_battle), as
//   the game takes the field down for the battle; what was asked is dropped
//   then. A companion free again after a scene comes out only once the
//   game's people have stayed the same for kSettleFrames (a scene may end
//   in a battle: the game stopped in Ayuthay, before the generals of
//   Kaocho, when the companions came out at the end of the scene).
// - where the companions cannot sensibly walk behind, they are hidden: in
//   the places of kNoFollow (by their map's folder, the same in both
//   releases: the Wolkenpfad's small clouds, where the leader jumps from one
//   to the next), for as long as the leader is there; and wherever the
//   leader jumps again soon after a jump (a chain of jumps from one platform
//   to the next, RideWatch::kChainFrames: the trail is then mostly through
//   the air), until it has walked on the ground again for
//   RideWatch::kWalkedFrames, as after a ride. They come out at the leader's
//   place;
// The game makes the area's people afresh when an area loads, and the
// companions with them: a slot that no longer holds the companion put there
// means it is gone, and it is made again (within an area, after the game's
// people are in, in the slot after them). On the world map too; on the ship
// (and while switched off) they are hidden, and come out at the leader's
// place when it goes ashore.
//
// The addresses of the European release (BO5P, version 0) and of the
// American (BO5E) are in kEurope and kUsa; with any other, nothing is done.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "game/release.h"
#include "runtime/machine.h"

namespace bd::game {

// A place on the field, in 1/4096ths of a unit.
struct FieldPoint {
  std::int32_t x = 0, y = 0, z = 0;
};

// The game's facing (65536 a turn) for a step of `dx`, `dz` (0: toward +z).
std::uint16_t facing_for(std::int32_t dx, std::int32_t dz);

// A leg's length on the trail: the way along, or its height when that is
// more (a drop).
double trail_length(const FieldPoint& a, const FieldPoint& b);

// The point `distance` back along `trail` (newest last) from `from`, or the
// oldest point if the trail is shorter. `leg`, if given, is set to the index
// in `trail` of the leg's older end (the newer end is the next point, or
// `from`), or to trail.size() when the point is the oldest one.
FieldPoint point_back(const FieldPoint& from, const std::deque<FieldPoint>& trail, std::int64_t distance,
                      std::size_t* leg = nullptr);

// The animation of `kMoves` named `name`, or nullptr when it is none of them.
const char* trail_move(const std::string& name);
// Whether `move` (of kMoves) is one through the air.
bool in_air(const char* move);
// Whether `name` is an animation of the leader moving by itself.
bool walk_animation(const std::string& name);
// Whether `name` is an animation of the leader riding something, or climbing.
bool ride_animation(const std::string& name);
bool climb_animation(const std::string& name);
// Whether a companion on the leg from `a` to `b` (not a move of kMoves) would
// go up or down a wall: much more up than along. It is not drawn there.
bool steep(const FieldPoint& a, const FieldPoint& b);

// Whether the companions are kept away while the leader rides (a gondola,
// a lift, a cart) or climbs (a vine, a tree, a ladder), from how far it
// moved in a frame and in what. See PartyFollow.
class RideWatch {
 public:
  static constexpr std::int32_t kStillStep = 16;  // A frame's move up to this is standing.
  // Moved in no walk for this many frames in a row: carried. The game's own
  // walk may start a frame after the first step.
  // Not within kAfterMoveFrames of a jump (or a slide) of its own: the game
  // moves the leader into place for a jump, standing, and on after it.
  static constexpr int kCarriedFrames = 20, kAfterMoveFrames = 30;
  // Away until the leader has walked on the ground this many frames in a row
  // (a step or two of a walk between two parts of a climb or a ride is not
  // the end of it), or has stood still, in nothing it rides or climbs, this
  // long.
  static constexpr int kWalkedFrames = 20;
  static constexpr int kRideEndFrames = 90;
  // More in one frame than a run or a jump goes: put elsewhere.
  static constexpr double kMostStep = 0x2000;
  // A jump through the air that begins within this many frames of the end
  // of the one before: a chain of jumps (from one cloud or platform to the
  // next). The companions are away from it as during a ride.
  static constexpr int kChainFrames = 90;

  // The leader's move this frame: `along` the ground and `up` (either way);
  // `walking` in an animation of its own moving (kWalks, kMoves); `held` in
  // one of riding or climbing (kRides, kClimbs, or the game's climbing
  // control); `move` in one of kMoves (a jump: it ends a ride it was only
  // thought to be carried in, not one held). True while the companions are to be away: riding, or put
  // elsewhere (that frame only, so that they come out where the leader is
  // then).
  bool update(double along, double up, bool walking, bool held, bool move, bool air = false);
  // Away for a chain of jumps (riding() is true too).
  bool chained() const { return chained_; }
  // Riding or climbing (not only put elsewhere).
  bool riding() const { return riding_; }
  void reset() { *this = RideWatch{}; }

 private:
  bool riding_ = false;
  bool held_ = false;      // Riding in something, or climbing (not only carried).
  bool chained_ = false;   // Away for a chain of jumps (held: a jump does not end it).
  bool in_air_ = false;    // In a jump through the air last frame.
  int since_air_ = kChainFrames;  // Frames since a jump through the air ended, up to kChainFrames.
  int since_move_ = kAfterMoveFrames;  // Frames since a move of kMoves, up to kAfterMoveFrames.
  int moved_frames_ = 0;   // Frames in a row moved in no walk.
  int walked_frames_ = 0;  // Frames in a row walked on the ground while riding.
  int still_ = 0;          // Frames stood still while riding.
};

class PartyFollow : public runtime::Machine::CallHook {
 public:
  // Where the game keeps what is used here, in one release. The field's
  // function that is hooked (Thumb), the scene pointer and the field's
  // virtual tables (after the game's own menu has been open, the field's
  // control object has another virtual table, seen on the world map: for
  // hundreds of frames, walking as usual: both are the field), the game's
  // state (game/release.h) with the flags and the party's order in it, the
  // tables of the actors in the area by slot, the game's functions, and the
  // game's heap.
  struct Addresses {
    std::uint32_t hook;
    std::uint32_t scene_pointer;
    std::array<std::uint32_t, 2> field_tables;
    std::uint32_t state, flags, party_order;
    std::uint32_t characters;  // Party slots 0 to 7.
    std::uint32_t people;      // Indexed by slot, 8 to 31.
    std::uint32_t others;      // Indexed by slot, 32 to 39.
    std::uint32_t make_person;     // (scene, character) -> actor
    std::uint32_t place;           // (scene, slot, actor, name): deletes the person in the slot before.
    std::uint32_t people_routine;  // (scene, rows, 0): puts the people of a table of rows into the area (Thumb).
    std::uint32_t set_position;    // (actor + 0x5c, x, y, z)
    std::uint32_t set_facing;      // (actor + 0x5c, facing)
    std::uint32_t set_motion_flags;  // (actor + 0x5c, flags)
    std::uint32_t set_home;        // (actor, x, y, z)
    std::uint32_t set_behaviour;   // (actor, kind)
    std::uint32_t play_animation;  // (actor + 0x164, index, 1, 1)
    // Show or hide a person, model and shadow (actor), as a scene of the
    // story does: they set kShownOffset.
    std::uint32_t show_person, hide_person;
    std::uint32_t heap_pointer;
    constexpr bool is_field_table(std::uint32_t table) const {
      return table == field_tables[0] || table == field_tables[1];
    }
  };
  // The American release's code is the European's, a little lower: the
  // functions of the ARM9 program and of overlay 0 by 0xC0 or 0xCC bytes,
  // the data after overlay 0's code by 0x1A0 (found by matching the code).
  static constexpr Addresses kEurope{
      0x02149D2D, kEuropeGame.scene_pointer, kEuropeGame.field_tables,
      kEuropeGame.state, kEuropeGame.flags(), kEuropeGame.party_order(),
      kEuropeGame.characters, 0x021ED6F8, 0x021ED604,
      0x0214658C, 0x021468FC, 0x0214C5C9, 0x021114E8, 0x021117DC, 0x02111844, 0x0211D7D8, 0x0211D6A0, 0x0210F600,
      0x02116AD8, 0x02116B04, kEuropeGame.heap_pointer,
  };
  static constexpr Addresses kUsa{
      0x02149C61, kUsaGame.scene_pointer, kUsaGame.field_tables,
      kUsaGame.state, kUsaGame.flags(), kUsaGame.party_order(),
      kUsaGame.characters, 0x021ED558, 0x021ED464,
      0x021464C0, 0x02146830, 0x0214C4FD, 0x02111428, 0x0211171C, 0x02111784, 0x0211D70C, 0x0211D5D4, 0x0210F540,
      0x02116A0C, 0x02116A38, kUsaGame.heap_pointer,
  };
  static constexpr const Addresses* addresses(Release release) { return for_release(release, kEurope, kUsa); }
  static constexpr std::uint32_t kHookCode = 0x1C05B5F8;  // The hooked function's first two instructions.

  static constexpr std::uint32_t kModeOffset = 0x2C42, kCharacterOffset = 0x2BEC;
  static constexpr std::uint32_t kOtherMode = 4;  // On the ship.
  // The characters' records in the state (0x15C bytes each), with the HP
  // now (16 bits), as ui/party_view.h reads them.
  static constexpr std::uint32_t kCharacterRecords = 0x28, kCharacterRecordSize = 0x15C, kHpOffset = 0x52;
  static constexpr std::uint32_t kSixthCharacterFlag = 47, kSixthCharacter = 5;
  static constexpr std::uint32_t kFirstPeopleSlot = 8, kLastPeopleSlot = 31;
  static constexpr std::uint32_t kFirstOtherSlot = 32, kLastOtherSlot = 39;
  // Field frames the slots stay the same before a companion is made.
  static constexpr int kSettleFrames = 20;

  // In an actor.
  static constexpr std::uint32_t kPositionOffset = 0x5C, kFacingOffset = 0x110;
  static constexpr std::uint32_t kAnimationPlayerOffset = 0x164;
  // Drawn while set: the game sets it each frame, from kShownOffset and
  // more (0 for a frame or two in a new area); only read here.
  static constexpr std::uint32_t kDrawnOffset = 0x220;
  // Set while the person is shown (show_person, hide_person): not drawn at
  // all, nor its shadow, while 0.
  static constexpr std::uint32_t kShownOffset = 0x15E;
  static constexpr std::uint32_t kPassOffset = 0x2F;    // Set: not in the way, not talked to.
  static constexpr std::uint32_t kCharacterNumberOffset = 0x158;  // As made by make_person.
  // The game's heap that make_person takes people from (it makes none with
  // less than 0x22000 bytes free): its free blocks are a list (0x0203B308).
  static constexpr std::uint32_t kFreeListOffset = 0x24;
  static constexpr std::uint32_t kBlockSizeOffset = 0x4, kBlockNextOffset = 0xC;
  static constexpr std::uint32_t kAnimationsOffset = 0x1E8, kAnimationCountOffset = 0x1F8;
  // While not 0, the game picks the animation itself each frame from how the
  // person moves (STAND for one whose place now and before are the same). The
  // game's own "play this animation" sets it to 0 first.
  static constexpr std::uint32_t kAutoAnimationOffset = 0x28;
  // In the animation player: the index playing (16 bits, signed).
  static constexpr std::uint32_t kPlayingOffset = 0xA0;
  // The leader's animations of climbing (a vine, a tree): the companions
  // are away meanwhile, as they are while the game's control is that of
  // climbing (kClimbMode, a ladder).
  static constexpr std::array<const char*, 2> kClimbs = {"TSUTA", "TSUTA_SIDE"};
  static constexpr std::uint32_t kClimbMode = 1;
  // The leader's moves the companions do too, where it did them.
  static constexpr std::array<const char*, 11> kMoves = {"JUMP",  "LAND",        "FALL", "DROP",     "DROP_W", "DOWNFALL",
                                                         "SLIDE", "WATER_SLIDE", "SLIP", "SKI_LAND", "SKI"};
  // Those of kMoves through the air: a companion is not drawn standing in one.
  static constexpr std::array<const char*, 5> kAirMoves = {"JUMP", "FALL", "DROP", "DROP_W", "DOWNFALL"};
  // The leader's animations of moving by itself on the ground (besides
  // kMoves). Moved in any other (STAND, a scene's), it is carried.
  static constexpr std::array<const char*, 5> kWalks = {"WALK", "RUN", "PUSH", "ENG_ACT_PUSH", "ENG_ACT_PULL"};
  // The leader's animations of riding something (sitting in a gondola, a
  // cart, going into a pipe): the companions are away from the first frame.
  static constexpr std::array<const char*, 4> kRides = {"CHAIR", "ENG_CHAIR", "TRUCK_JUMP", "PIPE_IN"};

  // Places where the companions are not shown at all, by the first part of
  // their map's folder (as game/treasure.h's area_maps finds it in the ROM;
  // the same in both releases), and why.
  struct NoFollow {
    const char* folder;
    const char* reason;
  };
  static constexpr std::array<NoFollow, 1> kNoFollow = {{
      // Wolkenpfad: small clouds and tiles high over the sky, the leader
      // jumping from one to the next; the trail behind it is mostly air.
      {"ton_road", "small clouds over the sky: the trail goes through the air"},
  }};
  // In the game's state: the area the party is in (16 bits).
  static constexpr std::uint32_t kAreaOffset = 0x2C00;

  static constexpr std::int32_t kTrailStep = 0x600;   // 0.375 units.
  static constexpr std::int32_t kSpacing = 0x1800;    // 1.5 units.
  // A frame's move: up to kStillStep is standing; a walk turns into a run
  // above kRunStep, and back below kWalkStep. The leader walks up to about
  // 0x320 a frame and runs about 0x3C0 (seen on the world map): a companion
  // as fast as the leader walking walks too, not runs with short steps.
  static constexpr std::int32_t kStillStep = 16, kRunStep = 0x380, kWalkStep = 0x350;
  static constexpr int kMostTurn = 0x1800;  // A frame's turn, of 65536.
  static constexpr int kStandFrames = 3;
  static constexpr int kMostCompanions = 3;
  // Field frames to wait for a companion asked for before asking again.
  static constexpr int kMostWait = 600;
  static constexpr std::size_t kMostTrail = 256;  // Points kept on the trail.

  // Up to how many walk behind the leader, 0 for none. Any thread.
  void set_count(int count) { count_.store(count); }

  // The map folder of each area (by number, as game/treasure.h's area_maps
  // reads them from the ROM), for kNoFollow. Before the game runs.
  void set_area_folders(const std::vector<std::string>& folders);

  // A battle ended: the game makes the field again around the same leader,
  // without the companions, which are made again then (not taken for the
  // rest of the area, as a scene of the story takes them). Any thread.
  void battle_ended() { battle_ended_.store(true); }
  // Whether a battle begins or is on (its music has begun): nothing is
  // asked of the game meanwhile. Any thread.
  void set_battle(bool battle) { battle_.store(battle); }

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
    bool hidden = false;   // Not drawn (show).
    bool resting = false;  // Hidden while switched off or on the ship.
    bool making = false;   // Asked for: the game makes it before its next field frame.
    int start = -1;        // An animation to start, before the next field frame.
    bool game_had = false; // The game had the character last frame (game_has).
    bool after_scene = false;  // The game had it: out again once its people are settled.
    std::uint32_t kind = 0;    // Its first word (the class) as made.
    const char* move = nullptr;  // The leader's move (kMoves) it did last frame, for the log.
  };
  bool present(runtime::Bus& bus, const Companion& c) const;
  // The slot for a companion (companion_slot), or 0.
  std::uint32_t free_slot(runtime::Bus& bus) const;
  // Whether `actor` is a companion's, or one left in this area.
  bool ours(std::uint32_t actor) const;
  // Where a slot's person is (party, townspeople or others' slots).
  std::uint32_t slot_address(std::uint32_t slot) const;
  // The slots, as companion_slot takes them.
  std::array<std::uint32_t, kLastOtherSlot + 1> slots(runtime::Bus& bus) const;
  // Draws it or not, from the next field frame.
  void show(runtime::Bus& bus, Companion& c, bool shown);

  bool on_field(runtime::Bus& bus, std::uint32_t& scene, std::uint32_t& leader) const;
  // The field's control (the scene the people are in), or 0 when the field
  // is not there.
  std::uint32_t field_scene(runtime::Bus& bus) const;
  // Whether the field is the scene itself (the scene pointer's), not only
  // still there under another one (a menu, a message, the file select).
  bool field_in_front(runtime::Bus& bus) const;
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
  // False when the companion has no animation of that name.
  bool play(runtime::Machine& machine, Companion& companion, const char* name);
  // The name of the animation `actor` plays now ("" when there is none).
  static std::string playing(runtime::Bus& bus, std::uint32_t actor);

  // By area number: why the companions are not shown there (kNoFollow), or
  // nullptr. Set from another thread (set_area_folders): under areas_mutex_.
  std::vector<const char*> no_follow_;
  mutable std::mutex areas_mutex_;
  const Addresses* at_ = nullptr;  // The release's, as the last field frame found it (nothing for another).
  std::atomic<int> count_{0};
  std::array<Companion, kMostCompanions> companions_{};
  // By character: downed (HP 0) as last seen, for the log.
  std::array<bool, 8> downed_{};
  // Companions hidden and left behind in this area (no longer wanted): they
  // are not taken for persons of the game's own.
  std::vector<std::uint32_t> left_;
  std::atomic<bool> battle_ended_{false};
  std::atomic<bool> battle_{false};
  // Persons to show (true) or hide before the next field frame.
  std::vector<std::pair<std::uint32_t, bool>> shows_;
  std::deque<FieldPoint> trail_;  // Oldest first.
  // For each point of trail_, the leader's move (kMoves) as it got there, or
  // nullptr (walking).
  std::deque<const char*> moves_;
  const char* lead_move_ = nullptr;  // The leader's move now.
  RideWatch ride_;                   // Whether the leader is carried.
  std::uint32_t leader_ = 0;      // The leader's actor the trail is of.
  std::uint32_t area_ = 0;        // Counts the areas: one made for an earlier one is not placed.
  int ask_ = -1;                  // The companion to ask the game to make in before, or -1.
  int waited_ = 0;                // Field frames the asked-for one has been waited for.
  std::string doing_;             // What note last logged.
  mutable std::uint32_t field_ = 0;  // The field's control, as last seen at the scene pointer.
  int without_after_ = 0;         // Field frames begun (before) without coming back (after).
  std::array<std::uint32_t, kLastOtherSlot + 1> people_{};  // The game's people as last seen, by slot.
  int settled_ = 0;               // Field frames they have stayed the same, up to kSettleFrames.
  FieldPoint last_leader_;
};

// Why the companions are not shown in the place of map folder `folder`
// (PartyFollow::kNoFollow: its first part, as "ton_road" of "ton_road_1_1"), or
// nullptr.
const char* no_follow_reason(std::string_view folder);

// The slot for a companion, of the slots `slots` (by slot; 0 for none, and
// `companions` those of companions): the last free one of
// PartyFollow::kFirstOtherSlot to kLastOtherSlot above all those the game
// has there; 0 when there is none.
std::uint32_t companion_slot(const std::array<std::uint32_t, PartyFollow::kLastOtherSlot + 1>& slots,
                             const std::array<bool, PartyFollow::kLastOtherSlot + 1>& companions);

// Who walks behind the leader (character `leader`): the first `count` (up to
// PartyFollow::kMostCompanions) of the front row `order` (0xff ends it)
// without the leader and those `downed` (HP 0), closed up; 0xff for none.
std::array<std::uint32_t, PartyFollow::kMostCompanions> following(const std::array<std::uint8_t, 4>& order,
                                                                  std::uint32_t leader, int count,
                                                                  const std::array<bool, 8>& downed);

}  // namespace bd::game
