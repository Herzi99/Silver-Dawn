// A program's function run around a guest call (Machine::CallHook), and guest
// functions called from it (Machine::call_guest). The "translated" functions
// are written by hand the way the translator writes them.
#include <array>
#include <cstdint>

#include "machine.h"
#include "test.h"

namespace {

using ds::u32;

constexpr u32 kReturn = 0x2000;
constexpr u32 kResult = 0x8010, kKept = 0x8014;

class Memory : public bd::runtime::Bus {
 public:
  std::uint8_t read8(u32 a) override { return bytes_[a & 0xFFFF]; }
  std::uint16_t read16(u32 a) override { return static_cast<std::uint16_t>(read8(a) | (read8(a + 1) << 8)); }
  u32 read32(u32 a) override { return read16(a) | (static_cast<u32>(read16(a + 2)) << 16); }
  void write8(u32 a, std::uint8_t v) override { bytes_[a & 0xFFFF] = v; }
  void write16(u32 a, std::uint16_t v) override {
    write8(a, static_cast<std::uint8_t>(v));
    write8(a + 1, static_cast<std::uint8_t>(v >> 8));
  }
  void write32(u32 a, u32 v) override {
    write16(a, static_cast<std::uint16_t>(v));
    write16(a + 2, static_cast<std::uint16_t>(v >> 16));
  }

 private:
  std::array<std::uint8_t, 0x10000> bytes_{};
};

class Hardware : public bd::runtime::System {
 public:
  u32 software_interrupt(ds::Cpu&, u32, u32 return_address) override { return return_address; }
  u32 coprocessor_read(ds::Cpu&, int, int, int, int, int) override { return 0; }
  void coprocessor_write(ds::Cpu&, int, int, int, int, int, u32) override {}
  void unhandled(ds::Cpu&, u32, const char*) override { ++unhandled_count; }
  int unhandled_count = 0;
};

// 0x5000: r0 = 10, r4 = 7; calls 0x5100 through the runtime; keeps r0 and r4.
void f_caller(ds::Cpu& c) {
  c.executed += 5;
  const u32 back = c.r[14];  // Kept as "push {lr}" would.
  c.r[0] = 10;
  c.r[4] = 7;
  c.r[14] = 0x00005011u;
  ds::enter(c, 0x00005011u);
  ds::call(c, 0x00005100u);
  if (ds::leave(c, 0x00005011u)) return;
  c.wr32(kResult, c.r[0]);
  c.wr32(kKept, c.r[4]);
  c.ret_to = back;
}

// 0x5100: r0 += 1.
void f_inner(ds::Cpu& c) {
  c.executed += 2;
  c.r[0] += 1;
  c.ret_to = c.r[14];
}

// 0x5200: r0 = r0 + r1, and r4 is used.
void f_add(ds::Cpu& c) {
  c.executed += 3;
  c.r[0] += c.r[1];
  c.r[4] = 99;
  c.ret_to = c.r[14];
}

// 0x5300: r0 = the status register's control bits.
void f_status(ds::Cpu& c) {
  c.executed += 1;
  c.r[0] = c.cpsr_ctrl;
  c.ret_to = c.r[14];
}

// 0x5400: r5 calls deep (each call to itself), then calls 0x5100 there.
void f_down(ds::Cpu& c) {
  c.executed += 2;
  const u32 back = c.r[14];
  c.r[13] -= 8;
  const u32 next = c.r[5] != 0 ? 0x5400u : 0x5100u;
  if (c.r[5] != 0) c.r[5] -= 1;
  c.r[14] = 0x00005411u;
  ds::enter(c, 0x00005411u);
  ds::call(c, next);
  if (ds::leave(c, 0x00005411u)) return;
  c.r[13] += 8;
  c.ret_to = back;
}

// 0x5500: r0 calls deep (each call to itself), counting them in r3; the
// innermost returns the count in r0.
void f_deep(ds::Cpu& c) {
  c.executed += 2;
  const u32 back = c.r[14];
  if (c.r[0] == 0) {
    c.r[0] = c.r[3];
    c.ret_to = back;
    return;
  }
  c.r[0] -= 1;
  c.r[3] += 1;
  c.r[13] -= 8;
  c.r[14] = 0x00005511u;
  ds::enter(c, 0x00005511u);
  ds::call(c, 0x00005500u);
  if (ds::leave(c, 0x00005511u)) return;
  c.r[13] += 8;
  c.ret_to = back;
}

// 0x5600: r0 = 2 * r0 + r1, as a function that keeps r4 to r11.
void f_twice(ds::Cpu& c) {
  c.executed += 2;
  c.r[0] = 2 * c.r[0] + c.r[1];
  c.r[1] = 0xDEAD;  // r1 to r3 are free to change.
  c.ret_to = c.r[14];
}

const TranslatedEntry kTable[] = {
    {0x00005000u, f_caller, -1, nullptr, 0},
    {0x00005100u, f_inner, -1, nullptr, 0},
    {0x00005200u, f_add, -1, nullptr, 0},
    {0x00005300u, f_status, -1, nullptr, 0},
    {0x00005400u, f_down, -1, nullptr, 0},
    {0x00005500u, f_deep, -1, nullptr, 0},
    {0x00005600u, f_twice, -1, nullptr, 0},
    {0, nullptr, 0, nullptr, 0},
};

struct Hook : bd::runtime::Machine::CallHook {
  int before_calls = 0, after_calls = 0;
  u32 r0_before = 0, r0_after = 0, sum = 0, status_inside = 0, status_after = 0;
  void before(bd::runtime::Machine& machine) override {
    ++before_calls;
    r0_before = machine.cpu().r[0];
  }
  void after(bd::runtime::Machine& machine) override {
    ++after_calls;
    r0_after = machine.cpu().r[0];
    sum = machine.call_guest(0x5200, {2, 3}, 0x40);
    status_inside = machine.call_guest(0x5300, {});
    status_after = machine.cpu().cpsr_ctrl;
  }
};

struct Rig {
  Memory memory;
  Hardware hardware;
  bd::runtime::Machine machine{memory, hardware, kTable};
  Rig() {
    ds::Cpu& c = machine.cpu();
    c.r[13] = 0x7000;
    c.cpsr_ctrl = 0x1F;
  }
};

}  // namespace

