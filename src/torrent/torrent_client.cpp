#include "torrent/torrent_client.hpp"
#include "log/logger.hpp"
#include "torrent/torrent_parser.hpp"
#include "tracker/peer_utils.hpp"

namespace torrent_client::torrent
{
  Client::Client(const std::string &torrent_path, const std::string &download_dir, int max_peers):
    torrent_path_(torrent_path),
    download_dir_(download_dir),
    max_peers_(max_peers),
    listening_port_(DEFAULT_LISTENING_PORT),
    state_file_path_(torrent_path + ".state"),
    stats_start_time_(std::chrono::steady_clock::now()),
    previous_stats_time_(std::chrono::steady_clock::now()),
    last_save_time_(std::chrono::steady_clock::now())
  {

    log::Logger::info("Client created");
    log::Logger::info("  - Torrent: " + torrent_path);
    log::Logger::info("  - Download dir: " + download_dir);
    log::Logger::info("  - Max peers: " + std::to_string(max_peers));
    stats_.eta = "N/A";
    peer_id_ = tracker::utils::generate_peer_id();
  }

  Client::~Client()
  {
    stop();
  }

  void Client::start()
  {
    if (running_) {
      log::Logger::warn("Client already running");
      return;
    }
    if (io_thread_ && io_thread_->joinable()) {
      if (io_thread_->get_id() == std::this_thread::get_id()) {
        log::Logger::warn("Cannot restart client from its own I/O thread");
        return;
      }

      stop();
    }
    log::Logger::info("Starting torrent client...");
    io_context_.restart();

    if (!load_torrent()) {
      log::Logger::error("Failed to load torrent");
      return;
    }

    piece_manager_ = std::make_unique< piece::Manager >(torrent_->getPiecesArray(), torrent_->getPieceLength(),
                                                        torrent_->getTotalLength());
    file_manager_ = std::make_unique< file::Manager >(*torrent_, download_dir_);
    state_loaded_ = false;
    load_resume_state();
    setup_event_handlers();
    if (piece_manager_->is_complete()) {
      complete_ = true;
      running_ = false;
      on_download_complete();
      return;
    }
    tracker_ = std::make_unique< tracker::Client >(torrent_->getAnnounce(), peer_id_);
    running_ = true;
    paused_ = false;
    complete_ = false;
    start_timers();
    boost::asio::post(io_context_, [this]() {
      fetch_peers();
    });
    start_io_thread();
    log::Logger::info("Torrent client started successfully");
  }

  void Client::stop()
  {
    const bool was_running = running_.exchange(false);
    if (!was_running && (!io_thread_ || !io_thread_->joinable())) {
      return;
    }
    log::Logger::info("Stopping torrent client...");

    if (stats_timer_) {
      stats_timer_->cancel();
    }
    if (timeout_timer_) {
      timeout_timer_->cancel();
    }
    if (tracker_timer_) {
      tracker_timer_->cancel();
    }
    io_context_.stop();

    if (io_thread_ && io_thread_->joinable() && io_thread_->get_id() == std::this_thread::get_id()) {
      save_state();
      return;
    }
    if (io_thread_ && io_thread_->joinable()) {
      io_thread_->join();
    }

    std::vector< std::shared_ptr< peer::Connection > > connections;
    connections.reserve(peers_.size());
    for (auto &[id, ctx] : peers_) {
      if (ctx.connection) {
        ctx.connection->set_on_bitfield({});
        ctx.connection->set_on_have({});
        ctx.connection->set_on_piece({});
        ctx.connection->set_on_unchoke({});
        ctx.connection->set_on_choke({});
        ctx.connection->set_on_ready({});
        ctx.connection->set_on_disconnect({});
        ctx.connection->set_on_error({});
        connections.push_back(ctx.connection);
      }
    }
    peers_.clear();
    pending_peers_.clear();
    for (const auto &connection : connections) {
      connection->stop();
    }

    stats_timer_.reset();
    timeout_timer_.reset();
    tracker_timer_.reset();
    save_state();
    log::Logger::info("Torrent client stopped");
  }

  void Client::pause()
  {
    if (!running_) {
      log::Logger::warn("Client not running, cannot pause");
      return;
    }
    paused_ = true;
    log::Logger::info("Download paused");
  }

