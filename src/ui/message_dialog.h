// Messages the program shows in a dialog of its own look (app/message_dialog.h
// draws them): a card of parchment over the dimmed window, its small capitals,
// a line in bold, the text, what went wrong in a few words, and buttons, the
// one that matters most gold. What each message says and which buttons it
// has is decided here, without a window, so that it can be tested; the
// system's own message box is only for when there is no window to draw in.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace bd::ui {

// What a button does.
enum class DialogAnswer {
  None,      // Nothing chosen yet.
  Ok,        // The message is read.
  PlayOn,    // Back to the game.
  Leave,     // The game ends anyway: quit, or back to the launcher.
  Report,    // "Report a problem": the form opens, the message stays.
  OpenLogs,  // The log folder opens, the message stays.
};

struct DialogButton {
  DialogAnswer answer = DialogAnswer::Ok;
  std::string label;        // In the program's language, as all the texts below.
  std::string explanation;  // Shown when the pointer is on it; may be empty.
  bool gold = false;        // The one that matters most.
  // False for a button that does something and leaves the message open.
  bool closes = true;
};

struct Dialog {
  enum class Kind { Error, Warning };
  Kind kind = Kind::Error;
  std::string title;    // Small capitals over the card.
  std::string heading;  // A line in bold; may be empty.
  std::string text;
  std::string detail;   // What the program knows of it (in English), smaller; may be empty.
  std::vector<DialogButton> buttons;
  // The button that has the keys' and the controller's focus at first.
  std::size_t focus = 0;
  // What Escape, a controller's back button and closing the window answer.
  DialogAnswer cancel = DialogAnswer::Ok;

  // The whole message in one text, for the log and the system's box.
  std::string full_text() const;
};

// A message with nothing but an OK button: for what went wrong as a game
// was started (the ROM cannot be read, the window's drawing cannot start).
// `message` is the program's own description, in English.
Dialog problem_dialog(std::string_view message);
// The save file is there but cannot be read: the game starts without it.
Dialog save_unreadable_dialog(std::string_view error);
// The save could not be written as the game ended.
Dialog save_not_written_dialog(std::string_view error);
// The game's code needed something Silver Dawn does not do yet (at
// `address`, in the game's memory), or its program returned. The gold
// button ends the run: back to the launcher where it was started from it,
// else Quit; besides it, Report a problem and Open the log folder.
Dialog game_stopped_dialog(std::uint32_t address, std::string_view detail, bool can_go_back);
Dialog program_ended_dialog(bool can_go_back);
// Settings, Quality of life, Warn about unsaved play: the game was not saved
// for `minutes` of play and is about to end. Play on is gold and answers
// Escape.
Dialog unsaved_play_dialog(std::uint64_t minutes, bool to_launcher);

// What a button chosen by its place answers; one out of range answers the
// cancel answer (a box closed by the system).
DialogAnswer answer_of(const Dialog& dialog, int index);

// The buttons' rows: each button beside the one before where it fits in a
// line `line` wide (`spacing` between two), else at the start of the next.
// The row of each, from 0.
std::vector<int> button_rows(const std::vector<float>& widths, float spacing, float line);

// For the system's message box, where no window can show the dialog: its
// buttons that close it (the others need the dialog to stay), each with its
// place in dialog.buttons; Enter chooses the focused one, Escape the one of
// the cancel answer (or, without one, the focused one).
struct NativeButton {
  int index = 0;
  bool return_key = false;
  bool escape_key = false;
  std::string label;
};
std::vector<NativeButton> native_buttons(const Dialog& dialog);

}  // namespace bd::ui
