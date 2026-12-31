#include "app/gui.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "app/menu_skin.h"
#include "app/menu_widgets.h"
#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_sdlrenderer3.h"
#include "imgui.h"

namespace bd::app {
namespace {

constexpr float kFontSize = 18.0f;  // Before the display's scale.

}  // namespace

Gui::~Gui() { shutdown(); }

void Gui::shutdown() {
  if (!started_) return;
  started_ = false;
  ImGui_ImplSDLRenderer3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  plain_ = outlined_ = nullptr;
}

bool Gui::init(SDL_Window* window, SDL_Renderer* renderer, std::string& error) {
  window_ = window;
  renderer_ = renderer;
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  // Nothing is written next to the program or in the working folder.
  io.IniFilename = nullptr;
  io.LogFilename = nullptr;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
  // The embedded font that scales well, at the sizes a high-resolution
  // display needs.
  io.Fonts->AddFontDefaultVector();
  if (!ImGui_ImplSDL3_InitForSDLRenderer(window, renderer)) {
    error = "Cannot set up the program's screens for the window";
    ImGui::DestroyContext();
    return false;
  }
  if (!ImGui_ImplSDLRenderer3_Init(renderer)) {
    error = "Cannot set up the program's screens for drawing";
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    return false;
  }
  started_ = true;
  load_look_fonts();
  apply_style();
  return true;
}

void Gui::load_look_fonts() {
  struct Pair {
    std::string regular, bold;
  };
  std::vector<Pair> candidates;
#if defined(_WIN32)
  const char* windows = std::getenv("WINDIR");
  const std::string fonts = std::string(windows != nullptr ? windows : "C:\\Windows") + "\\Fonts\\";
  candidates.push_back({fonts + "segoeui.ttf", fonts + "segoeuib.ttf"});
  candidates.push_back({fonts + "arial.ttf", fonts + "arialbd.ttf"});
#else
  for (const char* folder : {"/usr/share/fonts/truetype/noto/", "/usr/share/fonts/noto/", "/usr/share/fonts/google-noto/"})
    candidates.push_back({std::string(folder) + "NotoSans-Regular.ttf", std::string(folder) + "NotoSans-Bold.ttf"});
  for (const char* folder : {"/usr/share/fonts/truetype/dejavu/", "/usr/share/fonts/TTF/", "/usr/share/fonts/dejavu/"})
    candidates.push_back({std::string(folder) + "DejaVuSans.ttf", std::string(folder) + "DejaVuSans-Bold.ttf"});
  for (const char* folder : {"/usr/share/fonts/truetype/liberation/", "/usr/share/fonts/liberation/"})
    candidates.push_back({std::string(folder) + "LiberationSans-Regular.ttf", std::string(folder) + "LiberationSans-Bold.ttf"});
#endif
  ImFontAtlas* atlas = ImGui::GetIO().Fonts;
  for (const Pair& pair : candidates) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(pair.regular, ec) || !std::filesystem::is_regular_file(pair.bold, ec)) continue;
    const auto add = [&](const std::string& file) {
      ImFont* font = atlas->AddFontFromFileTTF(file.c_str());
      if (font == nullptr) return font;
      // Characters the font lacks: from the program's own.
      ImFontConfig fallback;
      fallback.MergeMode = true;
      fallback.DstFont = font;
      atlas->AddFontDefaultVector(&fallback);
      return font;
    };
    look_regular_ = add(pair.regular);
    look_bold_ = look_regular_ != nullptr ? add(pair.bold) : nullptr;
    if (look_regular_ != nullptr && look_bold_ != nullptr) return;
    look_regular_ = look_bold_ = nullptr;
  }
}

void Gui::set_game_look(bool game_look) {
  if (game_look == game_look_) return;
  game_look_ = game_look;
  if (started_) apply_style();
}

