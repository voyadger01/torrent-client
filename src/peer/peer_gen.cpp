#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <thread>

std::string generate_peer_id()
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
