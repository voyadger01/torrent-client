#include "log/logger.hpp"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <boost/test/unit_test.hpp>

BOOST_AUTO_TEST_CASE(logger_writes_levels_to_file)
{
  namespace fs = std::filesystem;
  const auto directory = fs::temp_directory_path() / "torrent-client-logger-tests";
  fs::remove_all(directory);

  torrent_client::log::Logger::getInstance().init(torrent_client::log::Destination::FILE, "unit-test",
                                                  directory.string());
  torrent_client::log::Logger::debug("debug message");
  torrent_client::log::Logger::info("info message");
  torrent_client::log::Logger::warn("warning message");
  torrent_client::log::Logger::error("error message");

  std::ifstream input(directory / "unit-test.log");
  const std::string content((std::istreambuf_iterator< char >(input)), std::istreambuf_iterator< char >());
  BOOST_CHECK(content.find("[DEBUG] debug message") != std::string::npos);
  BOOST_CHECK(content.find("[INFO] info message") != std::string::npos);
  BOOST_CHECK(content.find("[WARN] warning message") != std::string::npos);
  BOOST_CHECK(content.find("[ERROR] error message") != std::string::npos);
}