void Gui::set_game_font(std::shared_ptr<const assets::Font> font) {
  if (!started_) return;
  ImFontAtlas* atlas = ImGui::GetIO().Fonts;
  if (plain_ != nullptr) {
    ImGui::GetIO().FontDefault = nullptr;
    atlas->RemoveFont(outlined_);
    atlas->RemoveFont(plain_);
    plain_ = outlined_ = nullptr;
  }
  plain_source_ = GameFontSource{font, false};
  outlined_source_ = GameFontSource{font, true};
  if (font != nullptr) {
    const auto add = [&](GameFontSource& source, const char* name) {
      ImFontConfig config;
      config.FontLoader = game_font_loader();
      config.FontData = &source;
      config.FontDataSize = 1;
      config.FontDataOwnedByAtlas = false;
      std::snprintf(config.Name, sizeof config.Name, "%s", name);
      ImFont* added = atlas->AddFont(&config);
      // Characters the game's font lacks: from the program's own.
      ImFontConfig fallback;
      fallback.MergeMode = true;
      fallback.DstFont = added;
      atlas->AddFontDefaultVector(&fallback);
      return added;
    };
    plain_ = add(plain_source_, "game font");
    outlined_ = add(outlined_source_, "game font, outlined");
  }
  apply_style();
}

ImFont* Gui::outlined_font() const {
  if (outlined_ != nullptr) return outlined_;
  if (game_look_ && look_bold_ != nullptr) return look_bold_;
  return ImGui::GetIO().Fonts->Fonts[0];
}

ImFont* Gui::plain_font() const {
  if (plain_ != nullptr) return plain_;
  if (game_look_ && look_regular_ != nullptr) return look_regular_;
  return ImGui::GetIO().Fonts->Fonts[0];
}

float Gui::sharp_size(float wanted) const {
  if (plain_ == nullptr || plain_source_.font == nullptr) return wanted;
  const assets::Font& font = *plain_source_.font;
  return static_cast<float>(font.line_height() * game_font_scale(font, wanted));
}

void Gui::apply_style() {
  float scale = SDL_GetWindowDisplayScale(window_);
  if (!(scale > 0.25f && scale < 8.0f)) scale = 1.0f;
  scale_ = scale;
  ImGuiStyle style;
  ImGui::StyleColorsDark(&style);
  // Warm, dark pages with golden headings: a start on the settings book's
  // look, made of nothing but colours.
  ImVec4* c = style.Colors;
  const ImVec4 page(0.11f, 0.10f, 0.09f, 1.00f), panel(0.16f, 0.14f, 0.12f, 1.00f);
  const ImVec4 gold(0.86f, 0.66f, 0.28f, 1.00f), gold_dim(0.55f, 0.42f, 0.18f, 1.00f);
  c[ImGuiCol_WindowBg] = page;
  c[ImGuiCol_ChildBg] = panel;
  c[ImGuiCol_PopupBg] = panel;
  c[ImGuiCol_Border] = ImVec4(0.35f, 0.29f, 0.20f, 1.00f);
  c[ImGuiCol_Text] = ImVec4(0.93f, 0.89f, 0.80f, 1.00f);
  c[ImGuiCol_TextDisabled] = ImVec4(0.62f, 0.57f, 0.49f, 1.00f);
  c[ImGuiCol_FrameBg] = ImVec4(0.22f, 0.19f, 0.15f, 1.00f);
  c[ImGuiCol_FrameBgHovered] = ImVec4(0.30f, 0.25f, 0.18f, 1.00f);
  c[ImGuiCol_FrameBgActive] = ImVec4(0.36f, 0.30f, 0.20f, 1.00f);
  c[ImGuiCol_Button] = ImVec4(0.33f, 0.26f, 0.14f, 1.00f);
  c[ImGuiCol_ButtonHovered] = gold_dim;
  c[ImGuiCol_ButtonActive] = gold;
  c[ImGuiCol_Header] = ImVec4(0.33f, 0.26f, 0.14f, 1.00f);
  c[ImGuiCol_HeaderHovered] = gold_dim;
  c[ImGuiCol_HeaderActive] = gold;
  c[ImGuiCol_CheckMark] = gold;
  c[ImGuiCol_SliderGrab] = gold_dim;
  c[ImGuiCol_SliderGrabActive] = gold;
  c[ImGuiCol_PlotHistogram] = gold;
  c[ImGuiCol_Separator] = ImVec4(0.35f, 0.29f, 0.20f, 1.00f);
  c[ImGuiCol_NavCursor] = gold;
  c[ImGuiCol_TitleBg] = ImVec4(0.20f, 0.16f, 0.10f, 1.00f);
  c[ImGuiCol_TitleBgActive] = ImVec4(0.33f, 0.26f, 0.14f, 1.00f);
  c[ImGuiCol_TitleBgCollapsed] = ImVec4(0.20f, 0.16f, 0.10f, 1.00f);
  c[ImGuiCol_Tab] = ImVec4(0.22f, 0.19f, 0.15f, 1.00f);
  c[ImGuiCol_TabHovered] = gold_dim;
  c[ImGuiCol_TabSelected] = ImVec4(0.33f, 0.26f, 0.14f, 1.00f);
  c[ImGuiCol_ScrollbarGrab] = ImVec4(0.33f, 0.26f, 0.14f, 1.00f);
  c[ImGuiCol_ScrollbarGrabHovered] = gold_dim;
  c[ImGuiCol_ScrollbarGrabActive] = gold;
  c[ImGuiCol_ResizeGrip] = ImVec4(0.33f, 0.26f, 0.14f, 0.50f);
  c[ImGuiCol_ResizeGripHovered] = gold_dim;
  c[ImGuiCol_ResizeGripActive] = gold;
  c[ImGuiCol_TextSelectedBg] = ImVec4(0.55f, 0.42f, 0.18f, 0.50f);
  style.WindowRounding = 0;
  style.ChildRounding = 4;
  style.FrameRounding = 4;
  style.GrabRounding = 4;
  style.FramePadding = ImVec2(8, 5);
  style.ItemSpacing = ImVec2(10, 8);
  style.WindowPadding = ImVec2(16, 16);
  if (game_look_) apply_game_look(style);
  style.ScaleAllSizes(scale);
  if (plain_ != nullptr) {
    // Whole screen pixels for each of the font's, near the size the
    // program's own font would have.
    const assets::Font& font = *plain_source_.font;
    const int k = game_font_scale(font, kFontSize * scale);
    style.FontSizeBase = static_cast<float>(font.line_height() * k);
    style.FontScaleDpi = 1.0f;
  } else {
    style.FontSizeBase = kFontSize;
    style.FontScaleDpi = scale;
  }
  ImGui::GetStyle() = style;
  ImGui::GetIO().FontDefault = plain_ != nullptr ? plain_ : game_look_ ? look_regular_ : nullptr;
}

