#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <iomanip>
#include <string>
#include <thread>
#include <vector>
#include <boost/asio.hpp>
#include "download_stats.hpp"
#include "file_manager/file_manager.hpp"
#include "peer_connection/peer_connection.hpp"
#include "piece_manager/piece_manager.hpp"
#include "tracker/peer.hpp"
#include "tracker/tracker_client.hpp"

namespace torrent_client::torrent
{

  class Client
  {
  public:
    Client(const std::string &torrent_path, const std::string &download_dir = ".", int max_peers = DEFAULT_MAX_PEERS);
    ~Client();

    void start();
    void stop();
    void pause();
    void resume();

    Stats get_stats() const;
    bool is_complete() const;
    bool is_running() const;

    void set_on_progress(std::function< void(const Stats &) > callback);
    void set_on_complete(std::function< void() > callback);
    void set_on_error(std::function< void(const std::string &) > callback);

  private:
    static constexpr int DEFAULT_MAX_PEERS = 20;
    static constexpr int DEFAULT_LISTENING_PORT = 6881;

    struct PeerContext
    {
      std::shared_ptr< peer::Connection > connection;
      int peer_id;
      std::string ip;
      uint16_t port;
      bool connected;
      bool choked;
      bool interested;
      std::chrono::steady_clock::time_point last_activity;
      uint64_t bytes_downloaded;
      double speed;
    };

    bool load_torrent();
    void init_peer_id();
    void setup_event_handlers();
    void start_io_thread();
    void start_timers();
    void load_resume_state();

    void fetch_peers();
    void connect_to_peers(const std::vector< tracker::Peer > &peers);
    void create_peer_connection(const tracker::Peer &peer);
    void setup_peer_callbacks(std::shared_ptr< peer::Connection > conn, int peer_id);
    void add_peer_context(int peer_id, const tracker::Peer &peer, std::shared_ptr< peer::Connection > conn);
    void refill_peers_if_needed();
    void remove_peer(int peer_id);
    void remove_peer_now(int peer_id);

    void schedule_stats_update();
    void schedule_timeout_check();
    void schedule_tracker_update();
    void on_stats_timer(const boost::system::error_code &error);
    void on_timeout_timer(const boost::system::error_code &error);
    void check_timeouts();

    void assign_work_to_peers();
    bool is_peer_available(const PeerContext &ctx) const;
    bool peer_has_needed_piece(const PeerContext &ctx);
    void send_interested_if_needed(PeerContext &ctx);
    void request_next_block_from_peer(PeerContext &ctx, const std::vector< bool > &bitfield);

    void update_stats();
    void update_progress_stats();
    void update_peer_stats();
    void calculate_speed();
    void calculate_eta();
    void notify_progress();
    void save_state_periodically();

    void save_state();
    void load_state();

    void on_peer_ready(int peer_id);
    void on_peer_bitfield(int peer_id, const std::vector< bool > &bitfield);
    void on_peer_have(int peer_id, int piece_index);
    void on_peer_piece(int peer_id, int piece_index, int offset, const std::vector< uint8_t > &data);
    void on_peer_unchoke(int peer_id);
    void on_peer_choke(int peer_id);
    void on_peer_disconnect(int peer_id);
    void on_peer_error(int peer_id, const std::string &error);

    void on_piece_completed(int piece_index);
    void on_piece_corrupted(int piece_index);
    void on_download_complete();

    std::string format_eta(int64_t seconds) const;

    std::unique_ptr< File > torrent_;
    std::unique_ptr< piece::Manager > piece_manager_;
    std::unique_ptr< file::Manager > file_manager_;
    std::unique_ptr< tracker::Client > tracker_;

    boost::asio::io_context io_context_;
    std::unique_ptr< boost::asio::steady_timer > stats_timer_;
    std::unique_ptr< boost::asio::steady_timer > timeout_timer_;
    std::unique_ptr< boost::asio::steady_timer > tracker_timer_;
    std::unique_ptr< std::thread > io_thread_;

    std::string torrent_path_;
    std::string download_dir_;
    int max_peers_;
    std::string peer_id_;
    int listening_port_;

    std::atomic< bool > running_{false};
    std::atomic< bool > paused_{false};
    std::atomic< bool > complete_{false};
    std::string state_file_path_;

    std::map< int, PeerContext > peers_;
    int next_peer_id_ = 0;
    std::vector< tracker::Peer > pending_peers_;

    Stats stats_{};
    std::chrono::steady_clock::time_point stats_start_time_;
    uint64_t previous_downloaded_bytes_ = 0;
    std::chrono::steady_clock::time_point previous_stats_time_;
    mutable std::mutex stats_mutex_;

    std::function< void(const Stats &) > on_progress_;
    std::function< void() > on_complete_;
    std::function< void(const std::string &) > on_error_;

    bool state_loaded_ = false;
    std::chrono::steady_clock::time_point last_save_time_;
  };
}
