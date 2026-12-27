#include "app/settings_book.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "app/app.h"
#include "app/build_tools.h"
#include "app/clip_recorder.h"
#include "core/log.h"
#include "core/i18n.h"
#include "imgui.h"
#include "ui/game_settings.h"
#include "ui/music_download.h"
#include "ui/recommended_settings.h"

namespace bd::app {

using platform::SettingDef;
using platform::SettingKind;

namespace {

// The mark of a setting that takes effect only from the next start.
constexpr const char* kAfterRestart = "(after restart)";

}  // namespace

std::vector<std::string> SettingsBook::chapters_of(const platform::Settings& settings, bool advanced) {
  std::vector<std::string> chapters = settings.chapters();
  // Settings of the Controls chapter are drawn above the bindings, at the
  // chapter's own place.
  chapters.erase(std::remove(chapters.begin(), chapters.end(), std::string(ui::kControlsChapter)), chapters.end());
  const auto game = std::find(chapters.begin(), chapters.end(), "Game");
  chapters.insert(game != chapters.end() ? game + 1 : chapters.end(), std::string(ui::kControlsChapter));
  if (!advanced)
    chapters.erase(std::remove(chapters.begin(), chapters.end(), std::string(ui::kAdvancedChapter)), chapters.end());
  return chapters;
}

std::vector<std::string> SettingsBook::draw(platform::Settings& settings, bool advanced) {
  std::vector<std::string> changed;
  const std::vector<std::string> chapters = chapters_of(settings, advanced);
  if (chapters.empty()) return changed;
  chapter_ = std::min(chapter_, chapters.size() - 1);
  hovered_help_.clear();
  if (look_ != nullptr) {
    draw_in_look(settings, chapters, changed);
    return changed;
  }

  // The chapters beside the page, or above it where there is not room.
  const float index_width = ImGui::GetFontSize() * 11;
  if (ImGui::GetContentRegionAvail().x >= ImGui::GetFontSize() * 36) {
    ImGui::BeginChild("chapters", ImVec2(index_width, 0), ImGuiChildFlags_Borders);
    for (std::size_t i = 0; i < chapters.size(); ++i) {
      if (ImGui::Selectable(i18n::tr(chapters[i].c_str()), i == chapter_)) {
        chapter_ = i;
        chapter_changed_ = true;
      }
    }
    ImGui::EndChild();
    ImGui::SameLine();
  } else if (ImGui::BeginTabBar("chapters", ImGuiTabBarFlags_FittingPolicyScroll)) {
    for (std::size_t i = 0; i < chapters.size(); ++i) {
      // Selected only when asked, so that the tab bar follows chapter_.
      const ImGuiTabItemFlags flags = i == chapter_ && chapter_changed_ ? ImGuiTabItemFlags_SetSelected : 0;
      if (ImGui::BeginTabItem(i18n::tr(chapters[i].c_str()), nullptr, flags)) {
        if (!chapter_changed_) chapter_ = i;
        ImGui::EndTabItem();
      }
    }
    chapter_changed_ = false;
    ImGui::EndTabBar();
  }

  ImGui::BeginChild("page", ImVec2(0, 0), ImGuiChildFlags_Borders);
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_CheckMark));
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.4f);
  ImGui::TextUnformatted(i18n::tr(chapters[chapter_].c_str()));
  ImGui::PopFont();
  ImGui::PopStyleColor();
  ImGui::Separator();
  const std::string& chapter = chapters[chapter_];
  if (chapter == "Picture") draw_recommended(settings, changed);
  std::string group;
  for (const SettingDef& def : settings.definitions()) {
    if (def.chapter != chapter || !settings.shown(def)) continue;
    if (def.group != group) draw_group(group = def.group);
    draw_setting(settings, def, changed);
  }
  if (chapter == ui::kControlsChapter) {
    controls_.draw(settings, nullptr, changed, false);
    draw_screenshot_folder();
  }
  if (chapter == ui::kSoundChapter) {
    draw_music_pack();
    draw_music_folder();
  }
  if (chapter == ui::kVideosChapter) draw_videos_folder();
  if (chapter == ui::kAdvancedChapter) {
    draw_group("Debug keys");
    controls_.draw(settings, nullptr, changed, true);
  }
  ImGui::EndChild();
  return changed;
}

