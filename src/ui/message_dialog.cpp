#include "ui/message_dialog.h"

#include <cinttypes>
#include <cstdio>

#include "core/i18n.h"

namespace bd::ui {

namespace {

// Its label and explanation already in the program's language.
DialogButton make_button(DialogAnswer answer, const char* label, bool gold, const char* explanation = "",
                         bool closes = true) {
  return DialogButton{answer, label, explanation, gold, closes};
}

// The buttons of a stop: the run ends, and the problem can be reported with
// its log.
void stop_buttons(Dialog& d, bool can_go_back) {
  d.buttons.push_back(make_button(DialogAnswer::Leave, i18n::tr(can_go_back ? "Back to the launcher" : "Quit"), true));
  d.buttons.push_back(make_button(DialogAnswer::Report, i18n::tr("Report a problem"), false,
                                  i18n::tr("Opens the form for a problem report on GitHub, and the log folder.\nAttach "
                                           "the log; never the ROM, saves or other game files."),
                                  false));
  d.buttons.push_back(make_button(DialogAnswer::OpenLogs, i18n::tr("Open the log folder"), false,
                                  i18n::tr("Open the folder the logs are in. The newest log is this run's."), false));
  d.focus = 0;
  d.cancel = DialogAnswer::Leave;
}

}  // namespace

std::string Dialog::full_text() const {
  std::string all = heading;
  for (const std::string* part : {&text, &detail}) {
    if (part->empty()) continue;
    if (!all.empty()) all += "\n\n";
    all += *part;
  }
  return all;
}

Dialog problem_dialog(std::string_view message) {
  Dialog d;
  d.title = i18n::tr("SOMETHING WENT WRONG");
  d.text = std::string(message);
  d.buttons.push_back(make_button(DialogAnswer::Ok, i18n::tr("OK"), true));
  return d;
}

Dialog save_unreadable_dialog(std::string_view error) {
  Dialog d;
  d.title = i18n::tr("YOUR SAVE");
  d.heading = i18n::tr("The save could not be read");
  d.text = i18n::tr("The game starts without it, and nothing of this run will be saved. The file is left as it is.");
  d.detail = std::string(error);
  d.buttons.push_back(make_button(DialogAnswer::Ok, i18n::tr("OK"), true));
  return d;
}

Dialog save_not_written_dialog(std::string_view error) {
  Dialog d;
  d.title = i18n::tr("YOUR SAVE");
  d.heading = i18n::tr("The game's save could not be written");
  d.text = i18n::tr("What was saved in the game since the last time it was written may be missing from the save file. "
                    "The log tells more.");
  d.detail = std::string(error);
  d.buttons.push_back(make_button(DialogAnswer::Ok, i18n::tr("OK"), true));
  d.buttons.push_back(make_button(DialogAnswer::OpenLogs, i18n::tr("Open the log folder"), false,
                                  i18n::tr("Open the folder the logs are in. The newest log is this run's."), false));
  return d;
}

Dialog game_stopped_dialog(std::uint32_t address, std::string_view detail, bool can_go_back) {
  char where[16];
  std::snprintf(where, sizeof where, "0x%08" PRIX32, address);
  Dialog d;
  d.title = i18n::tr("THE GAME STOPPED");
  d.heading = i18n::trf("The game stopped at {0}", {where});
  d.text = i18n::tr("It needed something Silver Dawn does not do yet. A problem report with the log helps to make it "
                    "work.");
  d.detail = std::string(detail);
  stop_buttons(d, can_go_back);
  return d;
}

Dialog program_ended_dialog(bool can_go_back) {
  Dialog d;
  d.title = i18n::tr("THE GAME STOPPED");
  d.heading = i18n::tr("The game's program ended.");
  d.text = i18n::tr("That should not happen. A problem report with the log helps to find out why.");
  stop_buttons(d, can_go_back);
  return d;
}

Dialog unsaved_play_dialog(std::uint64_t minutes, bool to_launcher) {
  Dialog d;
  d.kind = Dialog::Kind::Warning;
  d.title = i18n::tr("NOT SAVED");
  d.text = i18n::trf("The game was not saved in the last {0} minutes of play. What was done since is lost when the "
                     "game ends.",
                     {std::to_string(minutes)});
  d.buttons.push_back(make_button(DialogAnswer::PlayOn, i18n::tr("Play on"), true));
  d.buttons.push_back(make_button(DialogAnswer::Leave, i18n::tr(to_launcher ? "Back to the launcher" : "Quit"), false));
  d.focus = 0;
  d.cancel = DialogAnswer::PlayOn;
  return d;
}

DialogAnswer answer_of(const Dialog& dialog, int index) {
  if (index < 0 || static_cast<std::size_t>(index) >= dialog.buttons.size()) return dialog.cancel;
  return dialog.buttons[static_cast<std::size_t>(index)].answer;
}

std::vector<int> button_rows(const std::vector<float>& widths, float spacing, float line) {
  std::vector<int> rows;
  int row = 0;
  float x = 0.0f;
  for (std::size_t i = 0; i < widths.size(); ++i) {
    if (i != 0) {
      if (x + spacing + widths[i] > line) {
        ++row;
        x = 0.0f;
      } else {
        x += spacing;
      }
    }
    rows.push_back(row);
    x += widths[i];
  }
  return rows;
}

std::vector<NativeButton> native_buttons(const Dialog& dialog) {
  std::vector<NativeButton> buttons;
  bool escape_taken = false;
  for (std::size_t i = 0; i < dialog.buttons.size(); ++i) {
    const DialogButton& b = dialog.buttons[i];
    if (!b.closes) continue;
    NativeButton n;
    n.index = static_cast<int>(i);
    n.return_key = i == dialog.focus;
    n.escape_key = !escape_taken && b.answer == dialog.cancel;
    escape_taken = escape_taken || n.escape_key;
    n.label = b.label;
    buttons.push_back(n);
  }
  if (!escape_taken)
    for (NativeButton& n : buttons)
      if (n.return_key) n.escape_key = true;
  return buttons;
}

}  // namespace bd::ui