  void Client::resume()
  {
    if (!running_) {
      log::Logger::warn("Client not running, cannot resume");
      return;
    }
    paused_ = false;
    log::Logger::info("Download resumed");
    boost::asio::post(io_context_, [this]() {
      if (running_ && !paused_) {
        assign_work_to_peers();
      }
    });
  }

  Stats Client::get_stats() const
  {
    std::lock_guard< std::mutex > lock(stats_mutex_);
    return stats_;
  }

  bool Client::is_complete() const
  {
    return complete_.load();
  }

  bool Client::is_running() const
  {
    return running_.load();
  }

  void Client::set_on_progress(std::function< void(const Stats &) > callback)
  {
    on_progress_ = std::move(callback);
  }

  void Client::set_on_complete(std::function< void() > callback)
  {
    on_complete_ = std::move(callback);
  }

  void Client::set_on_error(std::function< void(const std::string &) > callback)
  {
    on_error_ = std::move(callback);
  }

  bool Client::load_torrent()
  {
    try {
      Parser torrent_parser;
      torrent_ = std::make_unique< File >(torrent_parser.parseFromFile(torrent_path_));

      log::Logger::info("Torrent loaded: " + torrent_->getName());
      log::Logger::info("  - Size: " + torrent_->getSizeStr());
      log::Logger::info("  - Pieces: " + std::to_string(torrent_->getPiecesArray().size()));
      log::Logger::info("  - Piece length: " + torrent_->getPieceLengthStr());
      log::Logger::info("  - Info hash: " + torrent_->getInfoHashHex());

      return true;

    } catch (const std::exception &e) {
      log::Logger::error("Exception while loading torrent: " + std::string(e.what()));
      return false;
    }
  }

  void Client::setup_event_handlers()
  {
    piece_manager_->set_on_piece_completed(std::bind(&Client::on_piece_completed, this, std::placeholders::_1));
    piece_manager_->set_on_piece_corrupted(std::bind(&Client::on_piece_corrupted, this, std::placeholders::_1));
    piece_manager_->set_on_complete(std::bind(&Client::on_download_complete, this));
  }

  void Client::start_io_thread()
  {
    io_thread_ = std::make_unique< std::thread >([this]() {
      io_context_.run();
    });
  }

  void Client::start_timers()
  {
    schedule_stats_update();
    schedule_timeout_check();
    schedule_tracker_update();
  }

  void Client::load_resume_state()
  {
    if (state_loaded_) {
      return;
    }
    if (!piece_manager_) {
      return;
    }
    try {
      piece_manager_->load_state(state_file_path_);
      const int64_t piece_length = torrent_->getPieceLength();
      const uint64_t total_size = static_cast< uint64_t >(torrent_->getTotalLength());
      for (const int piece_index : piece_manager_->get_saved_completed_pieces()) {
        const uint64_t offset = static_cast< uint64_t >(piece_index) * static_cast< uint64_t >(piece_length);
        const uint64_t length = std::min< uint64_t >(static_cast< uint64_t >(piece_length), total_size - offset);
        const auto data = file_manager_->read_data(offset, static_cast< size_t >(length));
        if (!piece_manager_->restore_piece_data(piece_index, data)) {
          log::Logger::warn("Saved piece " + std::to_string(piece_index)
                            + " failed disk/hash validation and will be downloaded again");
        }
      }
      state_loaded_ = true;
      log::Logger::info("Resume state loaded and verified");
    } catch (const std::exception &e) {
      log::Logger::info("No state file found or error loading: " + std::string(e.what()));
    }
  }

