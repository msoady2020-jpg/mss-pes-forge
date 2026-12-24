#include "mss/logger.h"
#include <ctime>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <mutex>
namespace mss {
namespace {
std::mutex g_mutex;
std::ofstream g_file;
Logger::Level g_min = Logger::Level::Info;
const char* levelName(Logger::Level l) {
  switch (l) { case Logger::Level::Debug: return "DEBUG"; case Logger::Level::Info: return "INFO";
               case Logger::Level::Warn: return "WARN"; default: return "ERROR"; }
}
std::string timestamp() {
  auto now = std::chrono::system_clock::now();
  std::time_t t = std::chrono::system_clock::to_time_t(now);
  char buf[32]; std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", std::localtime(&t));
  return buf;
}
}
void Logger::setLogFile(const std::string& path) {
  std::lock_guard<std::mutex> lk(g_mutex);
  if (g_file.is_open()) g_file.close();
  if (!path.empty()) g_file.open(path, std::ios::app);
}
void Logger::setMinLevel(Level lvl) { g_min = lvl; }
void Logger::log(Level lvl, const std::string& msg) {
  if (lvl < g_min) return;
  std::lock_guard<std::mutex> lk(g_mutex);
  std::string line = "[" + timestamp() + "] [" + levelName(lvl) + "] " + msg + "\n";
  std::fputs(line.c_str(), stderr);
  if (g_file.is_open()) { g_file << line; g_file.flush(); }
}
} // namespace mss