void SettingsBook::draw_group(const std::string& group) {
  if (group.empty()) return;
  ImGui::Spacing();
  if (look_ != nullptr) {
    menu::title(look_, group.c_str());
  } else {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_CheckMark));
    ImGui::TextUnformatted(i18n::tr(group.c_str()));
    ImGui::PopStyleColor();
    ImGui::Separator();
  }
}

void SettingsBook::draw_setting(platform::Settings& settings, const SettingDef& def,
                                std::vector<std::string>& changed) {
  ImGui::PushID(def.key.c_str());
  ImGui::Spacing();
  const auto set = [&](const std::string& value) {
    if (settings.set(def.key, value).ok()) changed.push_back(def.key);
  };
  // The few words and the mark after the label.
  const auto aside = [&] {
    if (!def.note.empty()) {
      ImGui::SameLine();
      ImGui::TextDisabled("%s", i18n::tr(def.note.c_str()));
    }
    if (def.after_restart) {
      ImGui::SameLine();
      ImGui::TextDisabled("%s", i18n::tr(kAfterRestart));
    }
  };
  switch (def.kind) {
    case SettingKind::Toggle: {
      bool on = settings.toggle(def.key);
      if (menu::toggle_switch(i18n::tr(def.label.c_str()), &on)) set(on ? "on" : "off");
      aside();
      break;
    }
    case SettingKind::Number: {
      ImGui::TextUnformatted(i18n::tr(def.label.c_str()));
      aside();
      const auto editing = numbers_.find(def.key);
      int value = editing != numbers_.end() ? editing->second : static_cast<int>(settings.number(def.key));
      ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
      ImGui::SliderInt("##value", &value, static_cast<int>(def.low), static_cast<int>(def.high), "%d",
                       ImGuiSliderFlags_AlwaysClamp);
      if (ImGui::IsItemActive()) {
        numbers_[def.key] = value;
      } else {
        numbers_.erase(def.key);
        if (value != settings.number(def.key)) set(std::to_string(value));
      }
      break;
    }
    case SettingKind::Choice: {
      ImGui::TextUnformatted(i18n::tr(def.label.c_str()));
      aside();
      const std::string& current = settings.choice(def.key);
      for (const platform::SettingChoice& choice : def.choices) {
        ImGui::Indent();
        if (ImGui::RadioButton(i18n::tr(choice.label.c_str()), current == choice.value) && current != choice.value)
          set(choice.value);
        ImGui::Unindent();
      }
      break;
    }
    case SettingKind::Text: {
      ImGui::TextUnformatted(i18n::tr(def.label.c_str()));
      aside();
      auto editing = texts_.find(def.key);
      if (editing == texts_.end()) editing = texts_.emplace(def.key, settings.value(def.key)).first;
      char buffer[1024];
      std::snprintf(buffer, sizeof buffer, "%s", editing->second.c_str());
      ImGui::SetNextItemWidth(-1);
      if (ImGui::InputText("##value", buffer, sizeof buffer)) editing->second = buffer;
      if (ImGui::IsItemDeactivatedAfterEdit()) {
        if (editing->second != settings.value(def.key)) set(editing->second);
        texts_.erase(def.key);
      } else if (!ImGui::IsItemActive()) {
        texts_.erase(def.key);
      }
      break;
    }
  }
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
  ImGui::Indent();
  ImGui::TextWrapped("%s", i18n::tr(def.help.c_str()));
  if (settings.overridden(def.key))
    ImGui::TextWrapped(i18n::tr("For this run, the command line set it to %s."), settings.value(def.key).c_str());
  ImGui::Unindent();
  ImGui::PopStyleColor();
  if (!settings.is_default(def.key)) {
    ImGui::Indent();
    if (ImGui::SmallButton(i18n::tr("Back to the default"))) {
      settings.reset(def.key);
      changed.push_back(def.key);
    }
    ImGui::Unindent();
  }
  ImGui::Spacing();
  ImGui::Separator();
  ImGui::PopID();
}

