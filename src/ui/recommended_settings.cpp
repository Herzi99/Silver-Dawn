#include "ui/recommended_settings.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <string_view>

#include "gfx/screen_layout.h"
#include "nds/wide_aspect.h"
#include "ui/game_settings.h"

namespace bd::ui::recommended {

namespace {

// The defaults of earlier versions: a setting still at one of them was not
// changed by the player either.
struct Earlier {
  std::string_view key, value;
};
constexpr Earlier kEarlierDefaults[] = {
    // Up to the smooth pixel art, the recommended settings and Automatic
    // widescreen (Silver Dawn).
    {key::kArrangement, "main_screen"}, {key::kScaling, "whole"},
    {key::kAntiAliasing, "off"}, {key::kWidescreen, "off"},
    // Only where Screen is the default (kScreenFrameRateByDefault); else
    // Original is the default still, and nothing changes.
    {key::kFrameRate, "original"},
};

std::vector<std::string> set_by_program(const platform::Settings& settings) {
  std::vector<std::string> keys;
  const std::string list = settings.value(key::kSetByProgram);
  std::size_t at = 0;
  while (at < list.size()) {
    const std::size_t comma = std::min(list.find(',', at), list.size());
    if (comma > at) keys.push_back(list.substr(at, comma - at));
    at = comma + 1;
  }
  return keys;
}

void keep_set_by_program(platform::Settings& settings, const std::vector<std::string>& keys) {
  std::string list;
  for (const std::string& k : keys) list += (list.empty() ? "" : ",") + k;
  if (list != settings.value(key::kSetByProgram)) (void)settings.set(key::kSetByProgram, list);
}

void mark_set_by_program(platform::Settings& settings, std::string_view k) {
  std::vector<std::string> keys = set_by_program(settings);
  if (std::find(keys.begin(), keys.end(), k) == keys.end()) keys.emplace_back(k);
  keep_set_by_program(settings, keys);
}

std::string text(const char* format, double a, double b = 0) {
  char out[160];
  std::snprintf(out, sizeof out, format, a, b);
  return out;
}

// The widest of widescreen's shapes no wider than `room` (a width to a
// height of 1) allows, a twentieth more allowed: "off" for none.
std::string widest_within(double room) {
  std::string best = "off";
  double best_aspect = 4.0 / 3.0;
  for (const nds::WideAspect a : {nds::kWide16x10, nds::kWide16x9, nds::kWide21x9}) {
    const double aspect = a.ds_width() / gfx::kScreenHeight;
    if (aspect <= room * 1.05 && aspect > best_aspect) {
      best = std::string(a.name());
      best_aspect = aspect;
    }
  }
  return best;
}

// The light profile's values, before they are compared with the settings
// (light_profile()); for a handheld, for_machine() takes them as they are.
std::vector<Recommendation> light_values(const Machine& machine) {
  const bool software_device = machine.device_type == "cpu" || machine.device_type == "virtual";
  const bool small = machine.vram_bytes != 0 && machine.vram_bytes < (1ull << 30);
  std::vector<Recommendation> out;
  if (software_device || small)
    out.push_back({std::string(key::k3DResolution), "1",
                   software_device ? "light: the graphics device is a program on the processor"
                                   : "light: a graphics device with less than 1 GB"});
  else
    out.push_back({std::string(key::k3DResolution), "2", "light: the 3D at twice the DS's resolution"});
  out.push_back({std::string(key::kAntiAliasing), "off", "light: no MSAA"});
  out.push_back({std::string(key::kFrameRate), "original", "light: the 3D at the game's own rate"});
  out.push_back({std::string(key::kWorkerThreads), "auto", "light: the game and its pictures on threads of their own"});
  return out;
}

void replace(std::vector<Recommendation>& out, Recommendation r) {
  out.erase(std::remove_if(out.begin(), out.end(), [&](const Recommendation& o) { return o.key == r.key; }), out.end());
  out.push_back(std::move(r));
}

std::string trimmed_lower(std::string_view text) {
  std::string out;
  // Without the spaces and the ends of lines around it.
  std::size_t a = 0, b = text.size();
  while (a < b && static_cast<unsigned char>(text[a]) <= ' ') ++a;
  while (b > a && static_cast<unsigned char>(text[b - 1]) <= ' ') --b;
  for (std::size_t i = a; i < b; ++i) out += static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
  return out;
}

}  // namespace

std::vector<Recommendation> light_profile(const Machine& machine, const platform::Settings& settings) {
  std::vector<Recommendation> out;
  for (const Recommendation& r : light_values(machine)) {
    const std::string now = settings.value(r.key);
    if (now == r.value) continue;
    // Never more than is in use: a lower 3D resolution chosen stays, and
    // worker threads already on stay as they are.
    if (r.key == key::k3DResolution && now != "auto" && std::atoi(now.c_str()) <= std::atoi(r.value.c_str())) continue;
    if (r.key == key::kWorkerThreads && now != "off") continue;
    out.push_back(r);
  }
  return out;
}

bool programs(const platform::Settings& settings, std::string_view k) {
  if (settings.overridden(k)) return false;
  if (settings.is_default(k)) return true;
  const std::string now = settings.value(k);
  for (const Earlier& e : kEarlierDefaults)
    if (e.key == k && e.value == now) return true;
  const std::vector<std::string> keys = set_by_program(settings);
  return std::find(keys.begin(), keys.end(), k) != keys.end();
}

void chosen_by_player(platform::Settings& settings, const std::vector<std::string>& keys) {
  std::vector<std::string> mine = set_by_program(settings);
  const std::size_t before = mine.size();
  for (const std::string& k : keys) mine.erase(std::remove(mine.begin(), mine.end(), k), mine.end());
  if (mine.size() != before) keep_set_by_program(settings, mine);
}

std::vector<Recommendation> for_machine(const Machine& machine, const platform::Settings& settings) {
  std::vector<Recommendation> out;
  const bool hardware = machine.graphics_hardware && settings.choice(key::k3DDrawing) == "hardware";
  const bool software_device = machine.device_type == "cpu" || machine.device_type == "virtual";
  const double aspect = machine.display_width > 0 && machine.display_height > 0
                            ? static_cast<double>(machine.display_width) / machine.display_height
                            : 0;
  if (aspect > 0) {
    // A wide display: the touch screen at the full height on the right, the
    // top screen in a column at its left, nothing over the other; else the
    // touch screen large, the top screen small over it (but where the touch
    // screen is 2D only: gfx::LayoutOptions::bottom_2d).
    const bool column = aspect >= 1.5;
    const std::string arrangement = column ? "side_column" : "main_screen";
    out.push_back({std::string(key::kArrangement), arrangement,
                   text("the display is %.2f to 1", aspect) + (column ? ", wide enough for the column" : "")});
    // Widescreen: as wide as the room the touch screen has, beside the
    // column or alone.
    std::string wide = "off";
    if (hardware) {
      const double room = column ? aspect - gfx::kScreenWidth * gfx::kSideColumnShare / gfx::kScreenHeight : aspect;
      wide = widest_within(room);
      // Where widescreen can fill the window by itself (Automatic), that:
      // as wide as the window lets it be; the window's size is then reckoned
      // with the shape that fits the display.
      const platform::SettingDef* def = settings.find(key::kWidescreen);
      const bool automatic = def != nullptr && std::any_of(def->choices.begin(), def->choices.end(),
                                                           [](const platform::SettingChoice& c) { return c.value == "auto"; });
      const std::string value = automatic ? "auto" : wide;
      out.push_back({std::string(key::kWidescreen), value,
                     text("the touch screen has room for %.2f to 1", room) +
                         (value == "auto" ? ", filled by Automatic" : "")});
      out.push_back({std::string(key::kWidescreenHud), "wide", "the HUD at the wide screen's edges"});
    }
    // The screens fill the window at any size: smooth pixel art and sharp
    // pixels with smooth edges look the same at any scale.
    out.push_back({std::string(key::kScaling), "fill", "the smooth filter scales to any size"});
    // The window: as large as fits the display with a little to spare, in
    // whole times the DS's size.
    gfx::LayoutOptions layout = layout_options(settings);
    layout.arrangement = column ? gfx::Arrangement::SideColumn : gfx::Arrangement::MainScreen;
    layout.wide_width = nds::wide_aspect_named(wide).ds_width();
    layout.wide_screen = wide == "off" ? -1 : 1;
    layout.gap = 0;
    const gfx::Point one = gfx::window_size(1, layout);
    const int scale = std::clamp(static_cast<int>(std::floor(std::min(0.9 * machine.display_width / one.x,
                                                                      0.85 * machine.display_height / one.y))),
                                 1, 8);
    out.push_back({std::string(key::kScale), std::to_string(scale),
                   text("a window %.0f by %.0f fits the display", one.x * scale, one.y * scale)});
  }
  if (hardware) {
    // MSAA: 4x, the smooth edges for little; 2x on a graphics device that
    // shares the computer's memory or has little of its own; none on one
    // that is a program (llvmpipe).
    int want = 4;
    std::string why = "the graphics device draws 4x";
    if (software_device) {
      want = 1;
      why = "the graphics device is a program on the processor";
    } else if (machine.device_type == "integrated") {
      want = 2;
      why = "an integrated graphics device";
    } else if (machine.vram_bytes != 0 && machine.vram_bytes < (2ull << 30)) {
      want = 2;
      why = "a graphics device with less than 2 GB";
    }
    int samples = 1;
    for (const int n : {2, 4, 8})
      if (n <= want && n <= machine.most_msaa) samples = n;
    if (samples < want && want > 1) why += text(", which takes at most %.0fx", machine.most_msaa);
    out.push_back({std::string(key::kAntiAliasing), samples == 1 ? "off" : "msaa" + std::to_string(samples), why});
    // As smooth as the display, where each picture waits for it; else as
    // the game draws them. Only with kScreenFrameRateByDefault (the 3D
    // between the game's pictures still makes figures' textures flicker).
    if (kScreenFrameRateByDefault) {
      if (settings.toggle(key::kVsync) && !software_device)
        out.push_back({std::string(key::kFrameRate), "screen", "vsync: as many pictures as the display shows"});
      else
        out.push_back({std::string(key::kFrameRate), "original",
                       software_device ? "the graphics device is a program on the processor" : "no vsync"});
    }
  }
  if (!machine.handheld.empty()) {
    // A handheld (Machine::handheld): the light profile, and full screen at
    // the panel's own resolution.
    for (Recommendation r : light_values(machine)) {
      r.why = machine.handheld + ", " + r.why;
      replace(out, std::move(r));
    }
    replace(out, {std::string(key::kFullscreen), "on", machine.handheld + ": full screen on its own panel"});
  }
  return out;
}

bool due(const platform::Settings& settings) { return settings.number(key::kRecommended) < kVersion; }

std::vector<Recommendation> apply_at_start(platform::Settings& settings, const Machine& machine, bool fresh) {
  std::vector<Recommendation> changed;
  const long long was = settings.number(key::kRecommended);
  // A 3D resolution StepDown lowered (in the program's list, not the
  // default): To fit the window again, once (kResolution3dBackVersion).
  if (was < kResolution3dBackVersion && !settings.overridden(key::k3DResolution) &&
      !settings.is_default(key::k3DResolution)) {
    const std::vector<std::string> mine = set_by_program(settings);
    if (std::find(mine.begin(), mine.end(), key::k3DResolution) != mine.end()) {
      const std::string lowered = settings.value(key::k3DResolution);
      settings.reset(key::k3DResolution);
      changed.push_back({std::string(key::k3DResolution), settings.value(key::k3DResolution),
                         "To fit the window again, in place of " + lowered + "x, which the program had set"});
    }
  }
  // The recommendations themselves are as at the version before: nothing
  // else taken anew (a setting StepDown lowered stays lowered).
  if (was >= kRecommendationsVersion) {
    // A handheld: its lighter recommendations, once, for the settings still
    // as the program had them (kHandheldVersion).
    if (was < kHandheldVersion && !machine.handheld.empty()) {
      const std::vector<Recommendation> light = light_values(machine);
      for (const Recommendation& r : for_machine(machine, settings)) {
        const bool handheld_key = r.key == key::kFullscreen ||
                                  std::any_of(light.begin(), light.end(), [&](const Recommendation& l) { return l.key == r.key; });
        if (!handheld_key || !programs(settings, r.key) || settings.value(r.key) == r.value) continue;
        if (settings.set(r.key, r.value).ok()) {
          changed.push_back({r.key, r.value, r.why});
          mark_set_by_program(settings, r.key);
        }
      }
    }
    if (!settings.overridden(key::kRecommended)) (void)settings.set(key::kRecommended, std::to_string(kVersion));
    return changed;
  }
  const auto note = [&](std::string_view k, const std::string& why) {
    changed.erase(std::remove_if(changed.begin(), changed.end(), [&](const Recommendation& r) { return r.key == k; }),
                  changed.end());
    changed.push_back({std::string(k), settings.value(k), why});
    // Set by the program: it may set it again (a slow computer) until the
    // player does.
    mark_set_by_program(settings, k);
  };
  // The new defaults: for each setting still at the default it had before
  // (the file keeps every value, so that is the sign of one never changed).
  for (const Earlier& e : kEarlierDefaults) {
    const platform::SettingDef* def = settings.find(e.key);
    if (def == nullptr || settings.overridden(e.key) || def->default_value == e.value || settings.value(e.key) != e.value)
      continue;
    settings.reset(e.key);
    note(e.key, "the new default, in place of " + std::string(e.value));
  }
  // Widescreen Automatic fills the window at least as well as a fixed
  // shape wherever the touch screen is the large one: taken once in place
  // of 16:9, 16:10 or 21:9 there too.
  const std::string arrangement = settings.value(key::kArrangement);
  const std::string shape = settings.value(key::kWidescreen);
  if (!settings.overridden(key::kWidescreen) && (shape == "16:9" || shape == "16:10" || shape == "21:9") &&
      (arrangement == "side_column" || arrangement == "main_screen" || arrangement == "bottom_only") &&
      settings.set(key::kWidescreen, "auto").ok())
    note(key::kWidescreen, "Automatic fills the window at least as well as " + shape);
  for (const Recommendation& r : for_machine(machine, settings)) {
    if (!programs(settings, r.key) || settings.value(r.key) == r.value) continue;
    if (settings.set(r.key, r.value).ok()) note(r.key, r.why);
  }
  // Once for everybody: full screen and the side column (see
  // kFullScreenColumnVersion), not left to the program afterwards.
  if (settings.number(key::kRecommended) < kFullScreenColumnVersion) {
    const auto once = [&](std::string_view k, std::string_view value, const std::string& why) {
      if (settings.overridden(k) || settings.value(k) == value || !settings.set(k, std::string(value)).ok()) return;
      changed.erase(std::remove_if(changed.begin(), changed.end(), [&](const Recommendation& r) { return r.key == k; }),
                    changed.end());
      changed.push_back({std::string(k), std::string(value), why});
    };
    // Not at the very first start on a desktop: the first start's page asks
    // (a window is what it suggests there).
    if (!fresh || !machine.handheld.empty()) once(key::kFullscreen, "on", "full screen for everybody, once");
    else if (programs(settings, key::kFullscreen)) once(key::kFullscreen, "off", "a window at the first start on a desktop");
    // On a display too narrow for the column (4:3, 5:4), its own
    // recommendation stays.
    const bool narrow = machine.display_width > 0 && machine.display_height > 0 &&
                        static_cast<double>(machine.display_width) / machine.display_height < 1.5;
    if (!narrow) once(key::kArrangement, "side_column", "the side column for everybody, once");
  }
  if (!settings.overridden(key::kRecommended)) (void)settings.set(key::kRecommended, std::to_string(kVersion));
  return changed;
}

std::vector<Recommendation> apply_all(platform::Settings& settings, const Machine& machine) {
  for (const platform::SettingDef& def : settings.definitions())
    if ((def.chapter == "Picture" || def.chapter == "Graphics") && def.key != key::kFullscreen) settings.reset(def.key);
  std::vector<Recommendation> changed;
  for (const Recommendation& r : for_machine(machine, settings)) {
    // Full screen stays as it is (F11 switches it).
    if (r.key == key::kFullscreen || settings.value(r.key) == r.value) continue;
    if (settings.set(r.key, r.value).ok()) {
      changed.push_back(r);
      mark_set_by_program(settings, r.key);
    }
  }
  return changed;
}

std::vector<Recommendation> StepDown::second(platform::Settings& settings, double frames, int scale) {
  std::vector<Recommendation> changed;
  if (settle_ > 0) {
    --settle_;
    return changed;
  }
  // A lowered resolution, judged over the seconds after it settled.
  if (judging_) {
    judged_frames_ += frames;
    if (++judged_seconds_ < kSlowSeconds) return changed;
    judging_ = false;
    const double after = judged_frames_ / judged_seconds_;
    if (after < kSlowBelow && after < frames_before_ + kHelped && programs(settings, key::k3DResolution) &&
        settings.value(key::k3DResolution) == lowered_to_ && settings.set(key::k3DResolution, before_).ok()) {
      mark_set_by_program(settings, key::k3DResolution);
      resolution_done_ = true;
      changed.push_back({std::string(key::k3DResolution), before_,
                         text("the lower 3D resolution did not make the game faster (%.1f frames a second before, "
                              "%.1f after): taken back",
                              frames_before_, after)});
      settle_ = kSettleSeconds;
      skip();
      return changed;
    }
  }
  if (frames < kSlowBelow) {
    ++slow_;
    slow_frames_ += frames;
  } else {
    skip();
  }
  if (slow_ < kSlowSeconds) return changed;
  const double slow_mean = slow_frames_ / slow_;
  skip();
  const std::string why = text("the game ran at %.0f frames a second", frames);
  const auto lower = [&](std::string_view k, const std::string& value, const std::string& reason) {
    if (!programs(settings, k) || settings.value(k) == value || !settings.set(k, value).ok()) return;
    mark_set_by_program(settings, k);
    changed.push_back({std::string(k), value, reason});
  };
  // First the extras.
  lower(key::kFrameRate, "original", why + ": the 3D at the game's own rate");
  lower(key::kAntiAliasing, "off", why + ": no MSAA");
  if (changed.empty() && !resolution_done_ && programs(settings, key::k3DResolution)) {
    // Then the resolution, a step at a time, down to 2x; each step judged
    // (above), and taken back where it did not help.
    const std::string now = settings.value(key::k3DResolution);
    const int in_use = now == "auto" ? scale : std::atoi(now.c_str());
    const int next = now == "auto" ? std::min(in_use - 1, 3) : in_use - 1;
    if (next >= 2) lower(key::k3DResolution, std::to_string(next), why + text(": 3D at %.0fx", next));
    if (!changed.empty()) {
      judging_ = true;
      before_ = now;
      lowered_to_ = std::to_string(next);
      frames_before_ = slow_mean;
      judged_frames_ = 0;
      judged_seconds_ = 0;
    }
  }
  if (!changed.empty()) settle_ = kSettleSeconds;
  return changed;
}

Quality suggested_quality(const Machine& machine) {
  const bool software_device = machine.device_type == "cpu" || machine.device_type == "virtual";
  if (!machine.handheld.empty() || software_device || !machine.graphics_hardware ||
      (machine.vram_bytes != 0 && machine.vram_bytes < (1ull << 30)))
    return Quality::Fast;
  if (machine.device_type == "integrated" || (machine.vram_bytes != 0 && machine.vram_bytes < (2ull << 30)))
    return Quality::Balanced;
  return Quality::Beautiful;
}

bool suggested_full_screen(const Machine& machine) { return !machine.handheld.empty(); }

std::vector<Recommendation> apply_quality(platform::Settings& settings, const Machine& machine, Quality quality) {
  std::vector<Recommendation> want;
  if (quality == Quality::Fast) {
    want = light_values(machine);
  } else {
    // The recommendations of a computer that is no handheld: the costly
    // ones as for_machine() has them, the 3D to fit the window.
    Machine desktop = machine;
    desktop.handheld.clear();
    want.push_back({std::string(key::k3DResolution), "auto", "the 3D to fit the window"});
    want.push_back({std::string(key::kWorkerThreads), "auto", "the game and its pictures on threads of their own"});
    for (const Recommendation& r : for_machine(desktop, settings))
      if (r.key == key::kAntiAliasing || r.key == key::kFrameRate) replace(want, r);
    if (quality == Quality::Balanced) {
      replace(want, {std::string(key::k3DResolution), "3", "balanced: the 3D at most 3x"});
      for (Recommendation& r : want)
        if (r.key == key::kAntiAliasing && (r.value == "msaa4" || r.value == "msaa8")) r = {r.key, "msaa2", "balanced: MSAA 2x"};
      replace(want, {std::string(key::kFrameRate), "original", "balanced: the 3D at the game's own rate"});
    }
  }
  std::vector<Recommendation> changed;
  for (const Recommendation& r : want) {
    if (settings.overridden(r.key) || settings.value(r.key) == r.value || !settings.set(r.key, r.value).ok()) continue;
    mark_set_by_program(settings, r.key);
    changed.push_back(r);
  }
  return changed;
}

std::vector<Recommendation> apply_first_start(platform::Settings& settings, const Machine& machine, bool full_screen,
                                              Quality quality) {
  std::vector<Recommendation> changed;
  const std::string value = full_screen ? "on" : "off";
  if (!settings.overridden(key::kFullscreen) && settings.value(key::kFullscreen) != value &&
      settings.set(key::kFullscreen, value).ok())
    changed.push_back({std::string(key::kFullscreen), value, "chosen at the first start"});
  for (Recommendation& r : apply_quality(settings, machine, quality)) changed.push_back(std::move(r));
  return changed;
}

bool SlowHint::second(double frames, bool counts) {
  ++run_seconds_;
  if (given_ || !counts || run_seconds_ <= kWarmUpSeconds) return false;
  window_.push_back(frames);
  if (window_.size() > static_cast<std::size_t>(kWindowSeconds)) window_.erase(window_.begin());
  if (window_.size() < static_cast<std::size_t>(kWindowSeconds)) return false;
  double sum = 0;
  for (const double f : window_) sum += f;
  if (sum / kWindowSeconds >= kSlowBelow) return false;
  given_ = true;
  return true;
}

void SlowHintButtons::show(bool can_take, bool asking) {
  can_take_ = can_take;
  asking_ = asking && can_take;
  // The focus on the first: the lighter settings, or Yes.
  focus_ = 0;
}

std::vector<SlowHintButtons::Button> SlowHintButtons::buttons() const {
  if (asking_) return {Button::Yes, Button::No};
  if (can_take_) return {Button::Take, Button::Close};
  return {Button::Close};
}

SlowHintButtons::Button SlowHintButtons::focused() const {
  const std::vector<Button> shown = buttons();
  return shown[std::min(focus_, shown.size() - 1)];
}

SlowHintButtons::Outcome SlowHintButtons::key(Key key) {
  const std::size_t count = buttons().size();
  switch (key) {
    // The buttons stand in a row: up and down move along it too, and the
    // focus stops at its ends.
    case Key::Left:
    case Key::Up:
      if (focus_ > 0) --focus_;
      return Outcome::None;
    case Key::Right:
    case Key::Down:
      if (focus_ + 1 < count) ++focus_;
      return Outcome::None;
    case Key::Confirm: return press(focused());
    case Key::Back: return press(asking_ ? Button::No : Button::Close);
  }
  return Outcome::None;
}

SlowHintButtons::Outcome SlowHintButtons::press(Button button) {
  switch (button) {
    case Button::Take:
      if (!can_take_ || asking_) return Outcome::None;
      asking_ = true;
      focus_ = 0;
      return Outcome::Asking;
    case Button::Yes:
      if (!asking_) return Outcome::None;
      asking_ = false;
      return Outcome::Take;
    case Button::No:
    case Button::Close:
      asking_ = false;
      return Outcome::Closed;
  }
  return Outcome::None;
}

}  // namespace bd::ui::recommended