TEST(a_call_hook_runs_before_and_after_the_hooked_function) {
  Rig rig;
  Hook hook;
  rig.machine.set_call_hook(0x5100, &hook);
  rig.machine.call_function(0x5000, kReturn);
  CHECK(rig.hardware.unhandled_count == 0);
  CHECK(hook.before_calls == 1);
  CHECK(hook.after_calls == 1);
  CHECK(hook.r0_before == 10);
  CHECK(hook.r0_after == 11);
}

TEST(a_guest_function_called_from_a_hook_leaves_the_registers_as_they_were) {
  Rig rig;
  Hook hook;
  rig.machine.set_call_hook(0x5100, &hook);
  rig.machine.call_function(0x5000, kReturn);
  CHECK(hook.sum == 5);
  // The hooked function's result and the caller's register are untouched.
  CHECK(rig.memory.read32(kResult) == 11);
  CHECK(rig.memory.read32(kKept) == 7);
  CHECK(rig.machine.cpu().r[13] == 0x7000);
}

TEST(a_guest_function_called_from_a_hook_runs_with_interrupts_masked) {
  Rig rig;
  Hook hook;
  rig.machine.set_call_hook(0x5100, &hook);
  rig.machine.call_function(0x5000, kReturn);
  CHECK(rig.hardware.unhandled_count == 0);
  CHECK((hook.status_inside & 0x80u) != 0);
  // Afterwards as before: interrupts are enabled again.
  CHECK(hook.status_after == 0x1F);
}

struct DeepHook : bd::runtime::Machine::CallHook {
  u32 depth = 0, count = 0;
  void before(bd::runtime::Machine&) override {}
  void after(bd::runtime::Machine& machine) override {
    depth = machine.cpu().depth;
    count = machine.call_guest(0x5500, {600});
  }
};

TEST(a_guest_function_called_deep_down_may_nest_deep_itself) {
  // The hooked function is reached 600 calls deep, and the guest function
  // called from its hook nests 600 more: together past kDeepestNesting, which
  // would let go of every call site, the guest call's included.
  Rig rig;
  DeepHook hook;
  rig.machine.set_call_hook(0x5100, &hook);
  rig.machine.cpu().r[5] = 600;
  rig.machine.call_function(0x5400, kReturn);
  CHECK(rig.hardware.unhandled_count == 0);
  CHECK(hook.depth > 600);
  CHECK(hook.count == 600);
  CHECK(rig.machine.cpu().r[13] == 0x7000);
}

TEST(no_hook_once_it_is_removed) {
  Rig rig;
  Hook hook;
  rig.machine.set_call_hook(0x5100, &hook);
  rig.machine.set_call_hook(0, nullptr);
  rig.machine.call_function(0x5000, kReturn);
  CHECK(hook.before_calls == 0);
  CHECK(rig.memory.read32(kResult) == 11);
}

struct FirstHook : bd::runtime::Machine::CallHook {
  int before_calls = 0, after_calls = 0, then_calls = 0;
  bool asked = false, asked_again = true;
  u32 first_result = 0, then_sum = 0, r0_after = 0, second_result = 0;
  bool second_after_first = false;
  void before(bd::runtime::Machine& machine) override {
    ++before_calls;
    asked = machine.call_guest_first(0x5600, {2, 3}, [this](bd::runtime::Machine& m, u32 result) {
      ++then_calls;
      first_result = result;
      then_sum = m.call_guest(0x5600, {4, 1});
    });
    asked_again = machine.call_guest_first(0x5600, {1, 1}, [this](bd::runtime::Machine&, u32 result) {
      second_result = result;
      second_after_first = then_calls == 1;
    });
  }
  void after(bd::runtime::Machine& machine) override {
    ++after_calls;
    r0_after = machine.cpu().r[0];
  }
};

TEST(a_guest_function_asked_for_first_runs_before_the_hooked_one_as_the_game_s_own_call) {
  Rig rig;
  FirstHook hook;
  rig.machine.set_call_hook(0x5100, &hook);
  rig.machine.call_function(0x5000, kReturn);
  CHECK(rig.hardware.unhandled_count == 0);
  CHECK(hook.asked);
  CHECK(hook.asked_again);
  CHECK(hook.second_result == 3);  // Run one after the other, in order.
  CHECK(hook.second_after_first);
  CHECK(hook.then_calls == 1);
  CHECK(hook.first_result == 7);
  CHECK(hook.then_sum == 9);
  // Then the hooked function, with its own argument, back to its caller.
  CHECK(hook.after_calls == 1);
  CHECK(hook.r0_after == 11);
  CHECK(rig.memory.read32(kResult) == 11);
  CHECK(rig.memory.read32(kKept) == 7);
  CHECK(rig.machine.cpu().r[13] == 0x7000);
  CHECK(!rig.machine.guest_first_waiting());
}

TEST(a_guest_function_can_be_asked_for_first_only_from_a_hook) {
  Rig rig;
  CHECK(!rig.machine.call_guest_first(0x5600, {1, 1}, nullptr));
  CHECK(!rig.machine.guest_first_waiting());
}
