#include "torrent_client.hpp"
#include "log/logger.hpp"
#include "torrent_parser.hpp"
#include "tracker/peer_utils.hpp"

TorrentClient::TorrentClient(const std::string &torrent_path, const std::string &download_dir, int max_peers):
  torrent_path_(torrent_path),
  download_dir_(download_dir),
  max_peers_(max_peers),
  listening_port_(DEFAULT_LISTENING_PORT),
  state_file_path_(torrent_path + ".state"),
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
  load_resume_state();
  setup_event_handlers();
  tracker_ = std::make_unique< TrackerClient >(torrent_->getAnnounce(), peer_id_);
  running_ = true;
  paused_ = false;
  complete_ = false;
  start_io_thread();
  start_timers();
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

bool TorrentClient::load_torrent()
{
  try {
    TorrentParser torrent_parser;
    torrent_ = std::make_unique< TorrentFile >(torrent_parser.parseFromFile(torrent_path_));

    Logger::info("Torrent loaded: " + torrent_->getName());
    Logger::info("  - Size: " + torrent_->getSizeStr());
    Logger::info("  - Pieces: " + std::to_string(torrent_->getPiecesArray().size()));
    Logger::info("  - Piece length: " + torrent_->getPieceLengthStr());
    Logger::info("  - Info hash: " + torrent_->getInfoHashHex());

    return true;

  } catch (const std::exception &e) {
    Logger::error("Exception while loading torrent: " + std::string(e.what()));
    return false;
  }
}

void TorrentClient::setup_event_handlers()
{
  piece_manager_->set_on_piece_completed(std::bind(&TorrentClient::on_piece_completed, this, std::placeholders::_1));
  piece_manager_->set_on_piece_corrupted(std::bind(&TorrentClient::on_piece_corrupted, this, std::placeholders::_1));
  piece_manager_->set_on_complete(std::bind(&TorrentClient::on_download_complete, this));
}

void TorrentClient::start_io_thread()
{
  io_thread_ = std::make_unique< std::thread >([this]() {
    io_context_.run();
  });
}

void TorrentClient::start_timers()
{
  schedule_stats_update();
  schedule_timeout_check();
}

void TorrentClient::load_resume_state()
{
  if (state_loaded_) {
    return;
  }
  if (!piece_manager_) {
    return;
  }
  try {
    piece_manager_->load_state(state_file_path_);
    state_loaded_ = true;
    Logger::info("State loaded");
  } catch (const std::exception &e) {
    Logger::info("No state file found or error loading: " + std::string(e.what()));
  }
}

void TorrentClient::schedule_stats_update()
{
  stats_timer_ = std::make_unique< boost::asio::steady_timer >(io_context_);
  stats_timer_->expires_after(std::chrono::milliseconds(100));
  stats_timer_->async_wait([this](const boost::system::error_code &error) {
    on_stats_timer(error);
  });
}

void TorrentClient::schedule_timeout_check()
{
  timeout_timer_ = std::make_unique< boost::asio::steady_timer >(io_context_);
  timeout_timer_->expires_after(std::chrono::seconds(30));
  timeout_timer_->async_wait([this](const boost::system::error_code &error) {
    on_timeout_timer(error);
  });
}

void TorrentClient::on_stats_timer(const boost::system::error_code &error)
{
  if (error || !running_) {
    return;
  }
  update_stats();

  stats_timer_->expires_after(std::chrono::seconds(1));
  stats_timer_->async_wait([this](const boost::system::error_code &e) {
    if (!e && running_)
      update_stats();
  });
}

void TorrentClient::on_timeout_timer(const boost::system::error_code &error)
{
  if (error || !running_) {
    return;
  }

  check_timeouts();

  timeout_timer_->expires_after(std::chrono::seconds(30));
  timeout_timer_->async_wait([this](const boost::system::error_code &e) {
    if (!e && running_)
      check_timeouts();
  });
}

void TorrentClient::fetch_peers()
{
  if (!tracker_) {
    Logger::error("Tracker not initialized");
    return;
  }
  Logger::info("Fetching peers from tracker...");

  try {
    auto resp = tracker_->announce(torrent_->getInfoHashBytesStr(), torrent_->getTotalLength());
    auto peers = resp.peers;
    Logger::info("Got " + std::to_string(peers.size()) + " peers from tracker");
    for (const auto &peer : peers) {
      pending_peers_.push_back(peer);
    }
    connect_to_peers(pending_peers_);
  } catch (const std::exception &e) {
    Logger::error("Failed to fetch peers: " + std::string(e.what()));
    if (on_error_) {
      on_error_("Failed to fetch peers: " + std::string(e.what()));
    }
  }
}