// The launcher's look (app/menu_widgets.h): its pages draw their wood and
// cards themselves; ImGui's own widgets in them take the cards' colours.
void Gui::apply_game_look(ImGuiStyle& style) {
  namespace colour = menu::colour;
  ImVec4* c = style.Colors;
  const ImVec4 clear(0, 0, 0, 0);
  c[ImGuiCol_WindowBg] = clear;
  c[ImGuiCol_ChildBg] = clear;
  c[ImGuiCol_Border] = colour::kPaperEdge;
  c[ImGuiCol_PopupBg] = colour::kPaper;
  c[ImGuiCol_Text] = colour::kInk;
  c[ImGuiCol_TextDisabled] = colour::kInkSoft;
  c[ImGuiCol_FrameBg] = colour::kPaperLight;
  c[ImGuiCol_FrameBgHovered] = ImVec4(1.0f, 0.98f, 0.92f, 1.0f);
  c[ImGuiCol_FrameBgActive] = ImVec4(1.0f, 0.98f, 0.92f, 1.0f);
  c[ImGuiCol_Button] = colour::kBlue;
  c[ImGuiCol_ButtonHovered] = ImVec4(0.24f, 0.49f, 0.78f, 1.0f);
  c[ImGuiCol_ButtonActive] = colour::kNavy;
  c[ImGuiCol_Header] = colour::kPaperLine;
  c[ImGuiCol_HeaderHovered] = ImVec4(0.93f, 0.82f, 0.62f, 1.0f);
  c[ImGuiCol_HeaderActive] = colour::kBrightGold;
  c[ImGuiCol_CheckMark] = colour::kBlue;
  c[ImGuiCol_SliderGrab] = colour::kBlue;
  c[ImGuiCol_SliderGrabActive] = colour::kNavy;
  c[ImGuiCol_PlotHistogram] = colour::kBlue;
  c[ImGuiCol_Separator] = colour::kPaperLine;
  c[ImGuiCol_NavCursor] = colour::kBrightGold;
  c[ImGuiCol_ScrollbarBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.12f);
  c[ImGuiCol_ScrollbarGrab] = colour::kPaperEdge;
  c[ImGuiCol_ScrollbarGrabHovered] = colour::kGold;
  c[ImGuiCol_ScrollbarGrabActive] = colour::kBrightGold;
  c[ImGuiCol_Tab] = colour::kNavy;
  c[ImGuiCol_TabHovered] = colour::kBlue;
  c[ImGuiCol_TabSelected] = colour::kBlue;
  c[ImGuiCol_TextSelectedBg] = ImVec4(0.18f, 0.43f, 0.72f, 0.35f);
  c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.45f);
  style.WindowBorderSize = 0.0f;
  style.ChildBorderSize = 0.0f;
  style.PopupBorderSize = 0.0f;
  style.FrameBorderSize = 1.0f;
  style.FrameRounding = 8.0f;
  style.ScrollbarRounding = 6.0f;
  style.WindowPadding = ImVec2(12, 12);
  style.ItemSpacing = ImVec2(10, 9);
  style.DisabledAlpha = 0.55f;
}

