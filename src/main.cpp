// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file main.cpp
/// @brief Entry point for BlinkBreak application.

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <Windows.h>
#endif

#include <blinkbreak/version.hpp>
#include <spdlog/spdlog.h>

#include "blinkbreak/path_text.hpp"
#include "core/command_line.hpp"
#include "core/logging.hpp"
#include "platform/platform_interface.hpp"
#include "ui/app_controller.hpp"

namespace
{

/// Name of the single-instance lock. A second copy asks the running one to show its window.
constexpr const char* kSingleInstanceName = "BlinkBreak.SingleInstance";

#ifdef _WIN32
/// @brief Whether stdout goes somewhere: a file, a pipe or an attached console.
///
/// BlinkBreak is a GUI-subsystem app, so it has no console of its own. Its stdout is only
/// usable when the parent redirected it.
bool HasUsableStdout()
{
  HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);
  return handle != nullptr && handle != INVALID_HANDLE_VALUE &&
         GetFileType(handle) != FILE_TYPE_UNKNOWN;
}

/// @brief Connects stdout to the console of the shell that started the app, if there is one.
void AttachToParentConsole()
{
  if (HasUsableStdout() || !AttachConsole(ATTACH_PARENT_PROCESS))
  {
    return;
  }
  FILE* stream = nullptr;
  static_cast<void>(freopen_s(&stream, "CONOUT$", "w", stdout));
  static_cast<void>(freopen_s(&stream, "CONOUT$", "w", stderr));
  std::cout.clear();
  std::cerr.clear();
}
#endif

/// @brief Picks the log level: the command line, then BLINKBREAK_LOG_LEVEL, then the default.
spdlog::level::level_enum ResolveLogLevel(const blinkbreak::CommandLineOptions& options,
                                          std::string& environment_error)
{
  if (options.log_level)
  {
    return *options.log_level;
  }
  const char* value = std::getenv(blinkbreak::kLogLevelEnvironmentVariable);
  if (value != nullptr && value[0] != '\0')
  {
    if (const auto level = blinkbreak::ParseLogLevel(value))
    {
      return *level;
    }
    environment_error = std::string("Ignoring invalid ") +
                        blinkbreak::kLogLevelEnvironmentVariable + " value '" + value + "'";
  }
  return blinkbreak::DefaultLogLevel();
}

/// @brief Replaces spdlog's console logger with the app logger.
void ConfigureLogging(const blinkbreak::CommandLineOptions& options)
{
  std::string environment_error;
  blinkbreak::LogSettings settings;
  settings.level = ResolveLogLevel(options, environment_error);
  settings.file = blinkbreak::GetDefaultLogPath();
#ifdef _WIN32
  settings.console = HasUsableStdout();
#else
  settings.console = true;
#endif

  std::string file_error;
  spdlog::set_default_logger(blinkbreak::CreateAppLogger(settings, &file_error));
  spdlog::flush_every(std::chrono::seconds(2));

  spdlog::info("{} v{}", blinkbreak::kAppName, blinkbreak::kVersionString);
  if (file_error.empty())
  {
    spdlog::info("Logging to {} at level {}", blinkbreak::PathToUtf8(settings.file),
                 spdlog::level::to_string_view(settings.level));
  }
  else
  {
    spdlog::warn("{}", file_error);
  }
  if (!environment_error.empty())
  {
    spdlog::warn("{}", environment_error);
  }
  for (const auto& error : options.errors)
  {
    spdlog::warn("{}", error);
  }
}

int RunApp(const blinkbreak::CommandLineOptions& options)
{
  // Checked before logging starts, so a second copy never writes to the running one's log file.
  auto single_instance = blinkbreak::platform::CreateSingleInstance(kSingleInstanceName);
  if (!single_instance->IsPrimary())
  {
    single_instance->ActivatePrimary();
    return 0;
  }

  ConfigureLogging(options);

  // Create and run application
  blinkbreak::AppController app;

  if (!app.Initialize())
  {
    spdlog::error("Failed to initialize application");
    return 1;
  }

  single_instance->SetOnActivate([&app] { app.ShowMainWindow(); });
  const int exit_code = app.Run();
  single_instance->SetOnActivate(nullptr);
  return exit_code;
}

}  // namespace

/// @brief Main entry point for the application.
/// @param argc Argument count.
/// @param argv Argument values.
/// @return Exit code (0 for success).
int main(int argc, char* argv[])
{
  // Force Slint to use the software renderer to avoid the DXGI pre-rotation
  // bug on portrait monitors. GPU renderers (FemtoVG/wgpu) create a swapchain
  // sized for logical (rotated) dimensions but don't apply the matching
  // pre-rotation matrix, causing stretched/misrotated framebuffers on portrait
  // displays. The software renderer bypasses GPU compositing entirely.
  // Only set if not already overridden by the user.

  // For windows keep winit-software
#ifdef _WIN32
  if (std::getenv("SLINT_BACKEND") == nullptr)
  {
    // Backend options:
    //   winit-skia          - portrait issues
    //   winit-skia-opengl   - portrait issues
    //   winit-skia-software - portrait issues
    //   winit-femtovg       - portrait issues
    //   winit-femtovg-wgpu  - no transparent window issues, but portrait issues
    //   winit-software      - no portrait issues, but transparent windows (used)
    _putenv_s("SLINT_BACKEND", "winit-software");
  }
#else
  ::setenv("SLINT_BACKEND", "winit-software", 0);
#endif

  const std::vector<std::string> args(argv + (argc > 0 ? 1 : 0), argv + argc);
  const auto options = blinkbreak::ParseCommandLine(args);

  if (options.show_version)
  {
#ifdef _WIN32
    AttachToParentConsole();
#endif
    std::cout << blinkbreak::kAppName << " version " << blinkbreak::kVersionString << '\n';
    return 0;
  }

  const int exit_code = RunApp(options);
  spdlog::shutdown();
  return exit_code;
}
