// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file dnd_detector_win.cpp
/// @brief Windows Do Not Disturb detection implementation.

#include "platform/windows/dnd_detector_win.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <string>
#include <utility>

#include <spdlog/spdlog.h>

#ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <shellapi.h>
#include <winrt/Windows.UI.Shell.h>

namespace blinkbreak::platform
{

namespace
{

// Windows 11 Focus Active Sessions registry path
// This key contains data when a Focus session is active
constexpr const wchar_t* kWin11FocusRegPath =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\CloudStore\\Store\\"
    L"DefaultAccount\\Current\\default$windows.data.shell.focusactivesessions\\"
    L"windows.data.shell.focusactivesessions";

// Cloud Data Store keys. The Quiet Hours settings that readCloudDataSettings.exe reports live
// in one subkey per collection: "default$<type>" and "{guid}$<type>". Toggling DND on
// Windows 11 24H2 rewrote only the {guid} one, so every collection is watched. The values'
// binary format is undocumented, so they are only compared to detect changes, never parsed.
constexpr const wchar_t* kCloudStoreCurrentRegPath =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\CloudStore\\Store\\DefaultAccount\\Current";
constexpr std::wstring_view kQuietHoursSettingsKeySuffix =
    L"$windows.data.donotdisturb.quiethourssettings";
constexpr const wchar_t* kQuietHoursSettingsValueKey =
    L"\\windows.data.donotdisturb.quiethourssettings";

constexpr const wchar_t* kQuietHoursProbeExe = L"readCloudDataSettings.exe";
constexpr const wchar_t* kQuietHoursProbeArgs =
    L" enum -type:Windows.Data.DoNotDisturb.QuietHoursSettings";

// The probe normally exits within 150 ms; give up on it long before the next interval check.
constexpr DWORD kQuietHoursProbeTimeoutMs = 3000;

// Far more than the ~230 bytes the probe prints, so it never blocks on a full pipe.
constexpr DWORD kQuietHoursProbePipeSize = 64 * 1024;

using QuietHoursBlob = QuietHoursProbeSchedule::Blob;

/// @brief Appends one Quiet Hours settings value to @p fingerprint.
/// @return False if the value exists but cannot be read.
bool AppendQuietHoursSettingsValue(HKEY current, const std::wstring& subkey,
                                   QuietHoursBlob& fingerprint)
{
  DWORD size = 0;
  if (RegGetValueW(current, subkey.c_str(), L"Data", RRF_RT_REG_BINARY, nullptr, nullptr, &size) !=
      ERROR_SUCCESS)
  {
    return true;  // a collection without the value has nothing to compare
  }

  // Prefix each value with its size, so different splits of the same bytes do not match.
  const std::size_t offset = fingerprint.size();
  fingerprint.resize(offset + sizeof(size) + size);
  std::memcpy(fingerprint.data() + offset, &size, sizeof(size));
  if (RegGetValueW(current, subkey.c_str(), L"Data", RRF_RT_REG_BINARY, nullptr,
                   fingerprint.data() + offset + sizeof(size), &size) != ERROR_SUCCESS)
  {
    return false;
  }
  fingerprint.resize(offset + sizeof(size) + size);
  return true;
}

/// @brief Reads the Quiet Hours settings values of every Cloud Data Store collection.
/// @return The values concatenated, or std::nullopt if none exists or one cannot be read.
std::optional<QuietHoursBlob> ReadQuietHoursSettingsFingerprint()
{
  HKEY current = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, kCloudStoreCurrentRegPath, 0, KEY_READ, &current) !=
      ERROR_SUCCESS)
  {
    return std::nullopt;
  }

