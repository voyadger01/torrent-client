#include "torrent_client.hpp"
#include "log/logger.hpp"
#include "tracker/peer_utils.hpp"

TorrentClient::TorrentClient(const std::string &torrent_path, const std::string &download_dir, int max_peers):
  state_file_path_(torrent_path + ".state"),
  torrent_path_(torrent_path),
  download_dir_(download_dir),
  max_peers_(max_peers),
  listening_port_(DEFAULT_LISTENING_PORT),
  stats_start_time_(std::chrono::steady_clock::now()),
  previous_stats_time_(std::chrono::steady_clock::now()),
  last_save_time_(std::chrono::steady_clock::now())
{

  Logger::info("TorrentClient created");
  Logger::info("  - Torrent: " + torrent_path);
  Logger::info("  - Download dir: " + download_dir);
  Logger::info("  - Max peers: " + std::to_string(max_peers));
  peer_id_ = peer_utils::generate_peer_id();
}

TorrentClient::~TorrentClient()
{
  stop();
}
