#pragma once

#include <cstdint>

namespace fzgx::port::pad::host {

// One atomic request for either input path. SDL only has "off", while a
// GameCube motor can freewheel or brake. Non-game stops always brake.
enum class Stop : uint16_t { Coast, Brake };
struct Rumble {
  uint16_t low = 0;
  uint16_t high = 0;
  uint16_t duration_ms = 0;
  Stop stop = Stop::Brake;

  // Both the launcher test and the game use the same 0..100 slider.
  // Dual-motor pads get half the strength on their high-frequency motor.
  static constexpr Rumble drive(int percent, uint16_t duration_ms) {
    const auto low = static_cast<uint16_t>(UINT16_MAX * percent / 100);
    return {low, static_cast<uint16_t>(low / 2), duration_ms};
  }
};
static_assert(sizeof(Rumble) == sizeof(uint64_t));

}  // namespace fzgx::port::pad::host
