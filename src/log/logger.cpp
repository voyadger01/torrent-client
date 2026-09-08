#include "log/logger.hpp"

#include <spdlog/spdlog-inl.h>
#include <spdlog/sinks/stdout_color_sinks-inl.h>
#include <spdlog/sinks/rotating_file_sink-inl.h>

#include <filesystem>
#include <vector>

Logger::Logger() : initialized_(false) {}

std::shared_ptr<spdlog::logger> Logger::get() {
  if (!initialized_) {
    init();
  }
  return logger_;
}

Logger &Logger::getInstance() {
  static Logger instance;
  return instance;
}

void Logger::info(const std::string &msg) { getInstance().get()->info(msg); }
void Logger::warn(const std::string &msg) { getInstance().get()->warn(msg); }
void Logger::debug(const std::string &msg) {
  getInstance().get()->debug(msg);
}
void Logger::error(const std::string &msg) {
  getInstance().get()->error(msg);
}

void Logger::init(LOG_DESTINATION dest, const std::string &filename, const std::string &log_dir) {
  if (initialized_) {
    return;
  }
  bool use_console =
      (dest == LOG_DESTINATION::CONSOLE || dest == LOG_DESTINATION::BOTH);
  bool use_file =
      (dest == LOG_DESTINATION::FILE || dest == LOG_DESTINATION::BOTH);
  if (use_file) {
    std::filesystem::create_directories(log_dir);
  }
  std::vector<spdlog::sink_ptr> sinks;

  if (use_console) {
    auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    console_sink->set_pattern("[%Y-%m-%d %H:%M:%S] [%^%l%$] %v");
    sinks.push_back(console_sink);
  }

  if (use_file) {
    auto fname = log_dir + "/" + filename + ".log";
    auto file_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
      fname,
      1024 * 1024 * 10,
      5
    );
    file_sink->set_pattern("[%Y-%m-%d %H:%M:%S] [%l] [%t] %v");
    sinks.push_back(file_sink);
  }
  if (sinks.empty()) {
    auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    console_sink->set_pattern("[%Y-%m-%d %H:%M:%S] [%^%l%$] %v");
    sinks.push_back(console_sink);
  }
  logger_ = std::make_shared< spdlog::logger >(filename, sinks.begin(), sinks.end());
  logger_->set_level(spdlog::level::debug);
  spdlog::set_default_logger(logger_);
  initialized_ = true;
  logger_->info("{} initialized",filename);
}
