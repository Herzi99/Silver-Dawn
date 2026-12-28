// The program's messages in its own dialog: what each says, its buttons, the
// rows they go in and the system's box they fall back to.
#include <string>
#include <vector>

#include "core/i18n.h"
#include "test.h"
#include "ui/message_dialog.h"

using bd::ui::answer_of;
using bd::ui::button_rows;
using bd::ui::Dialog;
using bd::ui::DialogAnswer;
using bd::ui::native_buttons;

namespace {

// The dialog's buttons by their answers.
std::vector<DialogAnswer> answers(const Dialog& d) {
  std::vector<DialogAnswer> all;
  for (const auto& b : d.buttons) all.push_back(b.answer);
  return all;
}

}  // namespace

TEST(game_stopped_dialog_names_the_address_and_offers_the_report_and_the_logs) {
  const Dialog d = bd::ui::game_stopped_dialog(0x020a1b2c, "an instruction not known", true);
  CHECK(d.kind == Dialog::Kind::Error);
  CHECK(d.heading == "The game stopped at 0x020A1B2C");
  CHECK(d.detail == "an instruction not known");
  CHECK(answers(d) == (std::vector<DialogAnswer>{DialogAnswer::Leave, DialogAnswer::Report, DialogAnswer::OpenLogs}));
  // The gold one ends the run, back to the launcher; it has the focus and
  // answers Escape. The two others leave the message open.
  CHECK(d.buttons[0].gold && d.buttons[0].closes && d.buttons[0].label == "Back to the launcher");
  CHECK(!d.buttons[1].gold && !d.buttons[1].closes && d.buttons[1].label == "Report a problem");
  CHECK(!d.buttons[2].gold && !d.buttons[2].closes && d.buttons[2].label == "Open the log folder");
  CHECK(!d.buttons[1].explanation.empty());
  CHECK(d.focus == 0);
  CHECK(d.cancel == DialogAnswer::Leave);
  // Started without the launcher, the run ends with Quit.
  CHECK(bd::ui::game_stopped_dialog(0, "", false).buttons[0].label == "Quit");
  CHECK(bd::ui::program_ended_dialog(false).buttons.size() == 3);
}

TEST(unsaved_play_dialog_plays_on_unless_leaving_is_chosen) {
  const Dialog d = bd::ui::unsaved_play_dialog(12, true);
  CHECK(d.kind == Dialog::Kind::Warning);
  CHECK(d.text.find("12 minutes") != std::string::npos);
  CHECK(answers(d) == (std::vector<DialogAnswer>{DialogAnswer::PlayOn, DialogAnswer::Leave}));
  CHECK(d.buttons[0].gold && d.buttons[0].label == "Play on");
  CHECK(!d.buttons[1].gold && d.buttons[1].label == "Back to the launcher");
  CHECK(d.cancel == DialogAnswer::PlayOn);
  CHECK(bd::ui::unsaved_play_dialog(3, false).buttons[1].label == "Quit");
}

TEST(save_dialogs_keep_the_error_and_have_one_gold_ok) {
  const Dialog unread = bd::ui::save_unreadable_dialog("cannot read BO5P.sav");
  CHECK(unread.detail == "cannot read BO5P.sav");
  CHECK(answers(unread) == (std::vector<DialogAnswer>{DialogAnswer::Ok}));
  CHECK(unread.buttons[0].gold);
  const Dialog unwritten = bd::ui::save_not_written_dialog("disk full");
  CHECK(unwritten.detail == "disk full");
  CHECK(answers(unwritten) == (std::vector<DialogAnswer>{DialogAnswer::Ok, DialogAnswer::OpenLogs}));
  CHECK(unwritten.cancel == DialogAnswer::Ok);
  const Dialog problem = bd::ui::problem_dialog("Not a Dark Dawn ROM.");
  CHECK(problem.text == "Not a Dark Dawn ROM.");
  CHECK(problem.full_text() == "Not a Dark Dawn ROM.");
}

TEST(dialog_full_text_joins_its_parts) {
  Dialog d;
  d.heading = "A";
  d.text = "B";
  d.detail = "C";
  CHECK(d.full_text() == "A\n\nB\n\nC");
  d.heading.clear();
  CHECK(d.full_text() == "B\n\nC");
}

TEST(dialog_texts_are_in_the_players_language) {
  bd::i18n::set_language(bd::i18n::Language::German);
  const Dialog d = bd::ui::game_stopped_dialog(0x02000000, "", true);
  const Dialog u = bd::ui::unsaved_play_dialog(5, false);
  bd::i18n::set_language(bd::i18n::Language::English);
  CHECK(d.buttons[1].label == "Problem melden");
  CHECK(d.heading.find("0x02000000") != std::string::npos);
  CHECK(d.heading != "The game stopped at 0x02000000");
  CHECK(u.buttons[0].label == "Weiterspielen");
}

TEST(answer_of_a_button_out_of_range_is_the_cancel_answer) {
  const Dialog d = bd::ui::unsaved_play_dialog(5, false);
  CHECK(answer_of(d, 0) == DialogAnswer::PlayOn);
  CHECK(answer_of(d, 1) == DialogAnswer::Leave);
  CHECK(answer_of(d, -1) == DialogAnswer::PlayOn);
  CHECK(answer_of(d, 2) == DialogAnswer::PlayOn);
}

TEST(button_rows_wrap_where_the_next_does_not_fit) {
  CHECK(button_rows({}, 8, 100).empty());
  CHECK(button_rows({40, 40}, 8, 100) == (std::vector<int>{0, 0}));
  CHECK(button_rows({40, 40}, 8, 88) == (std::vector<int>{0, 0}));
  CHECK(button_rows({40, 40}, 8, 87) == (std::vector<int>{0, 1}));
  CHECK(button_rows({60, 30, 30, 90}, 10, 100) == (std::vector<int>{0, 0, 1, 2}));
  // One wider than the line by itself has a row of its own.
  CHECK(button_rows({150, 20}, 10, 100) == (std::vector<int>{0, 1}));
}

TEST(native_buttons_leave_out_what_needs_the_dialog_to_stay) {
  const Dialog stop = bd::ui::game_stopped_dialog(0x02000000, "", true);
  const auto n = native_buttons(stop);
  CHECK(n.size() == 1);
  CHECK(n[0].index == 0 && n[0].return_key && n[0].escape_key);
  const Dialog unsaved = bd::ui::unsaved_play_dialog(5, true);
  const auto u = native_buttons(unsaved);
  CHECK(u.size() == 2);
  CHECK(u[0].return_key && u[0].escape_key);
  CHECK(!u[1].return_key && !u[1].escape_key && u[1].label == "Back to the launcher");
  CHECK(answer_of(unsaved, u[1].index) == DialogAnswer::Leave);
  // Without a button of the cancel answer, Escape takes the focused one.
  Dialog d;
  d.buttons.push_back({DialogAnswer::Leave, "Leave", "", true, true});
  d.cancel = DialogAnswer::PlayOn;
  const auto e = native_buttons(d);
  CHECK(e.size() == 1 && e[0].escape_key && e[0].return_key);
}
