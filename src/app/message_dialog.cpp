#include "app/message_dialog.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/menu_widgets.h"
#include "core/i18n.h"
#include "core/log.h"
#include "imgui.h"
#include "imgui_internal.h"

namespace bd::app {

namespace {

using ui::Dialog;
using ui::DialogAnswer;

constexpr const char* kPopup = "##message";
// For SD_DIALOG_CAPTURE: the pictures drawn before the window is written,
// for the card to have grown and its layout to have settled.
constexpr int kCaptureAfter = 30;

const char* answer_name(DialogAnswer a) {
  switch (a) {
    case DialogAnswer::None: return "none";
    case DialogAnswer::Ok: return "OK";
    case DialogAnswer::PlayOn: return "play on";
    case DialogAnswer::Leave: return "leave";
    case DialogAnswer::Report: return "report a problem";
    case DialogAnswer::OpenLogs: return "the log folder";
  }
  return "?";
}

// The system's own box, where no window can show the dialog.
DialogAnswer show_native(SDL_Window* window, const Dialog& dialog) {
  const std::vector<ui::NativeButton> native = ui::native_buttons(dialog);
  std::vector<SDL_MessageBoxButtonData> buttons;
  for (const ui::NativeButton& n : native) {
    SDL_MessageBoxButtonFlags flags = 0;
    if (n.return_key) flags |= SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT;
    if (n.escape_key) flags |= SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT;
    buttons.push_back({flags, n.index, n.label.c_str()});
  }
  const std::string text = dialog.full_text();
  const SDL_MessageBoxData box{dialog.kind == Dialog::Kind::Error ? SDL_MESSAGEBOX_ERROR : SDL_MESSAGEBOX_WARNING,
                               window,
                               "Silver Dawn",
                               text.c_str(),
                               static_cast<int>(buttons.size()),
                               buttons.data(),
                               nullptr};
  int chosen = -1;
  if (!SDL_ShowMessageBox(&box, &chosen)) {
    log::warning("message", std::string("the message box cannot be shown: ") + SDL_GetError());
    return dialog.cancel;
  }
  return ui::answer_of(dialog, chosen);
}

float button_width(const menu::Look& look, const ui::DialogButton& b) {
  const float em = ImGui::GetFontSize();
  ImGui::PushFont(look.gui->outlined_font(), 0.0f);
  const float text = ImGui::CalcTextSize(b.label.c_str(), nullptr, true).x;
  ImGui::PopFont();
  return std::ceil(text + em * (b.gold ? 3.4f : 1.9f));
}

// Wrapped text on the parchment, in `font` at `scale` of the size, in `colour`.
void paper_text(ImFont* font, float scale, const ImVec4& colour, const std::string& text) {
  ImGui::PushFont(font, ImGui::GetFontSize() * scale);
  ImGui::PushStyleColor(ImGuiCol_Text, colour);
  ImGui::PushTextWrapPos(0.0f);
  ImGui::TextUnformatted(text.c_str());
  ImGui::PopTextWrapPos();
  ImGui::PopStyleColor();
  ImGui::PopFont();
}

// One picture of the dialog, between ImGui's begin and end of a frame: the
// button clicked, if any.
// `forced`, if not None, is answered as if clicked (the window closed).
DialogAnswer draw(const menu::Look& look, const Dialog& dialog, DialogAnswer forced) {
  const ImGuiViewport* view = ImGui::GetMainViewport();
  const float em = ImGui::GetFontSize();
  if (!ImGui::IsPopupOpen(kPopup)) {
    const ImVec2 c = view->GetCenter();
    menu::open_popup(kPopup, ImRect(c, c));
  }
  std::vector<float> widths;
  float row = 0.0f;
  for (const ui::DialogButton& b : dialog.buttons) {
    widths.push_back(button_width(look, b));
    row += widths.back() + (row > 0.0f ? ImGui::GetStyle().ItemSpacing.x : 0.0f);
  }
  const ImVec2 padding(em * 1.4f, em * 1.2f);
  // As wide as the buttons in one row, and at least 30 em, where the window
  // has room; in a narrower one the buttons go onto more lines.
  const float width = std::min(view->Size.x * 0.86f, std::max(em * 30, row + padding.x * 2 + em * 0.5f));
  ImGui::SetNextWindowPos(view->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(width, view->Size.y * 0.92f));
  // A scrollbar only where what it holds did not fit the last picture (a
  // very small window): ImGui would otherwise keep the one it gives the
  // first picture, before the card's height is known.
  const ImGuiWindow* last = ImGui::FindWindowByName(kPopup);
  const bool fits = last != nullptr && last->ContentSize.y + padding.y * 2 <= view->Size.y * 0.92f;
  // What is behind dimmed, as behind the game's menu.
  ImGui::GetBackgroundDrawList()->AddRectFilled(view->Pos, ImVec2(view->Pos.x + view->Size.x, view->Pos.y + view->Size.y),
                                                IM_COL32(10, 15, 28, static_cast<int>(165 * menu::appear("message dim"))));
  ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0, 0, 0, 0));
  ImGui::PushStyleColor(ImGuiCol_PopupBg, menu::colour::kPaper);
  ImGui::PushStyleColor(ImGuiCol_Border, menu::colour::kPaperEdge);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, padding);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, em * 0.8f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, std::max(2.0f, std::floor(em / 6)));
  const bool open = menu::begin_popup_modal(kPopup, nullptr,
                                           ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                               (fits ? ImGuiWindowFlags_NoScrollbar : 0));
  ImGui::PopStyleVar(3);
  ImGui::PopStyleColor(3);
  if (!open) return forced;
  if (ImGui::IsWindowAppearing()) ImGui::SetNavCursorVisible(true);
  // The thin line inside the frame, as the pages' cards have.
  {
    ImGuiWindow* w = ImGui::GetCurrentWindow();
    const float edge = std::max(2.0f, std::floor(em / 6));
    w->DrawList->AddRect(ImVec2(w->Pos.x + edge * 2, w->Pos.y + edge * 2),
                         ImVec2(w->Pos.x + w->Size.x - edge * 2, w->Pos.y + w->Size.y - edge * 2),
                         ImGui::GetColorU32(menu::colour::kPaperLine), em * 0.65f, 0, std::max(1.0f, edge / 2));
  }
  menu::begin_card(&look, menu::Card::Inside);
  menu::title(&look, dialog.title.c_str());
  if (!dialog.heading.empty()) paper_text(look.gui->outlined_font(), 1.25f, menu::colour::kInk, dialog.heading);
  ImGui::Spacing();
  paper_text(look.gui->plain_font(), 1.0f, menu::colour::kInk, dialog.text);
  if (!dialog.detail.empty()) {
    ImGui::Spacing();
    paper_text(look.gui->plain_font(), 0.86f, menu::colour::kInkSoft, dialog.detail);
  }
  ImGui::Spacing();
  ImGui::Spacing();
  // The buttons: each beside the one before where it fits, else on the
  // next line; one wider than the card by itself as wide as the card.
  DialogAnswer clicked = DialogAnswer::None;
  const float line = ImGui::GetContentRegionAvail().x;
  const std::vector<int> rows = ui::button_rows(widths, ImGui::GetStyle().ItemSpacing.x, line);
  for (std::size_t i = 0; i < dialog.buttons.size(); ++i) {
    const ui::DialogButton& b = dialog.buttons[i];
    if (i != 0 && rows[i] == rows[i - 1]) ImGui::SameLine();
    const ImVec2 size(std::min(widths[i], line), std::floor(em * 2.1f));
    ImGui::PushID(static_cast<int>(i));
    const bool pressed = b.gold ? menu::gold_button(&look, b.label.c_str(), size, false)
                                : menu::action_button(&look, b.label.c_str(), size);
    if (i == dialog.focus) ImGui::SetItemDefaultFocus();
    if (!b.explanation.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", b.explanation.c_str());
    ImGui::PopID();
    if (pressed) clicked = b.answer;
  }
  menu::end_card(&look);
  // Escape, or a controller's back button: the cancel answer.
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))
    clicked = dialog.cancel;
  if (forced != DialogAnswer::None) clicked = forced;
  if (clicked != DialogAnswer::None) {
    const auto b = std::find_if(dialog.buttons.begin(), dialog.buttons.end(),
                                [&](const ui::DialogButton& x) { return x.answer == clicked; });
    if (b == dialog.buttons.end() || b->closes) ImGui::CloseCurrentPopup();
  }
  menu::end_popup();
  return clicked;
}