  void Client::fetch_peers()
  {
    if (!tracker_) {
      log::Logger::error("Tracker not initialized");
      return;
    }
    log::Logger::info("Fetching peers from tracker...");

    try {
      auto resp = tracker_->announce(torrent_->getInfoHashBytesStr(), torrent_->getTotalLength());
      auto peers = resp.peers;
      log::Logger::info("Got " + std::to_string(peers.size()) + " peers from tracker");
      for (const auto &peer : peers) {
        bool exists = false;
        for (const auto &[id, ctx] : peers_) {
          if (ctx.ip == peer.ip && ctx.port == peer.port) {
            exists = true;
            break;
          }
        }
        if (!exists) {
          for (const auto &pending : pending_peers_) {
            if (pending.ip == peer.ip && pending.port == peer.port) {
              exists = true;
              break;
            }
          }
        }
        if (!exists) {
          pending_peers_.push_back(peer);
        }
      }
      connect_to_peers(pending_peers_);
    } catch (const std::exception &e) {
      log::Logger::error("Failed to fetch peers: " + std::string(e.what()));
      if (on_error_) {
        on_error_("Failed to fetch peers: " + std::string(e.what()));
      }
    }
  }

  void Client::connect_to_peers(const std::vector< tracker::Peer > &peers)
  {
    int connections_to_make =
        std::min(max_peers_ - static_cast< int >(peers_.size()), static_cast< int >(peers.size()));
    if (connections_to_make <= 0) {
      return;
    }

    log::Logger::info("Connecting to " + std::to_string(connections_to_make) + " peers...");
    for (int i = 0; i < connections_to_make && i < static_cast< int >(peers.size()); ++i) {
      try {
        create_peer_connection(peers[i]);
      } catch (const std::exception &e) {
        log::Logger::warn("Skipping invalid peer " + peers[i].ip + ":" + std::to_string(peers[i].port) + " (" + e.what()
                          + ")");
      }
    }
    if (connections_to_make > 0) {
      pending_peers_.erase(pending_peers_.begin(), pending_peers_.begin() + connections_to_make);
    }
  }

  void Client::create_peer_connection(const tracker::Peer &peer)
  {
    int peer_id = next_peer_id_++;
    auto conn = std::make_shared< peer::Connection >(io_context_, peer, torrent_->getInfoHashBytesStr(), peer_id,
                                                     peer_id_, piece_manager_ ? piece_manager_->total_pieces() : -1);
    setup_peer_callbacks(conn, peer_id);
    add_peer_context(peer_id, peer, conn);
    conn->start();
  }

