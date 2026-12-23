// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file saved_state.cpp
/// @brief What the app remembers over a restart, saved as state.json.

#include "saved_state.hpp"

#include <cstdint>
#include <fstream>
#include <iterator>

#include <glaze/glaze.hpp>
#include <spdlog/spdlog.h>

#include "atomic_file.hpp"
#include "blinkbreak/path_text.hpp"

namespace blinkbreak
{
namespace
{

/// "Until tomorrow" lasts at most a day, which has 25 hours when the clocks go back.
constexpr std::chrono::hours kLongestPause{25};

/// The layout of state.json. Version 1 is the first one.
struct SavedStateFile
{
  int version = 1;
  std::optional<std::int64_t> pause_until;  ///< Seconds since 1970, UTC. Left out without a pause.
};

}  // namespace
}  // namespace blinkbreak

template <>
struct glz::meta<blinkbreak::SavedStateFile>
{
  using T = blinkbreak::SavedStateFile;
  static constexpr auto value = glz::object("version", &T::version, "pause_until", &T::pause_until);
};

namespace blinkbreak
{

std::string SavedState::ToJson() const
{
  SavedStateFile file;
  if (pause_until)
  {
    file.pause_until = pause_until->time_since_epoch().count();
  }
  std::string json;
  if (glz::write_json(file, json))
  {
    return {};
  }
  return json;
}

std::expected<SavedState, std::string> SavedState::FromJson(std::string_view json)
{
  SavedStateFile file;
  const std::string buffer(json);
  if (const auto error = glz::read<glz::opts{.error_on_unknown_keys = false}>(file, buffer))
  {
    return std::unexpected(glz::format_error(error, buffer));
  }

  SavedState state;
  if (file.pause_until)
  {
    state.pause_until = std::chrono::sys_seconds{std::chrono::seconds{*file.pause_until}};
  }
  return state;
}

std::optional<std::chrono::sys_seconds> PauseToContinue(const SavedState& state,
                                                        std::chrono::system_clock::time_point now)
{
  const auto now_seconds = std::chrono::floor<std::chrono::seconds>(now);
  if (!state.pause_until || *state.pause_until <= now_seconds)
  {
    return std::nullopt;
  }
  if (*state.pause_until > now_seconds + kLongestPause)
  {
    spdlog::warn("Saved state: ignoring a pause that ends too far in the future");
    return std::nullopt;
  }
  return state.pause_until;
}

std::filesystem::path SavedStatePathFor(const std::filesystem::path& config_path)
{
  return config_path.parent_path() / "state.json";
}

SavedState LoadSavedState(const std::filesystem::path& path)
{
  std::error_code ec;
  if (!std::filesystem::exists(path, ec))
  {
    return {};
  }

  // std::ifstream takes the path as UTF-16 on Windows.
  std::ifstream file(path, std::ios::binary);
  if (!file)
  {
    spdlog::warn("Saved state: cannot open {}", PathToUtf8(path));
    return {};
  }
  const std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};

  const auto state = SavedState::FromJson(text);
  if (!state)
  {
    // Nothing in it is worth a copy: the next change of the state replaces the file.
    spdlog::warn("Saved state: cannot read {}: {}", PathToUtf8(path), state.error());
    return {};
  }
  return *state;
}

std::error_code WriteSavedState(const std::filesystem::path& path, const SavedState& state)
{
  std::error_code ec;
  if (const auto parent = path.parent_path(); !parent.empty())
  {
    std::filesystem::create_directories(parent, ec);
    if (ec)
    {
      return ec;
    }
  }
  return WriteFileAtomically(path, state.ToJson());
}

}  // namespace blinkbreak
