/// @file main.cpp
/// @brief Entry point for BlinkBreak application.

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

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

#include "ui/app_controller.hpp"

namespace
{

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
  // Configure logging
  spdlog::set_level(spdlog::level::debug);

  spdlog::info("{} v{}", blinkbreak::kAppName, blinkbreak::kVersionString);

  // Check for version flag
  for (int i = 1; i < argc; ++i)
  {
    std::string arg(argv[i]);
    if (arg == "--version" || arg == "-v")
    {
#ifdef _WIN32
      AttachToParentConsole();
#endif
      std::cout << blinkbreak::kAppName << " version " << blinkbreak::kVersionString << std::endl;
      return 0;
    }
  }

  // Create and run application
  blinkbreak::AppController app;

  if (!app.Initialize())
  {
    spdlog::error("Failed to initialize application");
    return 1;
  }

  return app.Run();
}