  QuietHoursBlob fingerprint;
  bool readable = true;
  std::array<wchar_t, 256> name{};
  for (DWORD index = 0;; ++index)
  {
    auto name_length = static_cast<DWORD>(name.size());
    const LSTATUS status = RegEnumKeyExW(current, index, name.data(), &name_length, nullptr,
                                         nullptr, nullptr, nullptr);
    if (status == ERROR_NO_MORE_ITEMS)
    {
      break;
    }
    if (status == ERROR_MORE_DATA)
    {
      continue;  // longer than any Quiet Hours key name
    }
    if (status != ERROR_SUCCESS)
    {
      readable = false;
      break;
    }

    const std::wstring_view key_name(name.data(), name_length);
    if (!key_name.ends_with(kQuietHoursSettingsKeySuffix))
    {
      continue;
    }
    if (!AppendQuietHoursSettingsValue(
            current, std::wstring(key_name) + kQuietHoursSettingsValueKey, fingerprint))
    {
      readable = false;
      break;
    }
  }
  RegCloseKey(current);

  if (!readable || fingerprint.empty())
  {
    return std::nullopt;
  }
  return fingerprint;
}

/// @brief Returns the full path of a file in the Windows system directory.
/// @return The path, or an empty string if the system directory cannot be determined.
std::wstring SystemDirectoryPath(const wchar_t* file_name)
{
  std::array<wchar_t, MAX_PATH> directory{};
  const UINT length = GetSystemDirectoryW(directory.data(), static_cast<UINT>(directory.size()));
  if (length == 0 || length >= directory.size())
  {
    return {};
  }

  std::wstring path(directory.data(), length);
  path += L'\\';
  path += file_name;
  return path;
}

}  // namespace

// ─────────────────────────────────────────────────────────────────────────────
// Quiet Hours helpers
// ─────────────────────────────────────────────────────────────────────────────

std::optional<std::string> ParseQuietHoursSelectedProfile(std::string_view output)
{
  constexpr std::string_view kKey = R"("selectedProfile":")";
  const std::size_t start = output.find(kKey);
  if (start == std::string_view::npos)
  {
    return std::nullopt;
  }

  const std::size_t value_start = start + kKey.size();
  const std::size_t value_end = output.find('"', value_start);
  if (value_end == std::string_view::npos)
  {
    return std::nullopt;
  }

  return std::string(output.substr(value_start, value_end - value_start));
}

bool IsQuietHoursProfileRestricted(std::string_view profile)
{
  return !profile.empty() && !profile.contains("Unrestricted");
}

bool QuietHoursProbeSchedule::IsDue(const std::optional<Blob>& blob, Clock::time_point now) const
{
  if (!last_probe_)
  {
    return true;
  }

  const auto since_last_probe = now - *last_probe_;
  if (!blob)
  {
    return since_last_probe >= kUnreadableInterval;
  }
  if (blob != last_blob_)
  {
    return true;
  }
  return since_last_probe >= kUnchangedInterval;
}

void QuietHoursProbeSchedule::RecordProbe(std::optional<Blob> blob, Clock::time_point now)
{
  last_probe_ = now;
  last_blob_ = std::move(blob);
}

// ─────────────────────────────────────────────────────────────────────────────
// DndDetectorWin
// ─────────────────────────────────────────────────────────────────────────────

void DndDetectorWin::HandleCloser::operator()(void* handle) const
{
  if (handle != nullptr && handle != INVALID_HANDLE_VALUE)
  {
    CloseHandle(handle);
  }
}

DndDetectorWin::DndDetectorWin(StateQuery query)
    : state_query_(std::move(query)), stop_event_(CreateEventW(nullptr, TRUE, FALSE, nullptr))
{
  // No OS query happens until the poll thread starts. That thread is the only one that
  // queries, so callers never block on a probe and never have COM initialized for them.
  if (!stop_event_)
  {
    spdlog::error("DndDetectorWin: CreateEventW failed: {}", GetLastError());
  }
  spdlog::debug("DndDetectorWin: initialized");
}

DndDetectorWin::~DndDetectorWin()
{
  DndDetectorWin::Stop();
}

