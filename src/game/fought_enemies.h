// The enemies a save has fought, for the training ground's own battles (one
// may only choose enemies one has met). Each battle's enemies are looked at
// while it runs (BattleEnemies); a new one is written to a small file next
// to the save, one line each: its number in the game's enemy table, a tab,
// its name.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "game/battle_enemies.h"

namespace bd::game {

class FoughtEnemies {
 public:
  // The file, read at once (missing: none fought yet).
  void open(std::filesystem::path file);
  // A battle's enemies now: new ones are kept and written out.
  void saw(const std::vector<BattleEnemy>& enemies);
  // Number -> name, of every enemy fought.
  std::map<std::uint32_t, std::string> all() const;
  const std::filesystem::path& file() const { return file_; }

 private:
  void write() const;
  mutable std::mutex mutex_;
  std::filesystem::path file_;
  std::map<std::uint32_t, std::string> known_;
};

}  // namespace bd::game