void TorrentClient::connect_to_peers(const std::vector< Peer > &peers)
{
  int connections_to_make = std::min(max_peers_ - static_cast< int >(peers_.size()), static_cast< int >(peers.size()));
  if (connections_to_make <= 0) {
    return;
  }

  Logger::info("Connecting to " + std::to_string(connections_to_make) + " peers...");
  for (int i = 0; i < connections_to_make && i < static_cast< int >(peers.size()); ++i) {
    create_peer_connection(peers[i]);
  }
  if (connections_to_make > 0) {
    pending_peers_.erase(pending_peers_.begin(), pending_peers_.begin() + connections_to_make);
  }
}

void TorrentClient::create_peer_connection(const Peer &peer)
{
  int peer_id = next_peer_id_++;
  auto conn = std::make_shared< PeerConnection >(io_context_, peer, torrent_->getInfoHashBytesStr(), peer_id_);
  setup_peer_callbacks(conn, peer_id);
  add_peer_context(peer_id, peer, conn);
  conn->start();
}

void TorrentClient::setup_peer_callbacks(std::shared_ptr< PeerConnection > conn, int peer_id)
{
  conn->set_on_bitfield([this, peer_id](const std::vector< bool > &bitfield) {
    on_peer_bitfield(peer_id, bitfield);
  });
  conn->set_on_have([this, peer_id](int piece_index) {
    on_peer_have(peer_id, piece_index);
  });
  conn->set_on_piece([this, peer_id](int piece_index, int offset, const std::vector< uint8_t > &data) {
    on_peer_piece(peer_id, piece_index, offset, data);
  });
  conn->set_on_unchoke([this, peer_id]() {
    on_peer_unchoke(peer_id);
  });
  conn->set_on_choke([this, peer_id]() {
    on_peer_choke(peer_id);
  });
  conn->set_on_disconnect([this, peer_id]() {
    on_peer_disconnect(peer_id);
  });
  conn->set_on_error([this, peer_id](int, const std::string &error) {
    on_peer_error(peer_id, error);
  });
}

void TorrentClient::add_peer_context(int peer_id, const Peer &peer, std::shared_ptr< PeerConnection > conn)
{
  PeerContext ctx;
  ctx.connection = conn;
  ctx.peer_id = peer_id;
  ctx.ip = peer.ip;
  ctx.port = peer.port;
  ctx.connected = false;
  ctx.choked = true;
  ctx.interested = false;
  ctx.last_activity = std::chrono::steady_clock::now();
  ctx.bytes_downloaded = 0;
  ctx.speed = 0;

  peers_[peer_id] = ctx;
}

void TorrentClient::refill_peers_if_needed()
{
  int active = 0;
  for (const auto &[id, ctx] : peers_) {
    if (ctx.connected && !ctx.choked) {
      active++;
    }
  }
  if (active < max_peers_ / 2 && !pending_peers_.empty() && !complete_) {
    Logger::info("Refilling peers...");
    connect_to_peers(pending_peers_);
  }
}

void TorrentClient::remove_peer(int peer_id)
{
  auto it = peers_.find(peer_id);
  if (it == peers_.end()) {
    return;
  }
  Logger::info("Peer " + std::to_string(peer_id) + " disconnected (" + it->second.ip + ":"
               + std::to_string(it->second.port) + ")");
  piece_manager_->remove_peer(peer_id);
  peers_.erase(it);
  if (!pending_peers_.empty() && !complete_) {
    connect_to_peers(pending_peers_);
  }
}

void TorrentClient::assign_work_to_peers()
{
  if (paused_ || complete_) {
    return;
  }

  std::lock_guard< std::mutex > lock(stats_mutex_);

  for (auto &[id, ctx] : peers_) {
    if (!is_peer_available(ctx)) {
      continue;
    }
    auto bitfield = ctx.connection->get_bitfield();
    if (bitfield.empty()) {
      continue;
    }
    if (!ctx.interested) {
      if (peer_has_needed_piece(ctx)) {
        ctx.connection->send_interested();
        ctx.interested = true;
      }
      {
        continue;
      }
    }

    request_next_block_from_peer(ctx, bitfield);
  }
}

bool TorrentClient::is_peer_available(const PeerContext &ctx) const
{
  return ctx.connected && !ctx.choked && ctx.connection != nullptr;
}

bool TorrentClient::peer_has_needed_piece(const PeerContext &ctx)
{
  const auto &bitfield = ctx.connection->get_bitfield();
  for (int i = 0; i < static_cast< int >(bitfield.size()); ++i) {
    if (bitfield[i] && !piece_manager_->is_piece_complete(i)) {
      return true;
    }
  }
  return false;
}

void TorrentClient::request_next_block_from_peer(PeerContext &ctx, const std::vector< bool > &bitfield)
{
  auto block = piece_manager_->get_next_block();
  if (block.piece_index < 0) {
    return;
  }
  if (block.piece_index >= static_cast< int >(bitfield.size()) || !bitfield[block.piece_index]) {
    return;
  }
  ctx.connection->request_block(block.piece_index, block.offset, block.length);
  ctx.last_activity = std::chrono::steady_clock::now();
}
