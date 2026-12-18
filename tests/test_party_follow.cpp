// The party behind the leader (game/party_follow.h): the facing for a step,
// and the place a companion stands on the leader's trail.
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
  // Up a slope: the way back is measured along it, height and all.
  const std::deque<FieldPoint> trail{{0, 0, 0}};
  const FieldPoint leader{0x2000, 0x2000, 0};
  const FieldPoint p = point_back(leader, trail, 0x16A1);  // Half the slope's length.
  CHECK(near(p.x, 0x1000) && near(p.y, 0x1000));
}

TEST(a_climb_is_a_way_along_the_trail_and_is_marked) {
  // Straight up a vine: the companions are below, climbing.
  std::deque<FieldPoint> trail{{0, 0, 0, false}, {0, 0x1000, 0, true}};
  FieldPoint leader{0, 0x3000, 0, true};
  const FieldPoint p = point_back(leader, trail, 0x1000);
  CHECK(near(p.x, 0) && near(p.y, 0x2000));
  CHECK(p.climb);
  // Past where the climb began: walking again.
  const FieldPoint q = point_back(leader, trail, 0x3800);
  CHECK(!q.climb);
}
