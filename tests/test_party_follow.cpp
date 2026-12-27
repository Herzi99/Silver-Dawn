// The party behind the leader (game/party_follow.h): the facing for a step,
// the place a companion stands on the leader's trail, the leader's moves
// the companions copy, the leader carried (a ride), and the slot a
// companion is put into.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <deque>

#include "game/party_follow.h"
#include "test.h"

namespace {

using bd::game::facing_for;
using bd::game::FieldPoint;
using bd::game::point_back;

bool near(std::int32_t a, std::int32_t b) { return std::abs(a - b) <= 1; }

}  // namespace

TEST(a_step_toward_plus_z_faces_0_and_toward_minus_z_half_a_turn) {
  CHECK(facing_for(0, 0x1000) == 0);
  CHECK(facing_for(0, -0x1000) == 0x8000);
  CHECK(facing_for(0x1000, 0) == 0x4000);
  CHECK(facing_for(-0x1000, 0) == 0xC000);
}

TEST(a_companion_stands_the_distance_back_along_the_trail) {
  // The leader went from (0, 0) to (0x3000, 0), then on to (0x3000, 0x2000).
  const std::deque<FieldPoint> trail{{0, 0, 0}, {0x3000, 0, 0}};
  const FieldPoint leader{0x3000, 0, 0x2000};
  // 0x1000 back: still on the last leg.
  const FieldPoint a = point_back(leader, trail, 0x1000);
  CHECK(near(a.x, 0x3000) && near(a.z, 0x1000));
  // 0x3000 back: round the corner, 0x1000 along the first leg.
  const FieldPoint b = point_back(leader, trail, 0x3000);
  CHECK(near(b.x, 0x2000) && near(b.z, 0));
}

TEST(a_companion_waits_at_the_trails_start_when_it_is_short) {
  const std::deque<FieldPoint> trail{{0x100, 0x40, 0x200}};
  const FieldPoint leader{0x500, 0x40, 0x200};
  const FieldPoint p = point_back(leader, trail, 0x10000);
  CHECK(p.x == 0x100 && p.y == 0x40 && p.z == 0x200);
}

TEST(the_height_follows_the_trail_too) {
  const std::deque<FieldPoint> trail{{0, 0, 0}};
  const FieldPoint leader{0x2000, 0x1000, 0};
  const FieldPoint p = point_back(leader, trail, 0x1000);
  CHECK(near(p.x, 0x1000) && near(p.y, 0x800));
}

TEST(a_drop_straight_down_is_as_long_as_it_is_high) {
  // The leader jumped down 0x2000 from (0, 0x2000, 0), and walked on 0x800.
  const std::deque<FieldPoint> trail{{0, 0x2000, 0}, {0, 0, 0}};
  const FieldPoint leader{0x800, 0, 0};
  std::size_t leg = 99;
  // 0x1800 back: halfway down the drop, on the leg from trail[0] to trail[1].
  const FieldPoint p = point_back(leader, trail, 0x1800, &leg);
  CHECK(near(p.x, 0) && near(p.y, 0x1000));
  CHECK(leg == 0);
  // 0x400 back: on the leg from trail[1] to the leader.
  point_back(leader, trail, 0x400, &leg);
  CHECK(leg == 1);
  // Further than the trail goes: at its start, on no leg.
  point_back(leader, trail, 0x10000, &leg);
  CHECK(leg == trail.size());
}

TEST(a_slope_is_as_long_as_its_way_along) {
  CHECK(near(static_cast<std::int32_t>(bd::game::trail_length({0, 0, 0}, {0x1000, 0x400, 0})), 0x1000));
  CHECK(near(static_cast<std::int32_t>(bd::game::trail_length({0, 0, 0}, {0x100, -0x1000, 0})), 0x1000));
}

