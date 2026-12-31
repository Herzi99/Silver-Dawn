// The window program's own screens are drawn with Dear ImGui over SDL's
// renderer. This sets it up for the window, keeps its size in step with the
// display's scale, and gives it Silver Dawn's look.
#pragma once

#include <SDL3/SDL.h>

#include <memory>
#include <string>

#include "app/game_font.h"
#include "assets/font.h"
#include "input/pad_glyphs.h"

struct ImFont;
struct ImGuiStyle;

namespace bd::app {

class Gui {
 public:
  Gui() = default;
  Gui(const Gui&) = delete;
  Gui& operator=(const Gui&) = delete;
  ~Gui();

  bool init(SDL_Window* window, SDL_Renderer* renderer, std::string& error);
  // Every event goes here while a screen of its own is shown.
  void process_event(const SDL_Event& event);
  void begin_frame();
  // Draws what was made since begin_frame. The caller presents.
  void end_frame();
  // Ends it: before the renderer goes. Also done when it is destroyed.
  void shutdown();
  // The look of the game's menus (app/menu_skin.h): pages that show the
  // pictures drawn behind them, and the menus' colours. Or the program's own.
  void set_game_look(bool game_look);
  bool game_look() const { return game_look_; }
  // Whether init succeeded and shutdown has not come yet: ImGui can draw.
  bool started() const { return started_; }
  // The game's font for all text from now on, or the program's own again
  // with null. Between frames only.
  void set_game_font(std::shared_ptr<const assets::Font> font);
  bool has_game_font() const { return plain_ != nullptr; }
  // The game font outlined, as in the game's menus, and plain. Without a
  // game font: in the launcher's look the system's font, bold and regular
  // (load_look_fonts), else the program's own.
  ImFont* outlined_font() const;
  ImFont* plain_font() const;
  // The size nearest to `wanted` at which the font draws sharply: with the
  // game font, a whole number of screen pixels for each of its pixels.
  float sharp_size(float wanted) const;

  // The device the player used last (a key or the mouse, or a controller),
  // for the hints and the controls' glyphs; note_input() is given every
  // event, also while the game is played. The style is that of the last
  // controller used, or of the first one connected before any was used
  // (Xbox when none ever was).
  void note_input(const SDL_Event& event);
  bool controller_last() const;
  input::PadStyle pad_style() const;

 private:
  void apply_style();
  static void apply_game_look(ImGuiStyle& style);
  // The launcher's look reads best in a smooth font, as the mod kit's: the
  // system's own (Segoe UI on Windows; Noto Sans, DejaVu Sans or Liberation
  // Sans elsewhere), with the program's for characters it lacks. None found:
  // the program's own.
  void load_look_fonts();

  SDL_Window* window_ = nullptr;
  SDL_Renderer* renderer_ = nullptr;
  bool started_ = false;
  float scale_ = 0;
  bool game_look_ = false;
  // The game font's two kinds, and ImGui's view of them.
  GameFontSource plain_source_;
  GameFontSource outlined_source_;
  ImFont* plain_ = nullptr;
  ImFont* outlined_ = nullptr;
  // The system's font for the launcher's look, regular and bold.
  ImFont* look_regular_ = nullptr;
  ImFont* look_bold_ = nullptr;
  bool controller_last_ = false;
  bool controller_used_ = false;
  input::PadStyle pad_style_ = input::PadStyle::Xbox;
};

// The style of the controller with this ID (input/pad_glyphs.h).
input::PadStyle pad_style_of(SDL_JoystickID id);
// Whether the program runs on a Steam Deck, as its controls are known
// (pad_style_of): Steam says so (SteamDeck=1), or a controller connected now
// is the Deck's own (Valve's 28de:1205). Starts SDL's controllers for it,
// which stay started. SD_PAD_STYLE=deck, for tests, says so too.
bool steam_deck_here();

}  // namespace bd::app
