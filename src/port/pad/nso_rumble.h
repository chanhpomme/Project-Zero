#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>

#include "rumble.h"

namespace fzgx::port::pad::host::nso {

// The Switch 2 GameCube motor uses the original three states. Only a
// reduced strength setting needs duty cycling. At 100% every drive
// report is on, including single-frame pulses from GX's RumbleMain.
class Motor {
 public:
  using Packet = std::array<uint8_t, 5>;

  // A refresh extends the watchdog without starting a second pulse.
  bool request(Rumble r, uint64_t deadline) {
    const auto strength = std::max(r.low, r.high);
    const bool refresh = strength && strength == strength_;
    strength_ = strength;
    deadline_ = deadline;
    stop_ = r.stop;
    return !refresh;
  }

  bool active() const { return strength_ != 0; }

  // Time and transport readiness are supplied by the Bluetooth queue.
  // Don't advance the sequence or lose a stop when the link is busy.
  std::optional<Packet> next(uint64_t now, bool writable) {
    if (active() && now >= deadline_) request({}, 0);
    if (!writable) return std::nullopt;

    uint8_t state;
    if (active()) {
      state = duty_ < strength_ ? 1 : 0;
      duty_ += state * UINT16_MAX;
      duty_ -= strength_;
      phase_ = Phase::Running;
    } else {
      if (phase_ == Phase::Idle || (phase_ == Phase::Coasting && stop_ == Stop::Coast)) return std::nullopt;
      phase_ = stop_ == Stop::Coast ? Phase::Coasting : Phase::Idle;
      state = phase_ == Phase::Coasting ? 0 : 2;
      duty_ = 0;
    }
    return Packet{0, static_cast<uint8_t>(0x50 | (sequence_++ & 15)), state, 0, 0};
  }

 private:
  enum class Phase { Idle, Running, Coasting };
  uint64_t deadline_ = 0;
  uint32_t duty_ = 0;
  uint16_t strength_ = 0;
  uint8_t sequence_ = 0;
  Stop stop_ = Stop::Brake;
  Phase phase_ = Phase::Idle;
};

// Only for the macOS S2UDP bridge. All three calls enqueue work on the same Bluetooth queue.
void open(uint32_t id);
void close(uint32_t id);
void rumble(uint32_t id, Rumble request);
}  // namespace fzgx::port::pad::host::nso