// In the launcher's look: the chapters as ribbons in a row on the wood, and
// each setting on a line of parchment of its own, its name in bold with a
// few words under it, and its choices as pills, the one taken yellow.
void SettingsBook::draw_in_look(platform::Settings& settings, const std::vector<std::string>& chapters,
                                std::vector<std::string>& changed) {
  const float em = ImGui::GetFontSize();
  // One column, no wider than reads well (as the design has it), in the
  // middle however wide the window: the chapters, and under them the lines.
  const float room = ImGui::GetContentRegionAvail().x;
  const float column = std::min(room, std::floor(em * kLineWidth));
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::floor((room - column) / 2));
  ImGui::BeginChild("column", ImVec2(column, 0), ImGuiChildFlags_NavFlattened,
                    ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  menu::begin_glide(look_, "chapters");
  for (std::size_t i = 0; i < chapters.size(); ++i) {
    // Side by side while there is room.
    if (i != 0) {
      const float width = ImGui::CalcTextSize(i18n::tr(chapters[i].c_str())).x + em * 2.0f;
      ImGui::SameLine();
      if (ImGui::GetContentRegionAvail().x < width) ImGui::NewLine();
    }
    if (menu::ribbon_button(look_, chapters[i].c_str(), i == chapter_, ImVec2(0.0f, std::floor(em * 2.1f)))) chapter_ = i;
  }
  menu::end_glide();
  ImGui::Dummy(ImVec2(0, em * 0.2f));
  // A chapter just chosen fades in, coming from the side of its ribbon:
  // from the right when it is further right than the one before, and down
  // from the row of chapters.
  int from = 0;
  const float shown = menu::switched("chapter shown", static_cast<int>(chapter_), static_cast<int>(chapter_), &from);
  const ImVec2 offset = menu::switched_offset(shown, from, ImVec2(1, 0), ImVec2(0, 1));
  ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + offset.x, ImGui::GetCursorPosY() + offset.y));
  ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * shown);
  ImGui::BeginChild("page", ImVec2(0, 0), ImGuiChildFlags_NavFlattened);
  const std::string& chapter = chapters[chapter_];
  if (chapter == "Picture") draw_recommended(settings, changed);
  std::string group;
  for (const SettingDef& def : settings.definitions()) {
    if (def.chapter != chapter || !settings.shown(def)) continue;
    if (def.group != group) draw_group(group = def.group);
    draw_setting_in_look(settings, def, changed);
  }
  if (chapter == ui::kControlsChapter) {
    controls_.draw(settings, look_, changed, false);
    if (!controls_.hovered_help().empty()) hovered_help_ = controls_.hovered_help();
    draw_screenshot_folder();
  }
  if (chapter == ui::kSoundChapter) {
    draw_music_pack();
    draw_music_folder();
  }
  if (chapter == ui::kVideosChapter) draw_videos_folder();
  if (chapter == ui::kAdvancedChapter) {
    draw_group("Debug keys");
    controls_.draw(settings, look_, changed, true);
    if (!controls_.hovered_help().empty()) hovered_help_ = controls_.hovered_help();
  }
  ImGui::EndChild();
  ImGui::PopStyleVar();
  ImGui::EndChild();
}

namespace {

std::string music_folder_help(const std::filesystem::path& folder) {
  return i18n::trf("Opens the folder the replacement music is read from: Ogg Vorbis files named after the game's "
                   "music (SEQ_MAP1.ogg), and music.ini. The music pack goes there too. It is {0}.",
                   {utf8(folder)});
}

}  // namespace

void SettingsBook::begin_line(const char* label, const std::string& note, bool after_restart) {
  menu::begin_strip(look_);
  // As the game's settings menu has them: the label on the left of the
  // strip, what can be chosen on the right. Where there is not room, the
  // label above.
  const float em = ImGui::GetFontSize();
  const float room = ImGui::GetContentRegionAvail().x;
  line_beside_ = room >= em * 24;
  const float label_width = std::min(room * 0.38f, em * 15);
  if (line_beside_) {
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + label_width - em * 0.5f);
  }
  menu::label(look_, label);
  if (!note.empty() || after_restart) {
    std::string words = note.empty() ? std::string() : i18n::tr(note);
    if (after_restart) words += (words.empty() ? "" : " ") + std::string(i18n::tr(kAfterRestart));
    menu::small_text(look_, words.c_str());
  } else {
    // The room of the few words kept, so that every line is as high as
    // the others.
    ImGui::Dummy(ImVec2(0.0f, em * 0.86f));
  }
  if (line_beside_) {
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    ImGui::SameLine(label_width);
    ImGui::BeginGroup();
  }
}

void SettingsBook::end_line() {
  if (line_beside_) ImGui::EndGroup();
}

