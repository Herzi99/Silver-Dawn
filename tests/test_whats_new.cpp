// What is new after an update: which pre-releases' changes a player is
// shown, at which start, and the changes in their groups, each once.
#include <array>
#include <cstring>

#include "test.h"
#include "ui/whats_new.h"

using bd::ui::Change;
using bd::ui::ChangeKind;
using bd::ui::kThisBuild;
using bd::ui::NotesSection;
using bd::ui::plan_whats_new;
using bd::ui::shown_version;

namespace {

// Made up, as tools/release/whats_new.py writes them: newest first.
const Change kOwn[] = {{ChangeKind::New, "Practice battles"}, {ChangeKind::Fixed, "No crash on the title"}};
const Change k72[] = {{ChangeKind::Better, "Faster menus"}, {ChangeKind::Fixed, "No crash on the title"}};
const Change k71[] = {{ChangeKind::New, "Djinn tracker"}};
const std::array<NotesSection, 3> kRelease73 = {{
    {73, "v0.1.0-pre.73", kOwn, 2},
    {72, "v0.1.0-pre.72", k72, 2},
    {71, "v0.1.0-pre.71", k71, 1},
}};
// A test build's: its own section first, without a tag.
const std::array<NotesSection, 3> kTestBuild = {{
    {kThisBuild, "", kOwn, 2},
    {72, "v0.1.0-pre.72", k72, 2},
    {71, "v0.1.0-pre.71", k71, 1},
}};

}  // namespace

TEST(whats_new_nothing_at_the_same_version_or_a_first_start) {
  CHECK(!plan_whats_new("0.1.0-pre.73 (abc1234)", true, "0.1.0-pre.73 (abc1234)", kRelease73).show);
  // A first start: no settings yet, so nothing to compare with.
  CHECK(!plan_whats_new("", false, "0.1.0-pre.73 (abc1234)", kRelease73).show);
  // No list built in (a source archive).
  CHECK(!plan_whats_new("0.1.0-pre.70", true, "0.1.0-pre.73", {}).show);
}

TEST(whats_new_after_one_update) {
  const auto plan = plan_whats_new("0.1.0-pre.72 (1111111)", true, "0.1.0-pre.73 (2222222)", kRelease73);
  CHECK(plan.show);
  REQUIRE(plan.sections.size() == 1);
  CHECK(plan.sections[0]->number == 73);
}

TEST(whats_new_lists_every_version_skipped) {
  const auto plan = plan_whats_new("0.1.0-pre.70 (1111111)", true, "0.1.0-pre.73 (2222222)", kRelease73);
  REQUIRE(plan.sections.size() == 3);
  CHECK(plan.sections[0]->number == 73 && plan.sections[2]->number == 71);
  // In their groups, a change listed by two versions once.
  CHECK(plan.changes(ChangeKind::New).size() == 2);
  CHECK(plan.changes(ChangeKind::Better).size() == 1);
  REQUIRE(plan.changes(ChangeKind::Fixed).size() == 1);
  CHECK(std::strcmp(plan.changes(ChangeKind::Fixed)[0].text, "No crash on the title") == 0);
}

TEST(whats_new_a_version_from_before_the_list_sees_this_ones) {
  // Settings there, but no version written: a version of before this list.
  const auto plan = plan_whats_new("", true, "0.1.0-pre.73 (2222222)", kRelease73);
  REQUIRE(plan.sections.size() == 1);
  CHECK(plan.sections[0]->number == 73);
}

TEST(whats_new_nothing_after_going_back) {
  CHECK(!plan_whats_new("0.1.0-pre.80 (1111111)", true, "0.1.0-pre.73 (2222222)", kRelease73).show);
}

TEST(whats_new_of_a_test_build) {
  // From a release: its own changes and those of the releases after it.
  auto plan = plan_whats_new("0.1.0-pre.71 (1111111)", true, "0.1.0-dev (3333333)", kTestBuild);
  REQUIRE(plan.sections.size() == 2);
  CHECK(plan.sections[0]->number == kThisBuild && plan.sections[1]->number == 72);
  // From another test build, which cannot be placed: its own only.
  plan = plan_whats_new("0.1.0-dev (4444444)", true, "0.1.0-dev (3333333)", kTestBuild);
  REQUIRE(plan.sections.size() == 1);
  CHECK(plan.sections[0]->number == kThisBuild);
}

TEST(whats_new_release_after_a_test_build) {
  // The release's own section, not the older ones.
  const auto plan = plan_whats_new("0.1.0-dev (4444444)", true, "0.1.0-pre.73 (2222222)", kRelease73);
  REQUIRE(plan.sections.size() == 1);
  CHECK(plan.sections[0]->number == 73);
  // A release whose newest section is an older one (its own had no
  // changes): nothing of before is shown as this version's.
  const std::array<NotesSection, 1> older = {{{72, "v0.1.0-pre.72", k72, 2}}};
  CHECK(!plan_whats_new("0.1.0-dev (4444444)", true, "0.1.0-pre.73", older).show);
}

TEST(whats_new_shown_version) {
  CHECK(shown_version("0.1.0-pre.70 (5b7da44)") == "v0.1.0-pre.70");
  CHECK(shown_version("0.1.0-dev (5b7da44)") == "0.1.0-dev");
  CHECK(shown_version("0.1.0-dev") == "0.1.0-dev");
}
