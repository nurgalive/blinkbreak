// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file notification_win.cpp
/// @brief Windows toast notification implementation using WinToast.

#include "platform/windows/notification_win.hpp"

#include <wintoastlib.h>

#include <chrono>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

#include <spdlog/spdlog.h>

#include "blinkbreak/path_text.hpp"

#ifdef _WIN32
  #include <objbase.h>
  #include <shlobj.h>
  #include <windows.h>
  #include <wrl/client.h>
#endif

namespace blinkbreak::platform
{
namespace
{

/// The app name WinToast registers. It also names the Start Menu shortcut, BlinkBreak.lnk.
constexpr const wchar_t* kToastAppName = L"BlinkBreak";

std::wstring Utf8ToWide(const std::string& input)
{
#ifdef _WIN32
  if (input.empty())
  {
    return std::wstring();
  }
  const int size_needed =
      MultiByteToWideChar(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), nullptr, 0);
  if (size_needed <= 0)
  {
    return std::wstring(input.begin(), input.end());
  }
  std::wstring output(static_cast<size_t>(size_needed), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), output.data(),
                      size_needed);
  return output;
#else
  return std::wstring(input.begin(), input.end());
#endif
}

class BlinkBreakToastHandler : public WinToastLib::IWinToastHandler
{
public:
  BlinkBreakToastHandler(const ToastActions& actions,
                         std::function<void(NotificationAction)> callback)
      : actions_(actions), callback_(std::move(callback))
  {
  }

  void toastActivated() const override { Dispatch(NotificationAction::Clicked); }

  void toastActivated(int action_index) const override
  {
    Dispatch(NotificationActionFromButton(action_index, actions_));
  }

  void toastActivated(std::wstring) const override { Dispatch(NotificationAction::Clicked); }

  void toastDismissed(WinToastDismissalReason) const override
  {
    Dispatch(NotificationAction::Dismissed);
  }

  void toastFailed() const override { spdlog::error("WinToast: toast failed"); }

private:
  void Dispatch(NotificationAction action) const
  {
    if (callback_)
    {
      callback_(action);
    }
  }

  ToastActions actions_;
  std::function<void(NotificationAction)> callback_;
};

#ifdef _WIN32
/// @brief The shortcut WinToast uses: `%APPDATA%\Microsoft\Windows\Start Menu\Programs\<app>.lnk`.
/// WinToast reads the APPDATA variable, not the known folder, so this does too.
std::filesystem::path ToastShortcutPath()
{
  std::wstring appdata(MAX_PATH, L'\0');
  const DWORD length = GetEnvironmentVariableW(L"APPDATA", appdata.data(), MAX_PATH);
  if (length == 0 || length >= MAX_PATH)
  {
    return {};
  }
  appdata.resize(length);
  return std::filesystem::path(appdata) / L"Microsoft" / L"Windows" / L"Start Menu" / L"Programs" /
         (std::wstring(kToastAppName) + L".lnk");
}

std::filesystem::path CurrentExecutablePath()
{
  std::wstring buffer(MAX_PATH, L'\0');
  while (true)
  {
    const DWORD length =
        GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0)
    {
      return {};
    }
    if (length < buffer.size())
    {
      buffer.resize(length);
      return buffer;
    }
    buffer.resize(buffer.size() * 2);
  }
}

/// @brief Whether two paths name the same file. Falls back to a case-insensitive comparison of
/// the paths when either file is missing.
bool SameExecutable(const std::filesystem::path& a, const std::filesystem::path& b)
{
  std::error_code ec;
  if (std::filesystem::equivalent(a, b, ec) && !ec)
  {
    return true;
  }
  const std::wstring left = a.lexically_normal().wstring();
  const std::wstring right = b.lexically_normal().wstring();
  return CompareStringOrdinal(left.c_str(), static_cast<int>(left.size()), right.c_str(),
                              static_cast<int>(right.size()), TRUE) == CSTR_EQUAL;
}