void DndDetectorWin::Start()
{
  if (running_.load())
  {
    spdlog::debug("DndDetectorWin: already running");
    return;
  }
  if (!stop_event_)
  {
    spdlog::error("DndDetectorWin: cannot start without a stop event");
    return;
  }

  ResetEvent(stop_event_.get());
  quiet_hours_schedule_ = {};
  quiet_hours_restricted_ = false;
  quiet_hours_probe_available_ = true;

  running_.store(true);
  poll_thread_ = std::thread(&DndDetectorWin::PollThread, this);
  spdlog::info("DndDetectorWin: started monitoring");
}

void DndDetectorWin::Stop()
{
  if (!running_.exchange(false))
  {
    return;
  }

  SetEvent(stop_event_.get());
  if (poll_thread_.joinable())
  {
    poll_thread_.join();
  }

  // Nothing is observed while stopped; report the fail-open state.
  current_state_.store(DndState::AcceptsNotifications);
  last_dnd_active_.store(false);
  spdlog::info("DndDetectorWin: stopped monitoring");
}

bool DndDetectorWin::IsRunning() const
{
  return running_.load();
}

DndState DndDetectorWin::GetState() const
{
  return current_state_.load();
}

bool DndDetectorWin::IsDndActive() const
{
  return current_state_.load() != DndState::AcceptsNotifications;
}

bool DndDetectorWin::IsFullScreenDetected() const
{
  const auto state = current_state_.load();
  return state == DndState::Busy || state == DndState::FullScreenD3D ||
         state == DndState::WindowsStoreApp;
}

void DndDetectorWin::SetOnDndChange(std::function<void(bool)> callback)
{
  std::lock_guard<std::mutex> lock(mutex_);
  on_dnd_change_ = std::move(callback);
}

void DndDetectorWin::SetPollingInterval(std::chrono::milliseconds interval)
{
  polling_interval_.store(interval);
}

std::chrono::milliseconds DndDetectorWin::GetPollingInterval() const
{
  return polling_interval_.load();
}

void DndDetectorWin::PollThread()
{
  spdlog::debug("DndDetectorWin: poll thread started");

  // FocusSessionManager needs COM. This thread has no message loop, so it joins the
  // multithreaded apartment; a single-threaded apartment must pump messages. A replacement
  // query (tests) needs neither.
  bool com_initialized = false;
  if (!state_query_)
  {
    try
    {
      winrt::init_apartment(winrt::apartment_type::multi_threaded);
      com_initialized = true;
    }
    catch (const winrt::hresult_error& e)
    {
      spdlog::warn("DndDetectorWin: COM initialization failed: 0x{:08x}",
                   static_cast<unsigned int>(e.code().value));
    }
  }

  bool first_poll = true;
  do
  {
    const DndState new_state = state_query_ ? state_query_() : QueryState();
    const DndState old_state = current_state_.exchange(new_state);

    const bool new_dnd_active = (new_state != DndState::AcceptsNotifications);
    const bool old_dnd_active = last_dnd_active_.exchange(new_dnd_active);

    if (first_poll)
    {
      spdlog::info("DndDetectorWin: initial state {} (active: {})", DndStateToString(new_state),
                   new_dnd_active);
      first_poll = false;
    }
    else if (new_dnd_active != old_dnd_active)
    {
      spdlog::info("DndDetectorWin: DND state changed from {} to {} (active: {})",
                   DndStateToString(old_state), DndStateToString(new_state), new_dnd_active);
    }

    if (new_dnd_active != old_dnd_active)
    {
      std::function<void(bool)> callback;
      {
        std::lock_guard<std::mutex> lock(mutex_);
        callback = on_dnd_change_;
      }
      if (callback)
      {
        try
        {
          callback(new_dnd_active);
        }
        catch (const std::exception& e)
        {
          spdlog::error("DndDetectorWin: callback threw exception: {}", e.what());
        }
      }
    }

    const auto interval_ms =
        std::max<std::chrono::milliseconds::rep>(polling_interval_.load().count(), 0);
    const DWORD wait_result =
        WaitForSingleObject(stop_event_.get(), static_cast<DWORD>(interval_ms));
    if (wait_result == WAIT_TIMEOUT)
    {
      continue;
    }
    if (wait_result != WAIT_OBJECT_0)
    {
      spdlog::error("DndDetectorWin: waiting for the stop event failed: {}", GetLastError());
    }
    break;
  } while (running_.load());

  if (com_initialized)
  {
    winrt::uninit_apartment();
  }
  spdlog::debug("DndDetectorWin: poll thread exiting");
}