void SettingsBook::draw_recommended(platform::Settings& settings, std::vector<std::string>& /*changed*/) {
  if (app_ == nullptr) return;
  ImGui::PushID("recommended");
  const char* help =
      "Sets the picture and graphics settings to those that suit this display and graphics card best: the "
      "window's size, the screens' arrangement, widescreen, the screen filter, anti-aliasing and the frame rate; "
      "the other settings of these two chapters back to their defaults. Full screen stays as it is.";
  if (look_ == nullptr) {
    ImGui::Spacing();
    ImGui::TextUnformatted(i18n::tr("Recommended settings"));
  } else {
    begin_line("Recommended settings", "for this computer", false);
  }
  if (!asking_recommended_) {
    if (menu::action_button(look_, "Apply")) asking_recommended_ = true;
  } else {
    menu::small_text(look_, "Change the picture and graphics settings?");
    if (menu::action_button(look_, "Yes")) {
      asking_recommended_ = false;
      std::vector<std::string> before;
      for (const SettingDef& def : settings.definitions()) before.push_back(settings.value(def.key));
      for (const ui::Recommendation& r : ui::recommended::apply_all(settings, app_->machine()))
        log::info("settings", "recommended: " + r.key + " = " + r.value + " (" + r.why + ")");
      // Set by the program, not chosen: it may set them again (a slow
      // computer). Saved and logged here, not in `changed`, which are the
      // player's; the game follows the settings' revision.
      std::vector<std::string> keys;
      for (std::size_t i = 0; i < settings.definitions().size(); ++i)
        if (settings.value(settings.definitions()[i].key) != before[i]) keys.push_back(settings.definitions()[i].key);
      app_->settings_changed(keys, false);
    }
    ImGui::SameLine();
    if (menu::action_button(look_, "No")) asking_recommended_ = false;
  }
  if (look_ == nullptr) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::Indent();
    ImGui::TextWrapped("%s", i18n::tr(help));
    ImGui::Unindent();
    ImGui::PopStyleColor();
    ImGui::Spacing();
    ImGui::Separator();
  } else {
    end_line();
    if (menu::end_strip(look_)) hovered_help_ = i18n::tr(help);
  }
  ImGui::PopID();
}

void SettingsBook::draw_music_folder() {
  if (music_folder_.empty()) return;
  ImGui::PushID("music_folder");
  if (look_ == nullptr) {
    ImGui::Spacing();
    ImGui::TextUnformatted(i18n::tr("Music folder"));
    if (ImGui::Button(i18n::tr("Open the music folder"))) open_folder(music_folder_);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::Indent();
    ImGui::TextWrapped("%s", music_folder_help(music_folder_).c_str());
    ImGui::Unindent();
    ImGui::PopStyleColor();
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::PopID();
    return;
  }
  begin_line("Music folder", "", false);
  if (menu::action_button(look_, "Open")) open_folder(music_folder_);
  end_line();
  if (menu::end_strip(look_)) hovered_help_ = music_folder_help(music_folder_);
  ImGui::PopID();
}

void SettingsBook::draw_screenshot_folder() {
  if (screenshot_folder_.empty()) return;
  constexpr const char* kHelp =
      "The pictures the Screenshot key takes (F4 unless bound otherwise): PNG files with the date and time in their "
      "names.";
  ImGui::PushID("screenshot_folder");
  if (look_ == nullptr) {
    ImGui::Spacing();
    ImGui::TextUnformatted(i18n::tr("Screenshots"));
    if (ImGui::Button(i18n::tr("Open the screenshots folder"))) open_folder(screenshot_folder_);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::Indent();
    ImGui::TextWrapped("%s", i18n::tr(kHelp));
    ImGui::Unindent();
    ImGui::PopStyleColor();
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::PopID();
    return;
  }
  draw_group("Screenshots");
  begin_line("Screenshots folder", "", false);
  if (menu::action_button(look_, "Open")) open_folder(screenshot_folder_);
  end_line();
  if (menu::end_strip(look_)) hovered_help_ = i18n::tr(kHelp);
  ImGui::PopID();
}

