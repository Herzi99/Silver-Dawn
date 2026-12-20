#include "game/practice_battle.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <system_error>

namespace bd::game {

namespace {

std::uint32_t read8(const GuestMemory& memory, std::uint32_t address) {
  return (memory.read32(address & ~3u) >> (8 * (address & 3u))) & 0xFFu;
}

std::uint32_t read16(const GuestMemory& memory, std::uint32_t address) {
  return (memory.read32(address & ~3u) >> (8 * (address & 2u))) & 0xFFFFu;
}

void write8(GuestMemory& memory, std::uint32_t address, std::uint32_t value) {
  const std::uint32_t shift = 8 * (address & 3u);
  const std::uint32_t word = memory.read32(address & ~3u);
  memory.write32(address & ~3u, (word & ~(0xFFu << shift)) | ((value & 0xFFu) << shift));
}

void write16(GuestMemory& memory, std::uint32_t address, std::uint32_t value) {
  const std::uint32_t shift = 8 * (address & 2u);
  const std::uint32_t word = memory.read32(address & ~3u);
  memory.write32(address & ~3u, (word & ~(0xFFFFu << shift)) | ((value & 0xFFFFu) << shift));
}

bool our_game(const GuestMemory& memory) {
  return memory.read32(PracticeBattle::kGameCodeAddress) == PracticeBattle::kGameCode &&
         (memory.read32(PracticeBattle::kVersionWord) & 0xFFu) == 0;
}

std::uint32_t scaled(std::uint32_t value, int percent, std::uint32_t least, std::uint32_t most) {
  const std::uint64_t v = static_cast<std::uint64_t>(value) * static_cast<std::uint64_t>(percent) / 100u;
  return static_cast<std::uint32_t>(std::clamp<std::uint64_t>(v, least, most));
}

}  // namespace

bool PracticeBattle::flag(const GuestMemory& memory, std::uint32_t n) {
  return (memory.read32(kFlags + 4u * (n / 32u)) >> (n % 32u)) & 1u;
}

void PracticeBattle::set_flag(GuestMemory& memory, std::uint32_t n, bool on) {
  const std::uint32_t at = kFlags + 4u * (n / 32u);
  const std::uint32_t bit = 1u << (n % 32u);
  const std::uint32_t word = memory.read32(at);
  memory.write32(at, on ? word | bit : word & ~bit);
}

PracticeSetup PracticeBattle::checked(PracticeSetup setup) {
  PracticeSetup out;
  out.strength = std::clamp(setup.strength, kLeastStrength, kMostStrength);
  int total = 0;
  for (const PracticeSetup::Enemy& e : setup.enemies) {
    if (static_cast<int>(out.enemies.size()) >= kSlots) break;
    if (e.id < kFirstEnemy || e.id >= kFirstEnemy + kEnemyCount) continue;
    const int count = std::min(std::clamp(e.count, 1, kMostOfOne), kMostEnemies - total);
    if (count <= 0) break;
    total += count;
    out.enemies.push_back({e.id, count});
  }
  for (int who : setup.party) {
    if (who < 0 || who > 7 || std::find(out.party.begin(), out.party.end(), who) != out.party.end()) continue;
    if (out.party.size() >= 4) break;
    out.party.push_back(who);
  }
  return out;
}

void PracticeBattle::set(PracticeSetup setup) {
  const std::lock_guard<std::mutex> lock(mutex_);
  setup_ = checked(std::move(setup));
}

PracticeSetup PracticeBattle::setup() const {
  const std::lock_guard<std::mutex> lock(mutex_);
  return setup_;
}

bool PracticeBattle::take_asking() {
  const std::lock_guard<std::mutex> lock(mutex_);
  const bool now = asking_ && !asked_;
  if (now) asked_ = true;
  return now;
}

bool PracticeBattle::asking() const {
  const std::lock_guard<std::mutex> lock(mutex_);
  return asking_;
}

std::string PracticeBattle::take_note() {
  const std::lock_guard<std::mutex> lock(mutex_);
  return std::exchange(note_, {});
}

bool PracticeBattle::overlay_ready(const GuestMemory& memory, const PracticeSetup& setup) const {
  // The battle code's tables, as far as they are needed: the first rows of
  // both, and the row of each enemy chosen (the overlay is unpacked from its
  // start on, over a few frames).
  if (memory.read32(kEnemies) != kFirstEnemy || memory.read32(kEnemies + kEnemySize) != kFirstEnemy + 1) return false;
  if (memory.read32(kGroups) != 0 || memory.read32(kGroups + 4) != kNoEnemy) return false;
  for (const PracticeSetup::Enemy& e : setup.enemies)
    if (memory.read32(kEnemies + (e.id - kFirstEnemy) * kEnemySize) != e.id) return false;
  return true;
}

void PracticeBattle::save(GuestMemory& memory, std::uint32_t address, std::uint32_t words) {
  Saved s{address, {}};
  for (std::uint32_t i = 0; i < words; ++i) s.words.push_back(memory.read32(address + 4 * i));
  saved_.push_back(std::move(s));
}

void PracticeBattle::restore(GuestMemory& memory) {
  // Only while the battle code is still there (otherwise it is loaded
  // afresh, as it was, the next time).
  if (memory.read32(kEnemies) == kFirstEnemy && memory.read32(kEnemies + kEnemySize) == kFirstEnemy + 1)
    for (auto s = saved_.rbegin(); s != saved_.rend(); ++s)
      for (std::size_t i = 0; i < s->words.size(); ++i) memory.write32(s->address + 4 * static_cast<std::uint32_t>(i), s->words[i]);
  saved_.clear();
}

void PracticeBattle::patch(GuestMemory& memory, const PracticeSetup& setup) {
  const std::uint32_t group = kGroups + kGroup * kGroupSize;
  save(memory, group, kGroupSize / 4);
  memory.write32(group, 2);  // As the game's own groups of ordinary enemies.
  for (int i = 0; i < kSlots; ++i) {
    std::uint32_t slot = kNoEnemy;
    if (i < static_cast<int>(setup.enemies.size())) {
      const PracticeSetup::Enemy& e = setup.enemies[static_cast<std::size_t>(i)];
      const std::uint32_t n = static_cast<std::uint32_t>(e.count);
      slot = e.id | (n << 16) | (n << 24);
    }
    memory.write32(group + 4 + 4 * static_cast<std::uint32_t>(i), slot);
  }
  Records records;
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    records = records_;
  }
  for (const PracticeSetup::Enemy& e : setup.enemies) {
    const std::uint32_t row = kEnemies + (e.id - kFirstEnemy) * kEnemySize;
    bool seen = false;
    for (const Saved& s : saved_) seen = seen || s.address == row;
    if (seen) continue;
    save(memory, row, kEnemySize / 4);
    const int p = setup.strength;
    write8(memory, row + 4, scaled(read8(memory, row + 4), p, 1, 99));        // Level.
    write16(memory, row + 6, scaled(read16(memory, row + 6), p, 1, 65535));   // HP.
    write16(memory, row + 8, scaled(read16(memory, row + 8), p, 0, 65535));   // PP.
    write16(memory, row + 10, scaled(read16(memory, row + 10), p, 1, 65535));  // Attack.
    write16(memory, row + 12, scaled(read16(memory, row + 12), p, 1, 65535));  // Defense.
    write16(memory, row + 14, scaled(read16(memory, row + 14), p, 1, 65535));  // Agility.
    memory.write32(row + 0x54, scaled(memory.read32(row + 0x54), p * kExperiencePercent / 100, 0, 9999999));  // Experience.
    const auto given = records.rewarded.find(e.id);
    if (p >= kRewardStrength && (given == records.rewarded.end() || !given->second)) {
      write16(memory, row + 0x4E, scaled(read16(memory, row + 0x4E), p, 0, 65535));  // Coins.
    } else {
      write16(memory, row + 0x4E, 0);  // Coins.
      write16(memory, row + 0x50, 0);  // Item.
      write16(memory, row + 0x52, 0);  // Its chance.
    }
  }
}

