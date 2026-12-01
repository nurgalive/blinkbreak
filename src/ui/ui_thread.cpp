/// @file ui_thread.cpp
/// @brief Implementation of PostToUiThread().

#include "ui_thread.hpp"

#include <slint.h>

#include <atomic>
#include <utility>

namespace blinkbreak
{
namespace
{

std::atomic<int> g_pending_ui_tasks{0};

}  // namespace

void PostToUiThread(std::function<void()> task)
{
  g_pending_ui_tasks.fetch_add(1);
  slint::invoke_from_event_loop(
      [task = std::move(task)]()
      {
        // Count the task as done even if it throws, so a test pump cannot spin forever.
        struct Done
        {
          ~Done() { g_pending_ui_tasks.fetch_sub(1); }
        } done;
        if (task)
        {
          task();
        }
      });
}

int PendingUiTaskCount()
{
  return g_pending_ui_tasks.load();
}

}  // namespace blinkbreak