/// @brief Reads the target path of a `.lnk` file. COM must be initialized on this thread.
std::optional<std::filesystem::path> ReadShortcutTarget(const std::filesystem::path& shortcut)
{
  Microsoft::WRL::ComPtr<IShellLinkW> link;
  if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))))
  {
    return std::nullopt;
  }
  Microsoft::WRL::ComPtr<IPersistFile> file;
  if (FAILED(link.As(&file)) || FAILED(file->Load(shortcut.c_str(), STGM_READ)))
  {
    return std::nullopt;
  }
  std::wstring target(32768, L'\0');
  if (link->GetPath(target.data(), static_cast<int>(target.size()), nullptr, SLGP_RAWPATH) !=
          S_OK ||
      target[0] == L'\0')
  {
    return std::nullopt;
  }
  target.resize(wcslen(target.c_str()));
  return std::filesystem::path(target);
}
#endif

/// @brief Shows toasts through WinToast.
class WinToastBackend final : public IToastBackend
{
public:
  [[nodiscard]] bool IsCompatible() const override { return WinToastLib::WinToast::isCompatible(); }

  bool Initialize() override
  {
    auto* toast = WinToastLib::WinToast::instance();
    toast->setAppName(kToastAppName);
    const auto aumi = WinToastLib::WinToast::configureAUMI(L"BlinkBreak", L"BlinkBreak",
                                                           L"BreakReminder", L"1.0");
    toast->setAppUserModelId(aumi);

#ifdef _WIN32
    const auto shortcut = ToastShortcutPath();
    const auto executable = CurrentExecutablePath();
    if (!shortcut.empty() && !executable.empty())
    {
      static_cast<void>(RemoveShortcutToOtherExecutable(shortcut, executable));
    }
#endif

    if (!toast->initialize())
    {
      spdlog::error("WinToast: initialize failed");
      return false;
    }
    return true;
  }

  int64_t Show(const std::string& title, const std::string& message, const ToastActions& actions,
               std::function<void(NotificationAction)> on_action) override
  {
    WinToastLib::WinToastTemplate templ(WinToastLib::WinToastTemplate::Text02);
    templ.setTextField(Utf8ToWide(title), WinToastLib::WinToastTemplate::FirstLine);
    templ.setTextField(Utf8ToWide(message), WinToastLib::WinToastTemplate::SecondLine);
    templ.setDuration(WinToastLib::WinToastTemplate::Duration::Short);
    // NotificationActionFromButton relies on this order.
    if (actions.skip)
    {
      templ.addAction(L"Skip break");
    }
    if (actions.snooze)
    {
      templ.addAction(L"Snooze break");
    }

    auto* handler = new BlinkBreakToastHandler(actions, std::move(on_action));
    WinToastLib::WinToast::WinToastError error = WinToastLib::WinToast::NoError;
    const auto id = WinToastLib::WinToast::instance()->showToast(templ, handler, &error);
    if (id < 0)
    {
      spdlog::error("WinToast: showToast failed (error={})", static_cast<int>(error));
      return -1;
    }
    return static_cast<int64_t>(id);
  }

  void Hide(int64_t toast_id) override { WinToastLib::WinToast::instance()->hideToast(toast_id); }
};

}  // namespace

NotificationAction NotificationActionFromButton(int button_index, const ToastActions& actions)
{
  if (actions.skip)
  {
    if (button_index == 0)
    {
      return NotificationAction::SkipBreak;
    }
    --button_index;
  }
  if (actions.snooze && button_index == 0)
  {
    return NotificationAction::SnoozeBreak;
  }
  return NotificationAction::Clicked;
}