input::PadStyle pad_style_of(SDL_JoystickID id) {
  const char* type = SDL_GetGamepadStringForType(SDL_GetGamepadTypeForID(id));
  const char* name = SDL_GetGamepadNameForID(id);
  // Steam sets SteamDeck=1 for the games it starts on a Steam Deck.
  const char* deck = SDL_getenv("SteamDeck");
  return input::pad_style(type != nullptr ? type : "", SDL_GetGamepadVendorForID(id), SDL_GetGamepadProductForID(id),
                          name != nullptr ? name : "", deck != nullptr && std::string_view(deck) == "1");
}

void Gui::note_input(const SDL_Event& event) {
  switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_WHEEL:
      controller_last_ = false;
      break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
      controller_last_ = controller_used_ = true;
      pad_style_ = pad_style_of(event.gbutton.which);
      break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
      // A stick pushed well over, or a trigger pressed: not its rest's drift.
      if (event.gaxis.value > 20000 || event.gaxis.value < -20000) {
        controller_last_ = controller_used_ = true;
        pad_style_ = pad_style_of(event.gaxis.which);
      }
      break;
    default:
      break;
  }
}

namespace {

// For tests (SD_PAD_STYLE=xbox, ps, nintendo or deck): as if a controller of
// that kind had been used last.
const char* tested_pad_style() { return std::getenv("SD_PAD_STYLE"); }

}  // namespace

bool steam_deck_here() {
  if (const char* t = tested_pad_style()) return std::string_view(t) == "deck";
  if (const char* deck = SDL_getenv("SteamDeck"); deck != nullptr && std::string_view(deck) == "1") return true;
  if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) return false;
  bool found = false;
  int count = 0;
  if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
    for (int i = 0; i < count && !found; ++i) found = pad_style_of(ids[i]) == input::PadStyle::SteamDeck;
    SDL_free(ids);
  }
  return found;
}

bool Gui::controller_last() const { return controller_last_ || tested_pad_style() != nullptr; }

input::PadStyle Gui::pad_style() const {
  if (const char* t = tested_pad_style()) {
    const std::string style = t;
    return style == "ps" ? input::PadStyle::PlayStation : style == "nintendo" ? input::PadStyle::Nintendo
           : style == "deck"                                                  ? input::PadStyle::SteamDeck
                                                                              : input::PadStyle::Xbox;
  }
  if (controller_used_) return pad_style_;
  int count = 0;
  input::PadStyle style = input::PadStyle::Xbox;
  if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
    if (count > 0) style = pad_style_of(ids[0]);
    SDL_free(ids);
  }
  return style;
}

void Gui::process_event(const SDL_Event& event) {
  note_input(event);
  ImGui_ImplSDL3_ProcessEvent(&event);
  if (event.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) apply_style();
}

void Gui::begin_frame() {
  ImGui_ImplSDLRenderer3_NewFrame();
  ImGui_ImplSDL3_NewFrame();
  ImGui::NewFrame();
}

void Gui::end_frame() {
  ImGui::Render();
  // With the renderer's own scale left at 1, the backend scales from window
  // coordinates to the window's pixels itself.
  ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer_);
}

}  // namespace bd::app
