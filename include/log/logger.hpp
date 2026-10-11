#ifndef LOGGER_HPP
#define LOGGER_HPP

#include <fstream>
#include <mutex>
#include <string>
#include <string_view>
#include "log_dest.hpp"

namespace torrent_client::log
{
  class Logger
  {
  private:
    bool configured_ = false;
    Destination destination_ = Destination::CONSOLE;
    std::ofstream file_;
    std::mutex mutex_;

    Logger() = default;
    ~Logger() = default;
    void write(std::string_view level, const std::string &message);

  public:
    Logger(const Logger &) = delete;
    Logger &operator=(const Logger &) = delete;

    static Logger &getInstance();
    void init(Destination dest = Destination::BOTH, const std::string &filename = "",
              const std::string &log_dir = "logs");
    static void info(const std::string &message);
    static void error(const std::string &message);
    static void debug(const std::string &message);
    static void warn(const std::string &message);
  };
}

#endif