std::string PracticeBattle::key(const PracticeSetup& setup) {
  std::vector<PracticeSetup::Enemy> enemies = setup.enemies;
  std::sort(enemies.begin(), enemies.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
  std::string k;
  for (const PracticeSetup::Enemy& e : enemies) k += (k.empty() ? "" : ",") + std::to_string(e.id) + "x" + std::to_string(e.count);
  return k + "@" + std::to_string(setup.strength);
}

void PracticeBattle::set_file(std::filesystem::path file) {
  const std::lock_guard<std::mutex> lock(mutex_);
  file_ = std::move(file);
  records_ = {};
  std::ifstream in(file_);
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream fields(line);
    std::string kind, a, b;
    std::getline(fields, kind, '\t');
    std::getline(fields, a, '\t');
    std::getline(fields, b, '\t');
    try {
      if (kind == "B") records_.beaten[static_cast<std::uint32_t>(std::stoul(a))] = std::stoi(b);
      if (kind == "R") records_.rewarded[static_cast<std::uint32_t>(std::stoul(a))] = true;
      if (kind == "F" && !b.empty()) records_.fastest[b] = std::stoull(a);
    } catch (...) {
    }
  }
}

PracticeBattle::Records PracticeBattle::records() const {
  const std::lock_guard<std::mutex> lock(mutex_);
  return records_;
}