bool write_window(SDL_Renderer* renderer, const std::string& file) {
  SDL_Surface* surface = SDL_RenderReadPixels(renderer, nullptr);
  if (surface == nullptr) return false;
  const bool written = SDL_SaveBMP(surface, file.c_str());
  SDL_DestroySurface(surface);
  return written;
}

// SD_DIALOG_CAPTURE's file for the dialog shown `n`th (from 1).
std::string capture_file(const std::string& asked, int n) {
  if (n <= 1) return asked;
  const std::size_t dot = asked.rfind('.');
  const std::string number = "-" + std::to_string(n);
  return dot == std::string::npos ? asked + number : asked.substr(0, dot) + number + asked.substr(dot);
}

}  // namespace

ui::DialogAnswer show_dialog(App& app, const ui::Dialog& dialog, const DrawBehind& behind) {
  const std::string text = dialog.full_text();
  std::fprintf(stderr, "%s\n", text.c_str());
  if (dialog.kind == Dialog::Kind::Error) log::error("message", text);
  else log::warning("message", text);
  // No window or ImGui yet, or an ImGui frame already begun (which a frame
  // of the dialog's own cannot be drawn in): the system's box.
  const ImGuiContext* context = ImGui::GetCurrentContext();
  if (app.window == nullptr || app.renderer == nullptr || !app.gui.started() || context == nullptr ||
      context->WithinFrameScope) {
    const DialogAnswer answer = show_native(app.window, dialog);
    log::info("message", std::string("answered in the system's box: ") + answer_name(answer));
    return answer;
  }
  static int shown = 0;
  ++shown;
  const char* capture = std::getenv("SD_DIALOG_CAPTURE");
  const bool was_game_look = app.gui.game_look();
  app.gui.set_game_look(true);
  const bool cursor_was_shown = SDL_CursorVisible();
  SDL_ShowCursor();
  const menu::Look look{nullptr, app.renderer, &app.gui};
  DialogAnswer answer = DialogAnswer::None;
  // The window closed, or the test's picture written: answered in the next
  // picture, which closes the popup for ImGui too.
  DialogAnswer forced = DialogAnswer::None;
  for (int picture = 1; answer == DialogAnswer::None; ++picture) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      app.gui.process_event(event);
      if (event.type == SDL_EVENT_QUIT) forced = dialog.cancel;
    }
    if (behind) {
      behind();
    } else {
      SDL_SetRenderDrawColor(app.renderer, 0, 0, 0, 255);
      SDL_RenderClear(app.renderer);
    }
    app.gui.begin_frame();
    if (!behind) {
      const ImGuiViewport* view = ImGui::GetMainViewport();
      menu::draw_wood(ImGui::GetBackgroundDrawList(),
                      ImRect(view->Pos, ImVec2(view->Pos.x + view->Size.x, view->Pos.y + view->Size.y)));
    }
    const DialogAnswer clicked = draw(look, dialog, forced);
    app.gui.end_frame();
    if (capture != nullptr && *capture != '\0' && picture == kCaptureAfter) {
      const std::string file = capture_file(capture, shown);
      if (write_window(app.renderer, file)) log::info("message", "the dialog was written to " + file + ", for a test");
      else log::warning("message", "cannot write " + file + ": " + SDL_GetError());
      forced = dialog.cancel;
    }
    SDL_RenderPresent(app.renderer);
    SDL_Delay(10);
    switch (clicked) {
      case DialogAnswer::None: break;
      case DialogAnswer::Report:
        log::info("message", "report a problem");
        report_problem(app);
        break;
      case DialogAnswer::OpenLogs:
        if (const std::filesystem::path file = log::file_path(); !file.empty()) open_folder(file.parent_path());
        break;
      default:
        if (answer == DialogAnswer::None) answer = clicked;
        break;
    }
  }
  if (!cursor_was_shown) SDL_HideCursor();
  app.gui.set_game_look(was_game_look);
  log::info("message", std::string("answered: ") + answer_name(answer));
  return answer;
}

void complain(App& app, const std::string& message) { show_dialog(app, ui::problem_dialog(message)); }

}  // namespace bd::app