namespace bd::ui {

std::string handheld_name(std::string_view product_text, std::string_view maker_text) {
  const std::string product = recommended::trimmed_lower(product_text), maker = recommended::trimmed_lower(maker_text);
  const auto starts = [&](std::string_view prefix) { return product.rfind(prefix, 0) == 0; };
  // Valve: the first Steam Deck (LCD) and the one with an OLED screen.
  if (product == "jupiter" || product == "galileo") return "Steam Deck";
  // ASUS: the ROG Ally (RC71L), the Ally X (RC72LA), the ROG Xbox Ally and
  // Ally X (RC73...); the model is in the name ("ROG Ally RC71L_RC71L").
  const auto has = [&](std::string_view part) { return product.find(part) != std::string::npos; };
  if (has("rc72la")) return "ROG Ally X";
  if (has("rc71l")) return "ROG Ally";
  if (has("rc73")) return "ROG Xbox Ally";
  // Lenovo names its machines by type: the Legion Go (83E1), the Legion Go 2
  // (83N0, 83N1) and the Legion Go S (83L3, 83N6, 83Q2, 83Q3).
  if (starts("83e1")) return "Legion Go";
  if (starts("83n0") || starts("83n1")) return "Legion Go 2";
  if (starts("83l3") || starts("83n6") || starts("83q2") || starts("83q3")) return "Legion Go S";
  // MSI: "Claw A1M", "Claw 7 AI+ A2VM", "Claw 8 AI+ A2VM" and their kin.
  if (starts("claw") && (maker.empty() || maker.find("micro-star") != std::string::npos || maker.find("msi") != std::string::npos))
    return "MSI Claw";
  return {};
}

}  // namespace bd::ui