TEST(the_leaders_jumps_are_copied_and_its_walks_are_its_own_moving) {
  CHECK(bd::game::trail_move("JUMP") != nullptr);
  CHECK(bd::game::trail_move("DROP") != nullptr);
  CHECK(bd::game::trail_move("WALK") == nullptr);
  CHECK(bd::game::trail_move("CHAIR") == nullptr);
  CHECK(bd::game::in_air(bd::game::trail_move("JUMP")));
  CHECK(!bd::game::in_air(bd::game::trail_move("SLIDE")));
  CHECK(!bd::game::in_air(nullptr));
  CHECK(bd::game::walk_animation("RUN"));
  CHECK(!bd::game::walk_animation("STAND"));
  CHECK(!bd::game::walk_animation("TRUCK_JUMP"));
}

TEST(moved_without_walking_is_a_ride_until_the_leader_walks_on) {
  using bd::game::RideWatch;
  RideWatch ride;
  // Walking: no ride.
  for (int i = 0; i < 20; ++i) CHECK(!ride.update(0x200, 0, true, false, false));
  // Moved while standing (on a lift): a ride after a few frames.
  bool hidden = false;
  for (int i = 0; i < RideWatch::kCarriedFrames; ++i) hidden = ride.update(0x100, 0, false, false, false);
  CHECK(hidden && ride.riding());
  // A stop on the way does not end it at once.
  for (int i = 0; i < 10; ++i) CHECK(ride.update(0, 0, false, false, false));
  CHECK(ride.update(0x100, 0, false, false, false));
  // A step or two of a walk is not the end of it.
  CHECK(ride.update(0x200, 0, true, false, false));
  CHECK(ride.update(0x100, 0, false, false, false));
  // It walks off for a while: over.
  for (int i = 0; i < RideWatch::kWalkedFrames - 1; ++i) CHECK(ride.update(0x200, 0, true, false, false));
  CHECK(!ride.update(0x200, 0, true, false, false));
  CHECK(!ride.riding());
}

TEST(a_ride_ends_when_the_leader_has_stood_still_long_enough) {
  using bd::game::RideWatch;
  RideWatch ride;
  for (int i = 0; i < RideWatch::kCarriedFrames; ++i) ride.update(0x100, 0, false, false, false);
  CHECK(ride.riding());
  bool hidden = true;
  for (int i = 0; i < RideWatch::kRideEndFrames; ++i) hidden = ride.update(0, 0, false, false, false);
  CHECK(!hidden && !ride.riding());
}

TEST(sitting_in_a_gondola_or_climbing_is_away_at_once_and_while_it_lasts) {
  using bd::game::RideWatch;
  RideWatch ride;
  CHECK(ride.update(0, 0, false, true, false));
  CHECK(ride.riding());
  // Sitting still in it long: still away.
  for (int i = 0; i < 2 * RideWatch::kRideEndFrames; ++i) CHECK(ride.update(0, 0, false, true, false));
  // Off it, standing: away until it walks or has stood long enough.
  CHECK(ride.update(0, 0, false, false, false));
  // A walk straight up (the top of a tree) is no walk on the ground.
  for (int i = 0; i < 2 * RideWatch::kWalkedFrames; ++i) CHECK(ride.update(0x80, 0x300, true, false, false));
  for (int i = 0; i < RideWatch::kWalkedFrames - 1; ++i) CHECK(ride.update(0x200, 0x40, true, false, false));
  CHECK(!ride.update(0x200, 0x40, true, false, false));
}

TEST(a_leader_put_elsewhere_hides_the_companions_for_a_frame) {
  bd::game::RideWatch ride;
  CHECK(ride.update(0x10000, 0, true, false, false));
  CHECK(!ride.riding());
  CHECK(!ride.update(0x200, 0, true, false, false));
}

TEST(a_frame_or_two_standing_while_moving_is_no_ride) {
  bd::game::RideWatch ride;
  CHECK(!ride.update(0x200, 0, false, false, false));
  CHECK(!ride.update(0x200, 0, false, false, false));
  CHECK(!ride.update(0x200, 0, true, false, false));
  CHECK(!ride.riding());
}

