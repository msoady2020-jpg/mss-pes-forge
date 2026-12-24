#pragma once
#include <atomic>
#include <functional>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <vector>
namespace mss {

// Chunked background task queue for weak hardware:
// - jobs run on ONE worker thread (configurable), UI stays responsive
// - pause / resume / cancel are supported
// - batch jobs are split into chunks so a 50-player batch can be paused mid-way
//   and resumed later without losing completed items.
struct Task {
  std::string id;
  std::string name;
  std::function<bool()> step;        // one chunk; return false to stop this task
  int totalSteps = 1;
  int doneSteps = 0;
  std::string status = "queued";     // queued | running | paused | done | cancelled | failed
};

class TaskQueue {
public:
  using ProgressFn = std::function<void(const Task&)>;
  explicit TaskQueue(int workerThreads = 1);
  ~TaskQueue();

  void setProgressCallback(ProgressFn fn) { progressFn_ = std::move(fn); }
  void enqueue(Task task);
  void start();
  void pause();
  void resume();
  void cancelAll();
  bool running() const { return running_; }
  std::vector<Task> snapshot();

private:
  void workerLoop();
  std::mutex mutex_;
  std::queue<Task> queue_;
  std::vector<Task> history_;
  std::thread worker_;
  std::atomic<bool> running_{false};
  std::atomic<bool> paused_{false};
  std::atomic<bool> stop_{false};
  ProgressFn progressFn_;
};

} // namespace mss
