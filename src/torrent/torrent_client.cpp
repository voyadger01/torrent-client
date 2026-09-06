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

void TorrentClient::start()
{
  if (running_) {
    Logger::warn("Client already running");
    return;
  }
  Logger::info("Starting torrent client...");
  if (!load_torrent()) {
    Logger::error("Failed to load torrent");
    return;
  }

  piece_manager_ = std::make_unique< PieceManager >(torrent_->getPiecesArray(), torrent_->getPieceLength(),
                                                    torrent_->getTotalLength());
  file_manager_ = std::make_unique< FileManager >(*torrent_, download_dir_);
  load_state();

  piece_manager_->set_on_piece_completed(std::bind(&TorrentClient::on_piece_completed, this, std::placeholders::_1));
  piece_manager_->set_on_piece_corrupted(std::bind(&TorrentClient::on_piece_corrupted, this, std::placeholders::_1));
  piece_manager_->set_on_complete(std::bind(&TorrentClient::on_download_complete, this));
  tracker_ = std::make_unique< TrackerClient >(torrent_->getAnnounce(), peer_id_);

  running_ = true;
  paused_ = false;
  complete_ = false;
  io_thread_ = std::make_unique< std::thread >([this]() {
    io_context_.run();
  });

  stats_timer_ = std::make_unique< boost::asio::steady_timer >(io_context_);
  stats_timer_->expires_after(std::chrono::milliseconds(100));
  stats_timer_->async_wait([this](const boost::system::error_code &error) {
    if (!error && running_) {
      update_stats();
      stats_timer_->expires_after(std::chrono::seconds(1));
      stats_timer_->async_wait([this](const boost::system::error_code &e) {
        if (!e && running_)
          update_stats();
      });
    }
  });

  timeout_timer_ = std::make_unique< boost::asio::steady_timer >(io_context_);
  timeout_timer_->expires_after(std::chrono::seconds(30));
  timeout_timer_->async_wait([this](const boost::system::error_code &error) {
    if (!error && running_) {
      check_timeouts();
      timeout_timer_->expires_after(std::chrono::seconds(30));
      timeout_timer_->async_wait([this](const boost::system::error_code &e) {
        if (!e && running_)
          check_timeouts();
      });
    }
  });

  fetch_peers();
  Logger::info("Torrent client started successfully");
}

void TorrentClient::stop()
{
  if (!running_) {
    return;
  }
  Logger::info("Stopping torrent client...");
  running_ = false;
  if (stats_timer_) {
    stats_timer_->cancel();
    stats_timer_.reset();
  }
  if (timeout_timer_) {
    timeout_timer_->cancel();
    timeout_timer_.reset();
  }
  for (auto &[id, peer] : peers_) {
    if (peer.connection) {
      peer.connection->stop();
    }
  }
  peers_.clear();
  save_state();
  io_context_.stop();
  if (io_thread_ && io_thread_->joinable()) {
    io_thread_->join();
  }
  Logger::info("Torrent client stopped");
}

void TorrentClient::pause()
{
  if (!running_) {
    Logger::warn("Client not running, cannot pause");
    return;
  }
  paused_ = true;
  Logger::info("Download paused");
}

void TorrentClient::resume()
{
  if (!running_) {
    Logger::warn("Client not running, cannot resume");
    return;
  }
  paused_ = false;
  Logger::info("Download resumed");
  assign_work_to_peers();
}

DownloadStats TorrentClient::get_stats() const
{
  std::lock_guard< std::mutex > lock(stats_mutex_);
  return stats_;
}

bool TorrentClient::is_complete() const
{
  return complete_.load();
}

bool TorrentClient::is_running() const
{
  return running_.load();
}

void TorrentClient::set_on_progress(std::function< void(const DownloadStats &) > callback)
{
  on_progress_ = std::move(callback);
}

void TorrentClient::set_on_complete(std::function< void() > callback)
{
  on_complete_ = std::move(callback);
}

void TorrentClient::set_on_error(std::function< void(const std::string &) > callback)
{
  on_error_ = std::move(callback);
}