void SettingsBook::draw_videos_folder() {
  if (app_ == nullptr || app_->user_data.empty()) return;
  const std::filesystem::path folder = ClipRecorder::folder_of(app_->user_data);
  const std::string help = i18n::trf("Opens the folder the videos are saved in: {0}.", {utf8(folder)});
  ImGui::PushID("videos_folder");
  if (look_ == nullptr) {
    ImGui::Spacing();
    ImGui::TextUnformatted(i18n::tr("Videos folder"));
    if (ImGui::Button(i18n::tr("Open the videos folder"))) open_folder(folder);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::Indent();
    ImGui::TextWrapped("%s", help.c_str());
    ImGui::Unindent();
    ImGui::PopStyleColor();
    ImGui::PopID();
    return;
  }
  begin_line("Videos folder", "", false);
  if (menu::action_button(look_, "Open")) open_folder(folder);
  end_line();
  if (menu::end_strip(look_)) hovered_help_ = help;
  ImGui::PopID();
}

void SettingsBook::draw_music_pack() {
  if (music_pack_ == nullptr) return;
  MusicDownload& music = *music_pack_;
  const std::optional<std::string> url = ui::download_url(music_link_);
  ImGui::PushID("music_pack");
  if (look_ == nullptr) {
    ImGui::Spacing();
    ImGui::TextUnformatted(i18n::tr("Music pack"));
  } else {
    begin_line("Music pack", "Music of higher quality", false);
  }
  const float em = ImGui::GetFontSize();
  // The button turns into the download's bar, with Stop beside it.
  const bool busy = music.busy();
  menu::Running run;
  run.running = busy;
  run.failed = music.state() == MusicDownload::State::Failed;
  if (busy) {
    char label[96];
    const double megabytes = static_cast<double>(music.received()) / (1024.0 * 1024.0);
    if (music.state() == MusicDownload::State::Downloading)
      std::snprintf(label, sizeof label, i18n::tr("Downloading: %.1f MB"), megabytes);
    else
      std::snprintf(label, sizeof label, "%s", i18n::tr("Unpacking"));
    // How large the pack is, the download does not say: the bar only moves.
    run.text = label;
  }
  if (look_ != nullptr) ImGui::PushFont(look_->gui->outlined_font(), 0.0f);
  const float stop_width = ImGui::CalcTextSize(i18n::tr("Stop")).x +
                           (look_ != nullptr ? em * 1.9f : ImGui::GetStyle().FramePadding.x * 2);
  if (look_ != nullptr) ImGui::PopFont();
  const bool done = music.state() == MusicDownload::State::Done;
  ImGui::BeginDisabled(!busy && (!url || user_data_.empty()));
  const bool start = menu::progress_button(look_, done ? "Download it again###music" : "Download###music", ImVec2(0, 0), run,
                                           -(stop_width + ImGui::GetStyle().ItemSpacing.x + em * 0.6f));
  ImGui::EndDisabled();
  if (start && url) {
    std::string error;
    if (!music.start(*url, std::string(ui::kMusicPackSha256), user_data_, error))
      log::warning("music", "the music pack: " + error);
  }
  if (busy) {
    ImGui::SameLine();
    if (menu::action_button(look_, "Stop##music")) music.stop();
  }
  // What came of it, and what is in the music folder now (counted again
  // once a second, and as soon as a download is done).
  std::string state;
  if (!url) state = i18n::tr("Not available yet");
  else if (music.state() == MusicDownload::State::Done) state = music.result();
  else if (music.state() == MusicDownload::State::Failed)
    state = i18n::trf("The music pack could not be downloaded: {0}.", {music.error()});
  if (!music_folder_.empty() && !music.busy()) {
    const std::uint64_t now = SDL_GetTicks();
    if (music_counted_at_ == 0 || now - music_counted_at_ > 1000 || music.state() != music_counted_state_) {
      music_count_ = ui::music_files(music_folder_);
      music_counted_at_ = now;
      music_counted_state_ = music.state();
    }
    const std::string pieces = music_count_ == 0 ? i18n::tr("no music")
                                                 : i18n::trf(music_count_ == 1 ? "{0} piece" : "{0} pieces",
                                                             {std::to_string(music_count_)});
    state += (state.empty() ? "" : " ") + i18n::trf("In the music folder: {0}.", {pieces});
  }
  if (!state.empty()) menu::small_text(look_, state.c_str());
  const char* help = url ? "Downloads the music pack from Google Drive into the music folder: music of higher "
                           "quality in place of the game's own, from the next start of the game. Replacement "
                           "music switches it off."
                         : "The music pack is not available yet: its link is still to come.";
  if (look_ == nullptr) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::Indent();
    ImGui::TextWrapped("%s", i18n::tr(help));
    ImGui::Unindent();
    ImGui::PopStyleColor();
    ImGui::Spacing();
    ImGui::Separator();
  } else {
    end_line();
    if (menu::end_strip(look_)) hovered_help_ = i18n::tr(help);
  }
  ImGui::PopID();
}