DndState DndDetectorWin::QueryState()
{
  // Check the documented Windows 11 Focus API first.
  // SHQueryUserNotificationState does not reliably report Win11 Focus state.
  if (IsWindows11FocusActive())
  {
    return DndState::FocusActive;
  }

  // Check the Windows 11 Do Not Disturb profile next.
  if (IsWindows11DoNotDisturbActive())
  {
    return DndState::DoNotDisturbActive;
  }

  // Fall back to legacy SHQueryUserNotificationState for other DND modes
  QUERY_USER_NOTIFICATION_STATE state = QUNS_ACCEPTS_NOTIFICATIONS;
  const HRESULT result = SHQueryUserNotificationState(&state);

  if (FAILED(result))
  {
    spdlog::warn("DndDetectorWin: SHQueryUserNotificationState failed: 0x{:08x}",
                 static_cast<unsigned int>(result));
    return DndState::AcceptsNotifications;  // Fail-open
  }

  switch (state)
  {
    case QUNS_NOT_PRESENT:
      return DndState::NotPresent;
    case QUNS_BUSY:
      return DndState::Busy;
    case QUNS_RUNNING_D3D_FULL_SCREEN:
      return DndState::FullScreenD3D;
    case QUNS_PRESENTATION_MODE:
      return DndState::PresentationMode;
    case QUNS_ACCEPTS_NOTIFICATIONS:
      return DndState::AcceptsNotifications;
    case QUNS_QUIET_TIME:
      return DndState::QuietTime;
    case QUNS_APP:
      return DndState::WindowsStoreApp;
    default:
      spdlog::warn("DndDetectorWin: unknown notification state: {}", static_cast<int>(state));
      return DndState::AcceptsNotifications;
  }
}

bool DndDetectorWin::IsWindows11FocusActive() const
{
  bool is_active = false;
  if (TryGetWindows11FocusActive(is_active))
  {
    return is_active;
  }

  return IsWindows11FocusActiveViaRegistry();
}

bool DndDetectorWin::TryGetWindows11FocusActive(bool& is_active) const
{
  is_active = false;

  namespace shell = winrt::Windows::UI::Shell;
  try
  {
    // Not FocusSessionManager::GetDefault(): C++/WinRT caches that factory for the whole
    // process, and the cached pointer dangles once PollThread's uninit_apartment() shuts the
    // multithreaded apartment down, which crashes the next poll thread. Looking the factory
    // up by name is not cached, and everything is released before the apartment goes away.
    const auto factory = winrt::get_activation_factory<shell::IFocusSessionManagerStatics>(
        winrt::name_of<shell::FocusSessionManager>());
    if (!factory.IsSupported())
    {
      return false;
    }

    const auto manager = factory.GetDefault();
    is_active = manager.IsFocusActive();
    spdlog::trace("DndDetectorWin: FocusSessionManager reported IsFocusActive={}", is_active);
    return true;
  }
  catch (const winrt::hresult_error& e)
  {
    spdlog::trace("DndDetectorWin: FocusSessionManager query failed: 0x{:08x}",
                  static_cast<unsigned int>(e.code().value));
    return false;
  }
}

