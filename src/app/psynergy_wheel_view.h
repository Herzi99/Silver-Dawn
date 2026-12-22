// The Psynergy wheel as it is shown (Silver Dawn; what it lists and how it
// casts: game/psynergy_wheel.h). While the right mouse button is held on the
// field, around where it was pressed: an inner ring of the elements the
// party has field Psynergy of, and on the outer ring, along a gold bar as in
// the battle menu, the chosen element's Psynergy as framed tiles with the
// game's own icons and their PP; a name plate under it says which one and
// who casts it. The direction of the mouse picks the element, further out
// the Psynergy; the mouse wheel steps through all of them, one after
// another (until the mouse moves again); let go, and the one chosen is cast. Those that cannot be cast now (too few PP, everyone who knows it
// down) stay in their place, grey.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include <SDL3/SDL.h>

#include "app/menu_widgets.h"
#include "assets/screen_picture.h"
#include "game/psynergy_wheel.h"
#include "imgui.h"
#include "ui/motion.h"

namespace bd::rom {
class Rom;
}

namespace bd::app {

class PsynergyWheelView {
 public:
  PsynergyWheelView() = default;
  PsynergyWheelView(const PsynergyWheelView&) = delete;
  PsynergyWheelView& operator=(const PsynergyWheelView&) = delete;
  ~PsynergyWheelView();

  // The icons' pictures, from the ROM (data/icon/energy_icon, data/stdpalet.bin).
  void load(const rom::Rom& rom);
  // Before the renderer goes.
  void release();

  // It grows from where the button was pressed, and shrinks back there when
  // it closes (ui/motion.h).
  void open(ImVec2 centre);
  void close() {
    if (open_) ghost_.start();
    open_ = false;
  }
  bool is_open() const { return open_; }
  // The wheel turned while it is open: the next element (or the one before).
  void turn(int notches) { turns_ += notches; }

  // Draws it in the current ImGui frame, over the whole window. `spell_names`
  // by the abilities' numbers, `members` by the characters'.
  void draw(SDL_Renderer* renderer, ImFont* font, const std::vector<game::WheelPsynergy>& list,
            const std::vector<std::string>& spell_names, const std::array<std::string, 8>& members, ImVec2 mouse,
            float window_height);
  // Once closed: the wheel shrinking away for a moment, drawn in the current
  // ImGui frame; false when there is nothing (more) to draw.
  bool closing() const { return !open_ && ghost_.active(); }
  void draw_closing();
  // The Psynergy under the mouse in the last draw() that can be cast (0 for none).
  std::uint16_t chosen() const { return chosen_; }

 private:
  SDL_Texture* texture(SDL_Renderer* renderer, int file);
  void draw_wheel(SDL_Renderer* renderer, ImFont* font, const std::vector<game::WheelPsynergy>& list,
                  const std::vector<std::string>& spell_names, const std::array<std::string, 8>& members, ImVec2 mouse,
                  float window_height);

  std::unordered_map<int, assets::Picture> icons_;  // By file.
  std::unordered_map<int, SDL_Texture*> textures_;
  bool open_ = false;
  ImVec2 centre_{};
  int element_ = -1;  // The element shown, as an index into the ones the party has.
  int turns_ = 0;
  int picked_ = -1;        // The Psynergy chosen in the element shown (a tile), -1 for none.
  bool by_wheel_ = false;  // Chosen by the mouse wheel: kept until the mouse moves.
  ImVec2 last_mouse_{};
  std::uint16_t chosen_ = 0;
  // Its growing as it opens: from where in the foreground list the wheel
  // begins (after the dimming), and its centre as drawn.
  ui::motion::Tween grown_{1.0f};
  double drawn_at_ = 0.0;
  menu::Ghost::Mark mark_;
  ImVec2 drawn_centre_{};
  menu::Ghost ghost_;
};

}  // namespace bd::app
