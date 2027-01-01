#pragma once

#include <SDL3/SDL_filesystem.h>

#include <filesystem>

#include "card/storage.h"

namespace fzgx {

// SDL resolves the executable directory, or the app bundle's Resources directory on macOS.
inline std::filesystem::path cx_asset_dir() {
  const char* base = SDL_GetBasePath();
  return port::storage::from_utf8(base ? base : ".") / "fzero-cx";
}

}  // namespace fzgx
