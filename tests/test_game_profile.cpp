#include <string>
#include <vector>

#include "platform/settings.h"
#include "test.h"
#include "ui/game_profile.h"
#include "ui/game_settings.h"

namespace {
using bd::platform::Settings;
namespace key = bd::ui::key;
}  // namespace

TEST(profile_is_named_after_the_rom_and_set_for_the_run_only) {
  CHECK(bd::ui::profile_file("/u", "/games/Silver Dawn.nds") == std::filesystem::path("/u/profiles/Silver Dawn.txt"));
  Settings st(bd::ui::game_setting_definitions());
  std::vector<std::string> applied;
  const auto problems = bd::ui::apply_profile_text(
      st, "# my game\ngraphics.depth_shading = strong\n\nnonsense\ngraphics.nothing = 1\n", applied);
  CHECK(problems.size() == 2);
  CHECK(applied.size() == 1 && st.choice(key::kDepthShading) == "strong");
  CHECK(st.is_default(key::kDepthShading) == false && st.overridden(key::kDepthShading));
  st.end_override(key::kDepthShading);
  CHECK(st.choice(key::kDepthShading) == "off");
}

TEST(profile_leaves_a_command_line_value_alone) {
  Settings st(bd::ui::game_setting_definitions());
  CHECK(st.set_for_run(key::kDepthShading, "light").ok());
  std::vector<std::string> applied;
  bd::ui::apply_profile_text(st, "graphics.depth_shading = strong\n", applied);
  CHECK(applied.empty() && st.choice(key::kDepthShading) == "light");
}
