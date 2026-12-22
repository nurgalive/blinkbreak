// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file atomic_file.cpp
/// @brief Writes a file through a temporary file and a rename.

#include "atomic_file.hpp"

#include <cerrno>
#include <cstdio>
#include <memory>

#ifdef _WIN32
  #include <io.h>
#else
  #include <unistd.h>
#endif

namespace blinkbreak
{
namespace
{

struct FileCloser
{
  // NOLINTNEXTLINE(cppcoreguidelines-owning-memory): the unique_ptr below owns the file.
  void operator()(std::FILE* file) const { std::fclose(file); }
};
using UniqueFile = std::unique_ptr<std::FILE, FileCloser>;

std::error_code LastCrtError()
{
  return {errno, std::generic_category()};
}

/// Opens @p path for binary writing. On Windows it passes the UTF-16 path, so any user folder
/// name works, not only names in the ANSI code page.
UniqueFile OpenForWriting(const std::filesystem::path& path)
{
#ifdef _WIN32
  std::FILE* file = nullptr;
  if (_wfopen_s(&file, path.c_str(), L"wb") != 0)
  {
    return nullptr;
  }
  return UniqueFile(file);
#else
  return UniqueFile(std::fopen(path.c_str(), "wb"));
#endif
}

/// Writes the file's buffered data through to the disk.
bool FlushToDisk(std::FILE* file)
{
  if (std::fflush(file) != 0)
  {
    return false;
  }
#ifdef _WIN32
  return _commit(_fileno(file)) == 0;
#else
  return fsync(fileno(file)) == 0;
#endif
}

}  // namespace

std::error_code WriteFileAtomically(const std::filesystem::path& path, std::string_view text)
{
  std::filesystem::path temp_path = path;
  temp_path += ".tmp";

  std::error_code ec;
  {
    UniqueFile file = OpenForWriting(temp_path);
    if (!file)
    {
      return LastCrtError();
    }
    if (std::fwrite(text.data(), 1, text.size(), file.get()) != text.size() ||
        !FlushToDisk(file.get()))
    {
      ec = LastCrtError();
    }
    if (std::fclose(file.release()) != 0 && !ec)
    {
      ec = LastCrtError();
    }
  }

  if (!ec)
  {
    std::filesystem::rename(temp_path, path, ec);
  }
  if (ec)
  {
    std::error_code ignored;
    std::filesystem::remove(temp_path, ignored);
  }
  return ec;
}

}  // namespace blinkbreak
