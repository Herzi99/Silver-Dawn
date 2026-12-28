// The settings book: one chapter of settings to a page, with the chapters
// as tabs above it (or listed beside it, in ImGui's own look). Made
// entirely from the settings' descriptions (ui/game_settings.h), so a new
// setting needs no work here. Each setting is a line: its label, a few
// words under it (SettingDef::note) and a mark when it takes effect only
// from the next start, then what can be chosen; its help shows in the
// message bar while it is pointed at.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "app/controls_page.h"
#include "app/menu_widgets.h"
#include "app/music_download.h"
#include "platform/settings.h"

namespace bd::app {

struct App;

class SettingsBook {
 public:
  // In the launcher's look, the widest the settings' lines get, in the
  // font's size: about 1000 pixels at a scale of 1.
  static constexpr float kLineWidth = 62.0f;
  // Draws the book in the space left in the current ImGui window. Returns
  // the keys the player changed this frame; they are already set.
  // `advanced`: whether the Advanced chapter is shown (the game's menu may
  // leave it to the launcher).
  std::vector<std::string> draw(platform::Settings& settings, bool advanced = true);
  // Drawn in the look of the game's settings menu from now on (each setting
  // on a strip of parchment, its help in the message bar), or ImGui's own
  // with null. `look` must outlive its use here.
  void set_look(const menu::Look* look) { look_ = look; }
  // Where the Picture chapter's Recommended settings button finds what they
  // go by (null: not offered).
  void set_app(App* app) { app_ = app; }
  // In the game's look: the help of the setting under the pointer, for the
  // message bar; empty when there is none.
  // Opens the book on its chapter `chapter` (counting from 0), as if chosen.
  void set_chapter(std::size_t chapter) {
    chapter_ = chapter;
    chapter_changed_ = true;
  }
  const std::string& hovered_help() const { return hovered_help_; }
  // Whether the Controls page waits for a key or controller button to bind:
  // Escape and the like are then for it.
  bool waiting_for_input() const { return controls_.waiting(); }
  // The music folder, which the Sound chapter has a button to open (none
  // if empty).
  void set_music_folder(std::filesystem::path folder) { music_folder_ = std::move(folder); }
  // Where the Screenshot hotkey keeps its pictures: opened from the Controls
  // chapter. Empty: not offered.
  void set_screenshot_folder(std::filesystem::path folder) { screenshot_folder_ = std::move(folder); }
  // The music pack's download, which the Sound chapter then offers: from
  // `link` (ui::download_url's form is made from it) into the music folder
  // of `user_data`. `download` must outlive its use here; null: not offered.
  void set_music_pack(MusicDownload* download, std::string link, std::filesystem::path user_data) {
    music_pack_ = download;
    music_link_ = std::move(link);
    user_data_ = std::move(user_data);
  }

 private:
  void draw_setting(platform::Settings& settings, const platform::SettingDef& def, std::vector<std::string>& changed);
  void draw_setting_in_look(platform::Settings& settings, const platform::SettingDef& def,
                            std::vector<std::string>& changed);
  void draw_in_look(platform::Settings& settings, const std::vector<std::string>& chapters,
                    std::vector<std::string>& changed);
  // The Sound chapter's last entries: the music pack's download, and the
  // music folder with a button that opens it.
  void draw_music_pack();
  void draw_music_folder();
  void draw_screenshot_folder();
  // The Videos chapter's last line: the videos folder, opened.
  void draw_videos_folder();
  // At the top of the Picture chapter: the recommended settings for the
  // picture and the graphics (ui::recommended::apply_all), after asking.
  void draw_recommended(platform::Settings& settings, std::vector<std::string>& changed);
  // A heading over the settings of a group, or over the debug keys.
  void draw_group(const std::string& group);
  // The label of a line, the few words under it and the mark of a setting
  // that takes effect from the next start, on the left of its strip; then
  // what goes on the right, which ends with end_line().
  void begin_line(const char* label, const std::string& note, bool after_restart);
  void end_line();
  // The chapters: the settings', with Controls after Game, without
  // Advanced unless `advanced`.
  static std::vector<std::string> chapters_of(const platform::Settings& settings, bool advanced);

  const menu::Look* look_ = nullptr;
  App* app_ = nullptr;
  bool asking_recommended_ = false;  // Recommended settings: Yes or No shown.
  std::string hovered_help_;
  std::filesystem::path music_folder_;
  std::filesystem::path screenshot_folder_;
  MusicDownload* music_pack_ = nullptr;
  std::string music_link_;
  std::filesystem::path user_data_;
  std::size_t music_count_ = 0;          // The pieces in the music folder, as last counted,
  std::uint64_t music_counted_at_ = 0;   // when (SDL's ticks),
  MusicDownload::State music_counted_state_ = MusicDownload::State::Idle;  // and the download's state then.
  bool line_beside_ = false;             // The line's label is beside what is chosen.

  std::size_t chapter_ = 0;
  // The chapter was chosen in the index: the tabs, when shown, follow.
  bool chapter_changed_ = true;
  // A value being edited (a slider being dragged, text being typed): set
  // once the editing ends.
  std::map<std::string, int> numbers_;
  std::map<std::string, std::string> texts_;
  ControlsPage controls_;
};

}  // namespace bd::app
