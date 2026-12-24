#pragma once
#include <string>
namespace mss {

// Minimal thread-safe logger: console + optional file. No external deps.
class Logger {
public:
  enum class Level { Debug, Info, Warn, Error };
  static void setLogFile(const std::string& path);
  static void setMinLevel(Level lvl);
  static void log(Level lvl, const std::string& msg);
  static void debug(const std::string& m) { log(Level::Debug, m); }
  static void info(const std::string& m)  { log(Level::Info, m); }
  static void warn(const std::string& m)  { log(Level::Warn, m); }
  static void error(const std::string& m) { log(Level::Error, m); }
};

} // namespace mss
