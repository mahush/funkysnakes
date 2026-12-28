#include "snake/logger.hpp"

#include <fstream>
#include <mutex>

namespace snake {

namespace {
std::ofstream& logFile() {
  static std::ofstream file;
  return file;
}

std::mutex log_mutex;
}  // namespace

void Logger::initialize(const std::string& log_file_path) {
  const std::scoped_lock lock(log_mutex);
  if (logFile().is_open()) {
    logFile().close();
  }
  logFile().open(log_file_path, std::ios::out | std::ios::app);
}

void Logger::shutdown() {
  const std::scoped_lock lock(log_mutex);
  if (logFile().is_open()) {
    logFile().close();
  }
}

void Logger::log(const std::string& message) {
  const std::scoped_lock lock(log_mutex);
  if (logFile().is_open()) {
    logFile() << message;
    logFile().flush();
  }
}

}  // namespace snake