void SettingsBook::draw_setting_in_look(platform::Settings& settings, const SettingDef& def,
                                        std::vector<std::string>& changed) {
  ImGui::PushID(def.key.c_str());
  const auto set = [&](const std::string& value) {
    if (settings.set(def.key, value).ok()) changed.push_back(def.key);
  };
  // Buttons side by side while there is room, then on the next line.
  bool first = true;
  const auto button = [&](const char* text, bool chosen) {
    // As wide as its pill: in the look, padded more, and bold when chosen.
    const float width = look_ != nullptr ? ImGui::CalcTextSize(i18n::tr(text)).x * 1.08f + ImGui::GetFontSize() * 1.6f
                                         : ImGui::CalcTextSize(i18n::tr(text)).x + ImGui::GetStyle().FramePadding.x * 2;
    if (!first) {
      ImGui::SameLine();
      if (ImGui::GetContentRegionAvail().x < width) ImGui::NewLine();
    }
    first = false;
    return menu::choice_button(look_, text, chosen);
  };
  begin_line(def.label.c_str(), def.note, def.after_restart);
  switch (def.kind) {
    case SettingKind::Toggle: {
      const bool on = settings.toggle(def.key);
      menu::begin_glide(look_, "switch", true);
      if (button("On", on) && !on) set("on");
      if (button("Off", !on) && on) set("off");
      menu::end_glide();
      break;
    }
    case SettingKind::Number: {
      const auto editing = numbers_.find(def.key);
      int value = editing != numbers_.end() ? editing->second : static_cast<int>(settings.number(def.key));
      ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 16));
      ImGui::SliderInt("##value", &value, static_cast<int>(def.low), static_cast<int>(def.high), "%d",
                       ImGuiSliderFlags_AlwaysClamp);
      if (ImGui::IsItemActive()) {
        numbers_[def.key] = value;
      } else {
        numbers_.erase(def.key);
        if (value != settings.number(def.key)) set(std::to_string(value));
      }
      break;
    }
    case SettingKind::Choice: {
      const std::string& current = settings.choice(def.key);
      menu::begin_glide(look_, "choices");
      for (const platform::SettingChoice& choice : def.choices)
        if (button(choice.label.c_str(), current == choice.value) && current != choice.value) set(choice.value);
      menu::end_glide();
      break;
    }
    case SettingKind::Text: {
      auto editing = texts_.find(def.key);
      if (editing == texts_.end()) editing = texts_.emplace(def.key, settings.value(def.key)).first;
      char buffer[1024];
      std::snprintf(buffer, sizeof buffer, "%s", editing->second.c_str());
      ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 0.6f);
      if (ImGui::InputText("##value", buffer, sizeof buffer)) editing->second = buffer;
      if (ImGui::IsItemDeactivatedAfterEdit()) {
        if (editing->second != settings.value(def.key)) set(editing->second);
        texts_.erase(def.key);
      } else if (!ImGui::IsItemActive()) {
        texts_.erase(def.key);
      }
      break;
    }
  }
  if (!settings.is_default(def.key)) {
    const char* text = i18n::tr("Back to the default");
    const float width = ImGui::CalcTextSize(text).x * 1.08f + (look_ != nullptr ? ImGui::GetFontSize() * 2.0f
                                                                                 : ImGui::GetStyle().FramePadding.x * 2);
    if (def.kind != SettingKind::Text) {
      ImGui::SameLine();
      if (ImGui::GetContentRegionAvail().x < width) ImGui::NewLine();
    }
    if (menu::action_button(look_, text)) {
      settings.reset(def.key);
      changed.push_back(def.key);
    }
  }
  end_line();
  if (menu::end_strip(look_)) {
    hovered_help_ = i18n::tr(def.help);
    if (def.after_restart) hovered_help_ += i18n::tr(" It takes effect from the next start.");
    if (settings.overridden(def.key))
      hovered_help_ += i18n::trf(" For this run, the command line set it to {0}.", {settings.value(def.key)});
  }
  ImGui::PopID();
}

}  // namespace bd::app