TEST(a_jump_is_no_ride) {
  using bd::game::RideWatch;
  RideWatch ride;
  // Moved into place for the jump, standing, but not for long.
  for (int i = 0; i < RideWatch::kCarriedFrames - 1; ++i) CHECK(!ride.update(0x100, 0, false, false, false));
  // Through the air, more up than along, and landed: its own moves.
  for (int i = 0; i < 20; ++i) CHECK(!ride.update(0x100, 0x300, true, false, true));
  // Moved on after it, standing: still the jump's.
  for (int i = 0; i < RideWatch::kAfterMoveFrames; ++i) CHECK(!ride.update(0x100, 0, false, false, false));
  CHECK(!ride.riding());
}

TEST(a_jump_ends_a_ride_it_was_only_thought_to_be_carried_in) {
  using bd::game::RideWatch;
  RideWatch ride;
  for (int i = 0; i < RideWatch::kCarriedFrames; ++i) ride.update(0x100, 0, false, false, false);
  CHECK(ride.riding());
  CHECK(!ride.update(0x100, 0x200, true, false, true));
  CHECK(!ride.riding());
  // Not so one held: climbing, and a jump off the top.
  CHECK(ride.update(0, 0x100, false, true, false));
  CHECK(ride.update(0x100, 0x200, true, false, true));
  CHECK(ride.riding());
}

TEST(rides_and_climbs_are_known_by_their_animations) {
  CHECK(bd::game::ride_animation("CHAIR"));
  CHECK(bd::game::ride_animation("TRUCK_JUMP"));
  CHECK(!bd::game::ride_animation("STAND"));
  CHECK(bd::game::climb_animation("TSUTA"));
  CHECK(bd::game::climb_animation("TSUTA_SIDE"));
  CHECK(!bd::game::climb_animation("WALK"));
  CHECK(!bd::game::walk_animation("TSUTA"));
}

TEST(a_leg_up_a_wall_is_steep_and_a_slope_is_not) {
  using bd::game::FieldPoint;
  CHECK(bd::game::steep(FieldPoint{0, 0, 0}, FieldPoint{0x100, 0x4000, 0}));
  CHECK(!bd::game::steep(FieldPoint{0, 0, 0}, FieldPoint{0x1000, 0x800, 0}));
  // A step up a stair is not.
  CHECK(!bd::game::steep(FieldPoint{0, 0, 0}, FieldPoint{0x100, 0x400, 0}));
}

TEST(the_downed_are_left_out_and_the_row_closes_up) {
  const std::array<std::uint8_t, 4> order{0, 1, 2, 6};
  std::array<bool, 8> downed{};
  auto wanted = bd::game::following(order, 0, 3, downed);
  CHECK(wanted[0] == 1 && wanted[1] == 2 && wanted[2] == 6);
  downed[1] = true;
  wanted = bd::game::following(order, 0, 3, downed);
  CHECK(wanted[0] == 2 && wanted[1] == 6 && wanted[2] == 0xFF);
  // Fewer wanted, and a short row.
  wanted = bd::game::following(order, 0, 1, downed);
  CHECK(wanted[0] == 2 && wanted[1] == 0xFF);
  wanted = bd::game::following({2, 0, 0xFF, 0xFF}, 0, 3, downed);
  CHECK(wanted[0] == 2 && wanted[1] == 0xFF);
  // Revived: back in its place.
  downed[1] = false;
  wanted = bd::game::following(order, 2, 3, downed);
  CHECK(wanted[0] == 0 && wanted[1] == 1 && wanted[2] == 6);
}