bool DndDetectorWin::IsWindows11FocusActiveViaRegistry() const
{
  HKEY key = nullptr;
  LONG result = RegOpenKeyExW(HKEY_CURRENT_USER, kWin11FocusRegPath, 0, KEY_READ, &key);

  if (result != ERROR_SUCCESS)
  {
    // Key doesn't exist or can't be opened - Focus is not active
    return false;
  }

  // Check the "Data" value
  // When Focus is INACTIVE: Data exists but is small (header only)
  // When Focus is ACTIVE: Data is larger (header + session data)
  // After testing, the inactive state can have up to ~50 bytes
  // Active sessions typically have 100+ bytes
  DWORD data_size = 0;
  result = RegQueryValueExW(key, L"Data", nullptr, nullptr, nullptr, &data_size);

  RegCloseKey(key);

  // Use a high threshold to avoid false positives
  // Testing shows inactive state can have ~50 bytes, active has 100+
  constexpr DWORD kMinActiveDataSize = 100;
  const bool is_active = (result == ERROR_SUCCESS && data_size >= kMinActiveDataSize);

  // Log at trace level to avoid spam during polling
  spdlog::trace(
      "DndDetectorWin: Win11 Focus registry data size: {} bytes (threshold: {}, detected: {})",
      data_size, kMinActiveDataSize, is_active);

  return is_active;
}

bool DndDetectorWin::IsWindows11DoNotDisturbActive()
{
  if (!quiet_hours_probe_available_)
  {
    return false;
  }

  std::optional<QuietHoursBlob> blob = ReadQuietHoursSettingsFingerprint();
  const auto now = QuietHoursProbeSchedule::Clock::now();
  if (!quiet_hours_schedule_.IsDue(blob, now))
  {
    return quiet_hours_restricted_;
  }

  // Record the probe even if it fails, so a broken probe is not retried on every poll.
  const std::optional<std::string> output = RunQuietHoursProbe();
  quiet_hours_schedule_.RecordProbe(std::move(blob), now);
  const auto probe_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            QuietHoursProbeSchedule::Clock::now() - now)
                            .count();
  if (!output)
  {
    return quiet_hours_restricted_;
  }

  const std::optional<std::string> profile = ParseQuietHoursSelectedProfile(*output);
  if (!profile)
  {
    spdlog::debug("DndDetectorWin: selectedProfile not found in quiet hours output");
    return quiet_hours_restricted_;
  }

  quiet_hours_restricted_ = IsQuietHoursProfileRestricted(*profile);
  spdlog::debug("DndDetectorWin: Quiet Hours probe took {} ms: selectedProfile='{}' (active: {})",
                probe_ms, *profile, quiet_hours_restricted_);
  return quiet_hours_restricted_;
}

