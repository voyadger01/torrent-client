#ifndef LOGGER_HPP
#define LOGGER_HPP

#define SPDLOG_COMPILED_LIB

#include <memory>
#include <spdlog/logger.h>
#include <string>
#include "log_dest.hpp"

class Logger
{
private:
  std::shared_ptr< spdlog::logger > logger_;
  bool initialized_;

  Logger();
  ~Logger() = default;
public:
  static Logger& getInstance();
  void init(LOG_DESTINATION dest = LOG_DESTINATION::BOTH, const std::string& filename = "", const std::string& log_dir = "logs");
  std::shared_ptr< spdlog::logger > get();
  static void info(const std::string&);
  static void error(const std::string&);
  static void debug(const std::string&);
  static void warn(const std::string&);
};

#endif
