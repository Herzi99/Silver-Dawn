// The program's messages (ui/message_dialog.h) in its own look, inside its
// window: a card of parchment in its brown frame over the dimmed window, as
// the launcher's popups are, with a gold button for what matters most and
// blue ones beside it. The mouse, the keys (arrows, Enter, Escape) and a
// controller (the D-pad, A, B) choose alike. It is shown in place of the
// system's message box, which looks out of place over the game and can take
// a full screen game out of full screen on Windows; that box is only for
// when there is no window or ImGui to draw with yet.
#pragma once

#include <functional>

#include "ui/message_dialog.h"

namespace bd::app {

struct App;

// What is drawn behind the dialog each picture, before ImGui's frame begins
// (the game's picture); without it, the launcher's planks.
using DrawBehind = std::function<void()>;

// Shows `dialog` and waits for the player's answer (one of its closing
// buttons, or its cancel answer for Escape, a controller's B or the window
// closed), drawing a picture of its own each time; what the window shows
// otherwise waits meanwhile, as it does for the system's box. Report a
// problem and Open the log folder do what they say, and it stays. The
// message is logged.
//
// For tests: with SD_DIALOG_CAPTURE=FILE.bmp the window is written to that
// file once the dialog has settled (FILE-2.bmp, … for the next ones), and
// the dialog then takes its cancel answer.
ui::DialogAnswer show_dialog(App& app, const ui::Dialog& dialog, const DrawBehind& behind = {});

}  // namespace bd::app