std::optional<std::string> DndDetectorWin::RunQuietHoursProbe()
{
  const std::wstring exe_path = SystemDirectoryPath(kQuietHoursProbeExe);
  if (exe_path.empty())
  {
    spdlog::warn("DndDetectorWin: GetSystemDirectoryW failed: {}", GetLastError());
    return std::nullopt;
  }

  SECURITY_ATTRIBUTES pipe_attributes{};
  pipe_attributes.nLength = sizeof(pipe_attributes);
  pipe_attributes.bInheritHandle = TRUE;
  HANDLE read_raw = nullptr;
  HANDLE write_raw = nullptr;
  if (CreatePipe(&read_raw, &write_raw, &pipe_attributes, kQuietHoursProbePipeSize) == FALSE)
  {
    spdlog::warn("DndDetectorWin: CreatePipe failed: {}", GetLastError());
    return std::nullopt;
  }
  UniqueHandle read_pipe(read_raw);
  UniqueHandle write_pipe(write_raw);
  SetHandleInformation(read_raw, HANDLE_FLAG_INHERIT, 0);

  // Let the child inherit only the pipe's write end, not every inheritable handle we own.
  SIZE_T attribute_list_size = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &attribute_list_size);
  std::vector<std::byte> attribute_list_buffer(attribute_list_size);
  auto* attribute_list =
      reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attribute_list_buffer.data());
  if (InitializeProcThreadAttributeList(attribute_list, 1, 0, &attribute_list_size) == FALSE)
  {
    spdlog::warn("DndDetectorWin: InitializeProcThreadAttributeList failed: {}", GetLastError());
    return std::nullopt;
  }
  std::array<HANDLE, 1> inherited_handles = {write_raw};
  const bool attribute_set =
      UpdateProcThreadAttribute(attribute_list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                static_cast<void*>(inherited_handles.data()),
                                sizeof(HANDLE) * inherited_handles.size(), nullptr,
                                nullptr) != FALSE;

  STARTUPINFOEXW startup_info{};
  startup_info.StartupInfo.cb = sizeof(startup_info);
  startup_info.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  startup_info.StartupInfo.hStdOutput = write_raw;
  startup_info.lpAttributeList = attribute_list;

  std::wstring command_line = L"\"" + exe_path + L"\"" + kQuietHoursProbeArgs;
  PROCESS_INFORMATION process_info{};
  const bool created =
      attribute_set && CreateProcessW(exe_path.c_str(), command_line.data(), nullptr, nullptr, TRUE,
                                      CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr,
                                      nullptr, &startup_info.StartupInfo, &process_info) != FALSE;
  const DWORD create_error = created ? ERROR_SUCCESS : GetLastError();
  DeleteProcThreadAttributeList(attribute_list);
  // Close our copy of the write end, so reading sees end-of-file once the child exits.
  write_pipe.reset();

  if (!created)
  {
    if (create_error == ERROR_FILE_NOT_FOUND || create_error == ERROR_PATH_NOT_FOUND)
    {
      // Not shipped before Windows 11; stop trying until the next Start().
      quiet_hours_probe_available_ = false;
      spdlog::info("DndDetectorWin: readCloudDataSettings.exe not found; Quiet Hours check off");
    }
    else
    {
      spdlog::warn("DndDetectorWin: failed to start readCloudDataSettings.exe: {}", create_error);
    }
    return std::nullopt;
  }

  UniqueHandle process(process_info.hProcess);
  CloseHandle(process_info.hThread);

  const std::array<HANDLE, 2> wait_handles = {process.get(), stop_event_.get()};
  const DWORD wait_result =
      WaitForMultipleObjects(static_cast<DWORD>(wait_handles.size()), wait_handles.data(), FALSE,
                             kQuietHoursProbeTimeoutMs);
  if (wait_result != WAIT_OBJECT_0)
  {
    TerminateProcess(process.get(), 1);
    if (wait_result != WAIT_OBJECT_0 + 1)
    {
      spdlog::warn("DndDetectorWin: readCloudDataSettings.exe did not finish within {} ms",
                   kQuietHoursProbeTimeoutMs);
    }
    return std::nullopt;
  }

  DWORD exit_code = 0;
  GetExitCodeProcess(process.get(), &exit_code);
  if (exit_code != 0)
  {
    spdlog::debug("DndDetectorWin: readCloudDataSettings.exe exited with {}", exit_code);
    return std::nullopt;
  }

  std::string output;
  std::array<char, 512> buffer{};
  DWORD bytes_read = 0;
  while (ReadFile(read_pipe.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &bytes_read,
                  nullptr) != FALSE &&
         bytes_read > 0)
  {
    output.append(buffer.data(), bytes_read);
  }
  return output;
}

const char* DndDetectorWin::QueryReasonToString(DndState state)
{
  switch (state)
  {
    case DndState::FocusActive:
      return "FocusSessionManager";
    case DndState::DoNotDisturbActive:
      return "QuietHoursSettings.selectedProfile";
    case DndState::Busy:
    case DndState::FullScreenD3D:
    case DndState::PresentationMode:
    case DndState::NotPresent:
    case DndState::QuietTime:
    case DndState::WindowsStoreApp:
      return "SHQueryUserNotificationState";
    case DndState::AcceptsNotifications:
      return "None";
  }

  return "Unknown";
}

// Factory function
std::unique_ptr<IDndDetector> CreateDndDetector()
{
  return std::make_unique<DndDetectorWin>();
}

}  // namespace blinkbreak::platform