TEST(a_companion_goes_into_the_last_of_the_others_slots_not_among_the_townspeople) {
  using bd::game::PartyFollow;
  std::array<std::uint32_t, PartyFollow::kLastOtherSlot + 1> slots{};
  std::array<bool, PartyFollow::kLastOtherSlot + 1> companions{};
  // The area's people in 8 to 15 and the game's own at 32: the last of the
  // others' slots, so that the townspeople slots stay the game's (a scene
  // names its people by them).
  slots[0] = 0x02200000;
  for (std::uint32_t s = 8; s <= 15; ++s) slots[s] = 0x02300000 + s;
  slots[32] = 0x02310000;
  CHECK(bd::game::companion_slot(slots, companions) == PartyFollow::kLastOtherSlot);
  // The next companions below the first.
  slots[39] = 0x02320000;
  companions[39] = true;
  CHECK(bd::game::companion_slot(slots, companions) == 38);
  slots[38] = 0x02330000;
  companions[38] = true;
  CHECK(bd::game::companion_slot(slots, companions) == 37);
  // Only above those the game has there: none once the game has the last.
  std::array<std::uint32_t, PartyFollow::kLastOtherSlot + 1> full{};
  std::array<bool, PartyFollow::kLastOtherSlot + 1> none{};
  full[39] = 0x02340000;
  CHECK(bd::game::companion_slot(full, none) == 0);
  full[39] = 0;
  full[37] = 0x02340000;
  CHECK(bd::game::companion_slot(full, none) == 39);
  full[39] = 0x02350000;
  none[39] = true;
  CHECK(bd::game::companion_slot(full, none) == 38);
  full[38] = 0x02360000;
  none[38] = true;
  CHECK(bd::game::companion_slot(full, none) == 0);
}

TEST(a_single_jump_is_copied_but_a_chain_of_jumps_hides_the_companions) {
  using bd::game::RideWatch;
  RideWatch ride;
  // One jump, and a walk on: no chain.
  for (int i = 0; i < 10; ++i) CHECK(!ride.update(0x100, 0x200, true, false, true, true));
  for (int i = 0; i < 5; ++i) CHECK(!ride.update(0x100, 0, true, false, true, false));  // Landing.
  for (int i = 0; i < RideWatch::kChainFrames; ++i) CHECK(!ride.update(0x200, 0, true, false, false, false));
  // A jump long after it: still none.
  for (int i = 0; i < 10; ++i) CHECK(!ride.update(0x100, 0x200, true, false, true, true));
  CHECK(!ride.chained());
  // Landed, and the next jump at once: a chain, away while it lasts.
  for (int i = 0; i < 5; ++i) ride.update(0x100, 0, true, false, true, false);
  CHECK(ride.update(0x100, 0x200, true, false, true, true));
  CHECK(ride.chained());
  for (int i = 0; i < 10; ++i) CHECK(ride.update(0x100, 0x200, true, false, true, true));
  for (int i = 0; i < 5; ++i) CHECK(ride.update(0x100, 0, true, false, true, false));
  // Walked on the ground long enough after the last one: back.
  for (int i = 0; i < RideWatch::kWalkedFrames - 1; ++i) CHECK(ride.update(0x200, 0, true, false, false, false));
  CHECK(!ride.update(0x200, 0, true, false, false, false));
  CHECK(!ride.chained());
}

TEST(the_companions_are_not_shown_on_the_wolkenpfad) {
  // Its maps' folders: ton_road_ent, ton_road_1_1 ... ton_road_6.
  CHECK(bd::game::no_follow_reason("ton_road_1_1") != nullptr);
  CHECK(bd::game::no_follow_reason("ton_road_ent") != nullptr);
  CHECK(bd::game::no_follow_reason("ton_road") != nullptr);
  CHECK(bd::game::no_follow_reason("ton_ruin_01") == nullptr);
  CHECK(bd::game::no_follow_reason("ton_roads") == nullptr);
  CHECK(bd::game::no_follow_reason("tink_shop") == nullptr);
  CHECK(bd::game::no_follow_reason("") == nullptr);
}
