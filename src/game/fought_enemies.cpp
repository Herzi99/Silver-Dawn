#include "game/fought_enemies.h"

#include <fstream>
#include <sstream>
#include <system_error>

namespace bd::game {

void FoughtEnemies::open(std::filesystem::path file) {
  const std::lock_guard<std::mutex> lock(mutex_);
  file_ = std::move(file);
  known_.clear();
  std::ifstream in(file_);
  std::string line;
  while (std::getline(in, line)) {
    const std::size_t tab = line.find('\t');
    if (tab == std::string::npos) continue;
    try {
      const unsigned long id = std::stoul(line.substr(0, tab));
      if (id > 0 && id < 0x10000) known_[static_cast<std::uint32_t>(id)] = line.substr(tab + 1);
    } catch (...) {
    }
  }
}

void FoughtEnemies::saw(const std::vector<BattleEnemy>& enemies) {
  const std::lock_guard<std::mutex> lock(mutex_);
  bool changed = false;
  for (const BattleEnemy& e : enemies) {
    if (e.id == 0 || e.id >= 0x10000) continue;
    // The name without the letter the game adds when several are alike
    // ("Ratte 2").
    std::string name = e.name;
    if (name.size() > 2 && name[name.size() - 2] == ' ' && name.back() >= '1' && name.back() <= '9')
      name.resize(name.size() - 2);
    auto [at, added] = known_.emplace(e.id, name);
    changed = changed || added;
  }
  if (changed && !file_.empty()) write();
}

std::map<std::uint32_t, std::string> FoughtEnemies::all() const {
  const std::lock_guard<std::mutex> lock(mutex_);
  return known_;
}

void FoughtEnemies::write() const {
  std::ostringstream out;
  for (const auto& [id, name] : known_) out << id << '\t' << name << '\n';
  std::filesystem::path tmp = file_;
  tmp += ".new";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    f << out.str();
    if (!f) return;
  }
  std::error_code ec;
  std::filesystem::rename(tmp, file_, ec);
}

}  // namespace bd::game
