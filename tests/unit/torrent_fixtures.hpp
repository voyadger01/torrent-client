#ifndef TORREMT_FIXTURES_HPP
#define TORREMT_FIXTURES_HPP

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <boost/test/unit_test.hpp>

namespace fs = std::filesystem;

class TorrentFixtureHelper
{
public:
  static std::string getFixturePath(const std::string &filename)
  {
    std::vector< fs::path > search_paths = {
        fs::current_path() / "fixtures" / "torrents" / filename,
        fs::current_path() / ".." / "fixtures" / "torrents" / filename,
        fs::path(__FILE__).parent_path() / ".." / "fixtures" / "torrents" / filename,
    };

    for (const auto &path : search_paths) {
      if (fs::exists(path)) {
        return path.string();
      }
    }
    throw std::runtime_error("Fixture not found: " + filename + '\n');
  }

  static std::string loadFixture(const std::string &filename)
  {
    auto path = getFixturePath(filename);
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
      throw std::runtime_error("Cannot open fixture: " + path + '\n');
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
  }
};

#endif