bool RemoveShortcutToOtherExecutable(const std::filesystem::path& shortcut,
                                     const std::filesystem::path& executable)
{
#ifdef _WIN32
  std::error_code ec;
  if (!std::filesystem::is_regular_file(shortcut, ec))
  {
    return false;
  }

  const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  const auto target = ReadShortcutTarget(shortcut);
  if (SUCCEEDED(com))
  {
    CoUninitialize();
  }

  if (!target)
  {
    spdlog::warn("WinToast: cannot read the target of {}", PathToUtf8(shortcut));
    return false;
  }
  if (SameExecutable(*target, executable))
  {
    return false;
  }

  // A virus scanner or the search indexer can hold the file open for a moment. This runs on
  // the toast worker thread, so waiting a little blocks nobody.
  constexpr int kRemoveAttempts = 10;
  bool removed = false;
  for (int attempt = 0; attempt < kRemoveAttempts && !removed; ++attempt)
  {
    if (attempt > 0)
    {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    removed = std::filesystem::remove(shortcut, ec) && !ec;
  }
  if (!removed)
  {
    spdlog::warn("WinToast: cannot remove {}, which starts {}: {}", PathToUtf8(shortcut),
                 PathToUtf8(*target), ec.message());
    return false;
  }
  spdlog::info("WinToast: removed {}, which started {}; it is created again for {}",
               PathToUtf8(shortcut), PathToUtf8(*target), PathToUtf8(executable));
  return true;
#else
  static_cast<void>(shortcut);
  static_cast<void>(executable);
  return false;
#endif
}

NotificationManagerWin::NotificationManagerWin(std::unique_ptr<IToastBackend> backend)
    : backend_(backend ? std::move(backend) : std::make_unique<WinToastBackend>())
{
}

NotificationManagerWin::~NotificationManagerWin()
{
  StopWorker();
}

void NotificationManagerWin::EnsureWorker()
{
  std::lock_guard lock(queue_mutex_);
  if (worker_started_)
  {
    return;
  }

  worker_running_.store(true);
  worker_thread_ = std::thread(
      [this]()
      {
#ifdef _WIN32
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
#endif
        while (true)
        {
          std::function<void()> task;
          {
            std::unique_lock queue_lock(queue_mutex_);
            queue_cv_.wait(queue_lock,
                           [this]() { return !tasks_.empty() || !worker_running_.load(); });
            if (!worker_running_.load() && tasks_.empty())
            {
              break;
            }
            task = std::move(tasks_.front());
            tasks_.pop();
          }
          if (task)
          {
            task();
          }
        }
#ifdef _WIN32
        if (SUCCEEDED(hr))
        {
          CoUninitialize();
        }
#endif
      });
  worker_started_ = true;
}

void NotificationManagerWin::StopWorker()
{
  {
    std::lock_guard lock(queue_mutex_);
    if (!worker_started_)
    {
      return;
    }
    worker_running_.store(false);
  }
  queue_cv_.notify_all();
  if (worker_thread_.joinable())
  {
    worker_thread_.join();
  }
  worker_started_ = false;
}

void NotificationManagerWin::EnqueueTask(std::function<void()> task)
{
  EnsureWorker();
  {
    std::lock_guard lock(queue_mutex_);
    tasks_.push(std::move(task));
  }
  queue_cv_.notify_one();
}

bool NotificationManagerWin::Initialize()
{
  EnsureWorker();

  auto promise = std::make_shared<std::promise<bool>>();
  auto future = promise->get_future();

  EnqueueTask(
      [this, promise]()
      {
        std::lock_guard lock(mutex_);
        if (initialized_)
        {
          promise->set_value(true);
          return;
        }

        if (!backend_->IsCompatible())
        {
          spdlog::warn("WinToast: system not compatible");
          promise->set_value(false);
          return;
        }

        initialized_ = backend_->Initialize();
        promise->set_value(initialized_);
      });

  return future.get();
}

int64_t NotificationManagerWin::Show(const std::string& title, const std::string& message,
                                     const ToastActions& actions)
{
  EnsureWorker();

  auto promise = std::make_shared<std::promise<int64_t>>();
  auto future = promise->get_future();

  EnqueueTask(
      [this, title, message, actions, promise]()
      {
        std::function<void(NotificationAction)> callback;
        {
          std::lock_guard lock(mutex_);
          if (!initialized_)
          {
            spdlog::warn("WinToast: Show called before Initialize");
            promise->set_value(-1);
            return;
          }
          callback = on_action_;
        }

        promise->set_value(backend_->Show(title, message, actions, std::move(callback)));
      });

  return future.get();
}

void NotificationManagerWin::Hide(int64_t toast_id)
{
  if (toast_id < 0)
  {
    return;
  }

  EnqueueTask([this, toast_id]() { backend_->Hide(toast_id); });
}

void NotificationManagerWin::SetOnAction(std::function<void(NotificationAction)> callback)
{
  std::lock_guard lock(mutex_);
  on_action_ = std::move(callback);
}

bool NotificationManagerWin::IsSupported() const
{
  return backend_->IsCompatible();
}

std::unique_ptr<INotificationManager> CreateNotificationManager()
{
  return std::make_unique<NotificationManagerWin>();
}

}  // namespace blinkbreak::platform