void PracticeBattle::write_records() const {
  if (file_.empty()) return;
  std::filesystem::path part = file_;
  part += ".new";
  {
    std::ofstream out(part, std::ios::trunc);
    for (const auto& [id, strength] : records_.beaten) out << "B\t" << id << "\t" << strength << "\n";
    for (const auto& [id, given] : records_.rewarded)
      if (given) out << "R\t" << id << "\n";
    for (const auto& [k, frames] : records_.fastest) out << "F\t" << frames << "\t" << k << "\n";
    if (!out) return;
  }
  std::error_code error;
  std::filesystem::rename(part, file_, error);
}

void PracticeBattle::won(const PracticeSetup& setup, std::uint64_t frames) {
  const std::lock_guard<std::mutex> lock(mutex_);
  for (const PracticeSetup::Enemy& e : setup.enemies) {
    int& best = records_.beaten[e.id];
    best = std::max(best, setup.strength);
    if (setup.strength >= kRewardStrength) records_.rewarded[e.id] = true;
  }
  const std::string k = key(setup);
  const auto at = records_.fastest.find(k);
  if (at == records_.fastest.end() || frames < at->second) records_.fastest[k] = frames;
  write_records();
}

void PracticeBattle::set_party(GuestMemory& memory, const PracticeSetup& setup) {
  if (setup.party.empty()) return;
  std::uint8_t now[8];
  for (std::uint32_t i = 0; i < 8; ++i) now[i] = static_cast<std::uint8_t>(read8(memory, kPartyOrder + i));
  // The chosen ones first, then the others in their order; only members
  // of the party now.
  std::vector<std::uint8_t> order;
  for (int who : setup.party)
    if (std::find(now, now + 8, static_cast<std::uint8_t>(who)) != now + 8) order.push_back(static_cast<std::uint8_t>(who));
  if (order.empty()) return;
  const std::size_t chosen = order.size();
  for (std::uint8_t c : now)
    if (c != 0xFF && std::find(order.begin(), order.end(), c) == order.end()) order.push_back(c);
  std::copy(now, now + 8, party_);
  party_saved_ = true;
  for (std::uint32_t i = 0; i < 8; ++i) write8(memory, kPartyOrder + i, i < order.size() ? order[i] : 0xFF);
  (void)chosen;
}

void PracticeBattle::put_party_back(GuestMemory& memory) {
  if (!party_saved_) return;
  for (std::uint32_t i = 0; i < 8; ++i) write8(memory, kPartyOrder + i, party_[i]);
  party_saved_ = false;
}

void PracticeBattle::frame(GuestMemory& memory, bool on_field, const std::vector<BattleEnemy>& enemies) {
  if (!our_game(memory)) return;
  const bool asking = flag(memory, kSetupFlag);
  PracticeSetup setup;
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    asking_ = asking;
    if (!asking) asked_ = false;
    setup = setup_;
  }
  const auto note = [&](std::string text) {
    const std::lock_guard<std::mutex> lock(mutex_);
    note_ = std::move(text);
  };
  switch (state_) {
    case State::Idle:
      if (flag(memory, kFightFlag)) {
        if (setup.enemies.empty()) {
          // Nothing chosen yet: one of the first enemies of the game.
          const std::lock_guard<std::mutex> lock(mutex_);
          setup_.enemies = {{kFallbackEnemy, 1}};
          setup = setup_;
        }
        // The party's order is changed only when the battle's code is in
        // memory: on the field, the companions walking behind would be
        // made again for the new order while the battle starts.
        state_ = State::Waiting;
        waited_ = 0;
      }
      break;
    case State::Waiting:
      if (overlay_ready(memory, setup)) {
        patch(memory, setup);
        set_party(memory, setup);
        set_flag(memory, kFightFlag, false);
        fighting_ = setup;
        frames_ = 0;
        all_down_ = false;
        state_ = State::Patched;
        waited_ = 0;
        note("practice battle: " + std::to_string(setup.enemies.size()) + " kinds of enemies at " +
             std::to_string(setup.strength) + "%");
      } else if (++waited_ > kMostWaitFrames) {
        set_flag(memory, kFightFlag, false);
        state_ = State::Idle;
        note("practice battle: the battle did not come; nothing changed");
      }
      break;
    case State::Patched:
      if (!on_field) state_ = State::Fighting;
      else if (++waited_ > kMostWaitFrames) {
        restore(memory);
        put_party_back(memory);
        state_ = State::Idle;
        note("practice battle: the battle did not start; put back");
      }
      break;
    case State::Fighting:
      if (on_field) {
        restore(memory);
        put_party_back(memory);
        state_ = State::Idle;
        if (all_down_) won(fighting_, frames_);
        note(all_down_ ? "practice battle won in " + std::to_string(frames_) + " frames" : "practice battle lost");
        break;
      }
      ++frames_;
      if (!enemies.empty())
        all_down_ = std::all_of(enemies.begin(), enemies.end(), [](const BattleEnemy& e) { return e.hp <= 0; });
      break;
  }
}

}  // namespace bd::game
