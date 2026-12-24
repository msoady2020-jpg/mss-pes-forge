#include "mss/task_queue.h"
#include "mss/logger.h"
#include <condition_variable>
namespace mss {

TaskQueue::TaskQueue(int workerThreads) { (void)workerThreads; /* single worker by design for weak CPUs */ }
TaskQueue::~TaskQueue() { cancelAll(); if (worker_.joinable()) worker_.join(); }

void TaskQueue::enqueue(Task task) {
  std::lock_guard<std::mutex> lk(mutex_);
  queue_.push(std::move(task));
}
void TaskQueue::start() {
  if (running_) return;
  stop_ = false; paused_ = false; running_ = true;
  worker_ = std::thread([this] { workerLoop(); });
}
void TaskQueue::pause()  { paused_ = true;  Logger::info("Task queue paused"); }
void TaskQueue::resume() { paused_ = false; Logger::info("Task queue resumed"); }
void TaskQueue::cancelAll() {
  stop_ = true; paused_ = false;
  std::lock_guard<std::mutex> lk(mutex_);
  while (!queue_.empty()) queue_.pop();
}

void TaskQueue::workerLoop() {
  while (!stop_) {
    Task task;
    {
      std::unique_lock<std::mutex> lk(mutex_);
      if (queue_.empty()) {
        // idle wait in short slices so pause/cancel stay responsive
        lk.unlock();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        continue;
      }
      task = queue_.front(); queue_.pop();
    }
    task.status = "running";
    if (progressFn_) progressFn_(task);
    bool ok = true;
    while (task.doneSteps < task.totalSteps && !stop_) {
      while (paused_ && !stop_) std::this_thread::sleep_for(std::chrono::milliseconds(50));
      if (stop_) break;
      ok = task.step ? task.step() : true;
      if (!ok) break;
      ++task.doneSteps;
      if (progressFn_) progressFn_(task);
    }
    if (ok && task.doneSteps >= task.totalSteps) task.status = "done";
    else task.status = stop_ ? "cancelled" : "failed";
    {
      std::lock_guard<std::mutex> lk(mutex_);
      history_.push_back(task);
    }
    if (progressFn_) progressFn_(task);
  }
  running_ = false;
}

std::vector<Task> TaskQueue::snapshot() {
  std::lock_guard<std::mutex> lk(mutex_);
  return history_;
}
} // namespace mss