  void Client::setup_peer_callbacks(std::shared_ptr< peer::Connection > conn, int peer_id)
  {
    conn->set_on_ready([this, peer_id]() {
      on_peer_ready(peer_id);
    });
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

  void Client::add_peer_context(int peer_id, const tracker::Peer &peer, std::shared_ptr< peer::Connection > conn)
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

  void Client::refill_peers_if_needed()
  {
    int active = 0;
    for (const auto &[id, ctx] : peers_) {
      if (ctx.connected && !ctx.choked) {
        active++;
      }
    }
    if (active < max_peers_ / 2 && !pending_peers_.empty() && !complete_) {
      log::Logger::info("Refilling peers...");
      connect_to_peers(pending_peers_);
    }
  }

  void Client::remove_peer(int peer_id)
  {
    boost::asio::post(io_context_, [this, peer_id]() {
      remove_peer_now(peer_id);
    });
  }

  void Client::remove_peer_now(int peer_id)
  {
    auto it = peers_.find(peer_id);
    if (it == peers_.end()) {
      return;
    }
    log::Logger::info("Peer " + std::to_string(peer_id) + " disconnected (" + it->second.ip + ":"
                      + std::to_string(it->second.port) + ")");

    auto connection = it->second.connection;
    if (connection) {
      connection->set_on_bitfield({});
      connection->set_on_have({});
      connection->set_on_piece({});
      connection->set_on_unchoke({});
      connection->set_on_choke({});
      connection->set_on_ready({});
      connection->set_on_disconnect({});
      connection->set_on_error({});
      connection->stop();
    }
    piece_manager_->remove_peer(peer_id);
    peers_.erase(it);
    if (!pending_peers_.empty() && !complete_) {
      connect_to_peers(pending_peers_);
    }
  }

  void Client::schedule_stats_update()
  {
    if (!stats_timer_) {
      stats_timer_ = std::make_unique< boost::asio::steady_timer >(io_context_);
    }
    stats_timer_->expires_after(std::chrono::milliseconds(100));
    stats_timer_->async_wait([this](const boost::system::error_code &error) {
      on_stats_timer(error);
    });
  }

  void Client::schedule_timeout_check()
  {
    if (!timeout_timer_) {
      timeout_timer_ = std::make_unique< boost::asio::steady_timer >(io_context_);
    }
    timeout_timer_->expires_after(std::chrono::seconds(5));
    timeout_timer_->async_wait([this](const boost::system::error_code &error) {
      on_timeout_timer(error);
    });
  }

  void Client::schedule_tracker_update()
  {
    if (!tracker_timer_) {
      tracker_timer_ = std::make_unique< boost::asio::steady_timer >(io_context_);
    }
    tracker_timer_->expires_after(std::chrono::seconds(30));
    tracker_timer_->async_wait([this](const boost::system::error_code &error) {
      if (error || !running_ || complete_) {
        return;
      }
      if (static_cast< int >(peers_.size()) < max_peers_) {
        fetch_peers();
      }
      schedule_tracker_update();
    });
  }

  void Client::on_stats_timer(const boost::system::error_code &error)
  {
    if (error || !running_) {
      return;
    }
    update_stats();
    schedule_stats_update();
  }

  void Client::on_timeout_timer(const boost::system::error_code &error)
  {
    if (error || !running_) {
      return;
    }

    check_timeouts();
    schedule_timeout_check();
  }

  void Client::check_timeouts()
  {
    auto now = std::chrono::steady_clock::now();

    for (auto it = peers_.begin(); it != peers_.end();) {
      const int peer_id = it->first;
      const PeerContext &ctx = it->second;
      const auto idle = std::chrono::duration_cast< std::chrono::seconds >(now - ctx.last_activity).count();
      const int64_t timeout_seconds = ctx.connected ? 120 : 15;
      if (idle > timeout_seconds) {
        log::Logger::warn("Peer " + std::to_string(peer_id) + " timed out after " + std::to_string(timeout_seconds)
                          + " seconds, disconnecting");
        remove_peer_now(peer_id);
        it = peers_.begin();
        continue;
      }
      ++it;
    }

    refill_peers_if_needed();
  }

  void Client::assign_work_to_peers()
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

  bool Client::is_peer_available(const PeerContext &ctx) const
  {
    return ctx.connected && !ctx.choked && ctx.connection != nullptr;
  }

  bool Client::peer_has_needed_piece(const PeerContext &ctx)
  {
    const auto &bitfield = ctx.connection->get_bitfield();
    for (int i = 0; i < static_cast< int >(bitfield.size()); ++i) {
      if (bitfield[i] && !piece_manager_->is_piece_complete(i)) {
        return true;
      }
    }
    return false;
  }

  void Client::request_next_block_from_peer(PeerContext &ctx, const std::vector< bool > &bitfield)
  {
    auto block = piece_manager_->get_next_block(bitfield);
    if (block.piece_index < 0) {
      return;
    }
    if (block.piece_index >= static_cast< int >(bitfield.size()) || !bitfield[block.piece_index]) {
      return;
    }
    ctx.connection->request_block(block.piece_index, block.offset, block.length);
    ctx.last_activity = std::chrono::steady_clock::now();
  }

  void Client::update_stats()
  {
    if (!piece_manager_) {
      return;
    }
    {
      std::lock_guard< std::mutex > lock(stats_mutex_);
      update_progress_stats();
      update_peer_stats();
      calculate_speed();
      calculate_eta();
    }

    notify_progress();
    save_state_periodically();
  }

  void Client::update_progress_stats()
  {
    stats_.progress = piece_manager_->progress();
    stats_.downloaded_bytes = piece_manager_->completed_bytes();
    stats_.total_bytes = torrent_->getTotalLength();
    stats_.completed_pieces = piece_manager_->completed_pieces();
    stats_.total_pieces = piece_manager_->total_pieces();
  }

  void Client::update_peer_stats()
  {
    int active = 0;
    for (const auto &[id, ctx] : peers_) {
      if (ctx.connected && !ctx.choked) {
        active++;
      }
    }
    stats_.connected_peers = active;
    stats_.total_peers = peers_.size() + pending_peers_.size();
  }

  void Client::calculate_speed()
  {
    const auto now = std::chrono::steady_clock::now();
    const double elapsed = std::chrono::duration< double >(now - previous_stats_time_).count();
    if (elapsed <= 0.0) {
      return;
    }

    const uint64_t current = stats_.downloaded_bytes;
    const uint64_t diff = current >= previous_downloaded_bytes_ ? current - previous_downloaded_bytes_ : 0;
    stats_.download_speed = static_cast< double >(diff) / elapsed;
    previous_downloaded_bytes_ = current;
    previous_stats_time_ = now;
  }

  void Client::calculate_eta()
  {
    if (stats_.download_speed > 0 && stats_.progress < 100.0) {
      uint64_t remaining = stats_.total_bytes - stats_.downloaded_bytes;
      int64_t eta_seconds = static_cast< int64_t >(remaining / stats_.download_speed);

      if (eta_seconds > 0) {
        stats_.eta = format_eta(eta_seconds);
      } else {
        stats_.eta = "00:00";
      }
    } else {
      stats_.eta = "N/A";
    }
  }

  void Client::notify_progress()
  {
    std::function< void(const Stats &) > callback;
    Stats snapshot;
    {
      std::lock_guard< std::mutex > lock(stats_mutex_);
      callback = on_progress_;
      snapshot = stats_;
    }
    if (callback) {
      callback(snapshot);
    }
  }

  void Client::save_state_periodically()
  {
    auto now = std::chrono::steady_clock::now();
    if (std::chrono::duration_cast< std::chrono::seconds >(now - last_save_time_).count() > 10) {
      save_state();
      last_save_time_ = now;
    }
  }

  void Client::save_state()
  {
    if (!piece_manager_) {
      return;
    }
    try {
      piece_manager_->save_state(state_file_path_);
      log::Logger::debug("State saved");
    } catch (const std::exception &e) {
      log::Logger::error("Failed to save state: " + std::string(e.what()));
    }
  }

  void Client::load_state()
  {
    if (state_loaded_) {
      return;
    }
    if (!piece_manager_) {
      return;
    }
    try {
      piece_manager_->load_state(state_file_path_);
      const int64_t piece_length = torrent_->getPieceLength();
      const uint64_t total_size = static_cast< uint64_t >(torrent_->getTotalLength());
      for (const int piece_index : piece_manager_->get_saved_completed_pieces()) {
        const uint64_t offset = static_cast< uint64_t >(piece_index) * static_cast< uint64_t >(piece_length);
        const uint64_t length = std::min< uint64_t >(static_cast< uint64_t >(piece_length), total_size - offset);
        const auto data = file_manager_->read_data(offset, static_cast< size_t >(length));
        if (!piece_manager_->restore_piece_data(piece_index, data)) {
          log::Logger::warn("Saved piece " + std::to_string(piece_index)
                            + " failed disk/hash validation and will be downloaded again");
        }
      }
      state_loaded_ = true;
      log::Logger::info("Resume state loaded and verified");
    } catch (const std::exception &e) {
      log::Logger::info("No state file found or error loading: " + std::string(e.what()));
    }
  }

  void Client::on_peer_ready(int peer_id)
  {
    auto it = peers_.find(peer_id);
    if (it == peers_.end()) {
      return;
    }
    it->second.connected = true;
    it->second.last_activity = std::chrono::steady_clock::now();
  }

  void Client::on_peer_bitfield(int peer_id, const std::vector< bool > &bitfield)
  {
    auto it = peers_.find(peer_id);
    if (it == peers_.end()) {
      return;
    }
    it->second.connected = true;
    it->second.last_activity = std::chrono::steady_clock::now();

    piece_manager_->update_peer_bitfield(peer_id, bitfield);

    if (peer_has_needed_piece(it->second)) {
      it->second.connection->send_interested();
      it->second.interested = true;
    }

    assign_work_to_peers();
  }

  void Client::on_peer_have(int peer_id, int piece_index)
  {
    auto it = peers_.find(peer_id);
    if (it == peers_.end()) {
      return;
    }
    it->second.last_activity = std::chrono::steady_clock::now();

    piece_manager_->update_peer_have(peer_id, piece_index);

    if (!piece_manager_->is_piece_complete(piece_index) && !it->second.interested) {
      it->second.connection->send_interested();
      it->second.interested = true;
    }

    assign_work_to_peers();
  }

  void Client::on_peer_piece(int peer_id, int piece_index, int offset, const std::vector< uint8_t > &data)
  {
    auto it = peers_.find(peer_id);
    if (it == peers_.end()) {
      return;
    }
    it->second.last_activity = std::chrono::steady_clock::now();
    it->second.bytes_downloaded += data.size();

    piece_manager_->receive_block(piece_index, offset, data);
    assign_work_to_peers();
  }

  void Client::on_peer_unchoke(int peer_id)
  {
    auto it = peers_.find(peer_id);
    if (it == peers_.end()) {
      return;
    }
    it->second.choked = false;
    it->second.last_activity = std::chrono::steady_clock::now();

    log::Logger::debug("Peer " + std::to_string(peer_id) + " unchoked");
    assign_work_to_peers();
  }

  void Client::on_peer_choke(int peer_id)
  {
    auto it = peers_.find(peer_id);
    if (it == peers_.end()) {
      return;
    }
    it->second.choked = true;
    it->second.last_activity = std::chrono::steady_clock::now();

    log::Logger::debug("Peer " + std::to_string(peer_id) + " choked");
  }

  void Client::on_peer_disconnect(int peer_id)
  {
    remove_peer(peer_id);
  }

  void Client::on_peer_error(int peer_id, const std::string &error)
  {
    log::Logger::warn("Peer " + std::to_string(peer_id) + " error: " + error);
    remove_peer(peer_id);
  }

  void Client::on_piece_completed(int piece_index)
  {
    log::Logger::info("Piece " + std::to_string(piece_index) + " completed!");

    if (piece_manager_ && file_manager_) {
      auto data = piece_manager_->get_piece_data(piece_index);
      if (data.empty() || !file_manager_->write_piece(piece_index, torrent_->getPieceLength(), data)) {
        log::Logger::error("Failed to persist completed piece " + std::to_string(piece_index) + "; it will be retried");
        piece_manager_->mark_piece_corrupted(piece_index);
      }
    }

    save_state();
  }

  void Client::on_piece_corrupted(int piece_index)
  {
    log::Logger::warn("Piece " + std::to_string(piece_index) + " corrupted, will redownload");
    assign_work_to_peers();
  }

  void Client::on_download_complete()
  {
    complete_ = true;
    running_ = false;

    if (stats_timer_) {
      stats_timer_->cancel();
    }
    if (timeout_timer_) {
      timeout_timer_->cancel();
    }
    if (tracker_timer_) {
      tracker_timer_->cancel();
    }
    std::vector< std::shared_ptr< peer::Connection > > connections;
    connections.reserve(peers_.size());
    for (auto &[id, ctx] : peers_) {
      if (!ctx.connection) {
        continue;
      }
      ctx.connection->set_on_bitfield({});
      ctx.connection->set_on_have({});
      ctx.connection->set_on_piece({});
      ctx.connection->set_on_unchoke({});
      ctx.connection->set_on_choke({});
      ctx.connection->set_on_ready({});
      ctx.connection->set_on_disconnect({});
      ctx.connection->set_on_error({});
      connections.push_back(ctx.connection);
    }
    peers_.clear();
    pending_peers_.clear();
    for (const auto &connection : connections) {
      connection->stop();
    }

    log::Logger::info("========================================");
    log::Logger::info("DOWNLOAD COMPLETE!");
    log::Logger::info("========================================");
    log::Logger::info("File: " + torrent_->getName());
    log::Logger::info("Size: " + torrent_->getSizeStr());
    log::Logger::info("Saved to: " + download_dir_);

    save_state();

    if (on_complete_) {
      on_complete_();
    }
  }

  std::string Client::format_eta(int64_t seconds) const
  {
    int hours = seconds / 3600;
    int minutes = (seconds % 3600) / 60;
    int secs = seconds % 60;

    std::ostringstream oss;
    if (hours > 0) {
      oss << std::setw(2) << std::setfill('0') << hours << ":";
    }
    oss << std::setw(2) << std::setfill('0') << minutes << ":" << std::setw(2) << std::setfill('0') << secs;
    return oss.str();
  }
}
