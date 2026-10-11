#include "log/logger.hpp"
#include <chrono>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace torrent_client::log
{
  Logger &Logger::getInstance()
  {
    static Logger instance;
    return instance;
  }

  void Logger::init(Destination dest, const std::string &filename, const std::string &log_dir)
  {
    {
      std::lock_guard< std::mutex > lock(mutex_);
      if (configured_) {
        return;
      }

      destination_ = dest;
      if (destination_ == Destination::FILE || destination_ == Destination::BOTH) {
        std::filesystem::create_directories(log_dir);
        const std::string base_name = filename.empty() ? "torrent-client" : filename;
        file_.open(std::filesystem::path(log_dir) / (base_name + ".log"), std::ios::out | std::ios::app);
        if (!file_) {
          throw std::runtime_error("Unable to open log file");
        }
      }
      configured_ = true;
    }

    info((filename.empty() ? "torrent-client" : filename) + " initialized");
  }

  void Logger::write(std::string_view level, const std::string &message)
  {
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm local_time{};
#if defined(_WIN32)
    localtime_s(&local_time, &time);
#else
    localtime_r(&time, &local_time);
#endif

    std::ostringstream line;
    line << '[' << std::put_time(&local_time, "%Y-%m-%d %H:%M:%S") << "] [" << level << "] " << message;
    const std::string formatted = line.str();

    std::lock_guard< std::mutex > lock(mutex_);
    if (!configured_ || destination_ == Destination::CONSOLE || destination_ == Destination::BOTH) {
      std::clog << formatted << '\n';
      std::clog.flush();
    }
    if (configured_ && (destination_ == Destination::FILE || destination_ == Destination::BOTH)) {
      file_ << formatted << '\n';
      file_.flush();
    }
  }

  void Logger::info(const std::string &message)
  {
    getInstance().write("INFO", message);
  }

  void Logger::error(const std::string &message)
  {
    getInstance().write("ERROR", message);
  }

  void Logger::debug(const std::string &message)
  {
    getInstance().write("DEBUG", message);
  }

  void Logger::warn(const std::string &message)
  {
    getInstance().write("WARN", message);
  }
}
