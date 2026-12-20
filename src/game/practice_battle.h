// Practice battles at the Psynergy training ground (Silver Dawn, with a game
// built by Silver Dusk): once the party has passed the basic training, the
// keeper at the gate asks whether they want the ground again or a battle of
// their own. For one of their own he sets kSetupFlag while he explains;
// Silver Dawn then shows its window, where the player chooses the enemies
// (from those the save has fought), how many of each, their strength, and
// who of the party fights in which order. When the player is ready, the
// keeper sets kFightFlag and starts a battle with group kGroup.
//
// The battle itself is the game's own. When its code (overlay 340, at
// kOverlay) is in memory, this writes the chosen enemies into group kGroup
// and into each chosen enemy's row of the enemy table: level and stats
// times the strength, and a part of the experience (kExperiencePercent
// times the strength). Coins and the item are given only for the first win
// over a kind of enemy at kRewardStrength or more (coins times the
// strength); otherwise none. The party's order is changed for the battle.
// Afterwards, everything changed is put back.
//
// Records, kept beside the save (set_file): for each kind of enemy the
// highest strength it was beaten at and whether its reward was given, and
// for each choice of enemies and strength the quickest win (in frames).
//
// The addresses are those of the European release (game code BO5P, ROM
// version 0); for another, nothing is done.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <mutex>
#include <utility>
#include <string>
#include <vector>

#include "game/battle_enemies.h"
#include "game/opening_skip.h"

namespace bd::game {

struct PracticeSetup {
  struct Enemy {
    std::uint32_t id = 0;  // The enemy's number in the game's enemy table.
    int count = 1;         // 1 to kMostOfOne.
  };
  std::vector<Enemy> enemies;  // Up to kSlots, kMostEnemies in all.
  int strength = 100;          // Percent of the enemies' level and stats.
  std::vector<int> party;      // Character numbers (0 to 7), in their order; up to 4.
};

class PracticeBattle {
 public:
  static constexpr std::uint32_t kGameCodeAddress = 0x027FFE0C, kGameCode = 0x50354F42;  // "BO5P".
  static constexpr std::uint32_t kVersionWord = 0x027FFE1C;

  static constexpr std::uint32_t kFlags = 0x0207BD0C;
  static constexpr std::uint32_t kSetupFlag = 0x1DF0, kFightFlag = 0x1DF1;
  static constexpr std::uint32_t kPartyOrder = 0x0207DDF2;  // Eight character numbers, 0xFF for none.

  // The battle code's overlay and its tables in it.
  static constexpr std::uint32_t kOverlay = 0x02170BA0;
  static constexpr std::uint32_t kGroups = kOverlay + 0x386C, kGroupSize = 24, kGroup = 502;
  static constexpr std::uint32_t kEnemies = kOverlay + 0x67AC, kEnemySize = 88;
  static constexpr std::uint32_t kFirstEnemy = 11, kEnemyCount = 220;
  static constexpr std::uint32_t kNoEnemy = 11;  // A group's empty slot.
  static constexpr std::uint32_t kFallbackEnemy = 12;  // Of the game's first group.
  static constexpr int kSlots = 5, kMostOfOne = 3, kMostEnemies = 5;
  static constexpr int kLeastStrength = 25, kMostStrength = 400;
  static constexpr int kExperiencePercent = 25, kRewardStrength = 200;
  // Waiting for the battle once the keeper has started it.
  static constexpr int kMostWaitFrames = 60 * 20;

  // Once a frame, before the game's next one. `on_field`: whether the field
  // is shown (not a battle); `enemies`: the battle's enemies as read now.
  void frame(GuestMemory& memory, bool on_field, const std::vector<BattleEnemy>& enemies);

  // The records' file (read now, written when they change).
  void set_file(std::filesystem::path file);
  struct Records {
    std::map<std::uint32_t, int> beaten;    // Enemy -> highest strength beaten at.
    std::map<std::uint32_t, bool> rewarded;  // Enemy -> its reward was given.
    std::map<std::string, std::uint64_t> fastest;  // key() -> frames of the quickest win.
  };
  Records records() const;
  // A choice's name in the records: its enemies and counts, and strength.
  static std::string key(const PracticeSetup& setup);

  // Whether the keeper waits for the choice (the window is to be shown); it
  // turns true once each time he asks.
  bool take_asking();
  bool asking() const;

  void set(PracticeSetup setup);
  PracticeSetup setup() const;

  // What happened, for the log (empty: nothing new).
  std::string take_note();

  // The setup checked: at most kSlots enemies, kMostEnemies in all, counts
  // and strength within their bounds, the party without repeats.
  static PracticeSetup checked(PracticeSetup setup);

 private:
  enum class State { Idle, Waiting, Patched, Fighting };
  struct Saved {
    std::uint32_t address;
    std::vector<std::uint32_t> words;
  };
  static bool flag(const GuestMemory& memory, std::uint32_t n);
  static void set_flag(GuestMemory& memory, std::uint32_t n, bool on);
  bool overlay_ready(const GuestMemory& memory, const PracticeSetup& setup) const;
  void save(GuestMemory& memory, std::uint32_t address, std::uint32_t words);
  void restore(GuestMemory& memory);
  void patch(GuestMemory& memory, const PracticeSetup& setup);
  void set_party(GuestMemory& memory, const PracticeSetup& setup);
  void put_party_back(GuestMemory& memory);

  void write_records() const;  // With mutex_ held.
  void won(const PracticeSetup& setup, std::uint64_t frames);

  mutable std::mutex mutex_;
  std::filesystem::path file_;
  Records records_;
  PracticeSetup fighting_;  // The choice of the battle on now.
  std::uint64_t frames_ = 0;
  bool all_down_ = false;
  PracticeSetup setup_;
  bool asking_ = false, asked_ = false;
  std::string note_;

  State state_ = State::Idle;
  int waited_ = 0;
  std::vector<Saved> saved_;
  bool party_saved_ = false;
  std::uint8_t party_[8] = {};
};

}  // namespace bd::game
