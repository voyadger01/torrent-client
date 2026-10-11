#include "tracker/peer_utils.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <ios>
#include <random>
#include <sstream>
#include <string>
#include <thread>

namespace torrent_client::tracker
{
  std::string utils::generate_peer_id()
  {
    const std::string prefix = "-NT0001-";
    uint64_t seed = std::chrono::steady_clock::now().time_since_epoch().count();
    seed ^= std::random_device{}();
    seed ^= std::hash< std::thread::id >{}(std::this_thread::get_id());
    seed ^= reinterpret_cast< uintptr_t >(&seed);
    std::mt19937 gen(static_cast< unsigned int >(seed));
    std::uniform_int_distribution<> dis(0, 255);

    std::array< char, 20 > peer_id;
    std::copy(prefix.begin(), prefix.end(), peer_id.begin());
    for (size_t i = 8; i < 20; i++) {
      peer_id[i] = static_cast< char >(dis(gen));
    }

    return std::string(peer_id.data(), peer_id.size());
  }

  std::string utils::encode_url(const std::string &data)
  {
    std::stringstream oss;
    oss.fill('0');
    oss << std::hex << std::uppercase;
    for (unsigned char c : data) {
      const bool ascii_alphanumeric = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
      if (ascii_alphanumeric || c == '-' || c == '_' || c == '.' || c == '~') {
        oss << static_cast< char >(c);
      } else {
        oss << '%' << std::setw(2) << static_cast< int >(c);
      }
    }
    return oss.str();
  }
}
