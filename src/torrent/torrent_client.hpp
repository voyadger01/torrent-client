#ifndef TORRENT_CLIENT
#define TORRENT_CLIENT

#include <boost/asio.hpp>
#include "download_stats.hpp"
#include "file_manager/file_manager.hpp"
#include "peer_connection/peer_connection.hpp"
#include "piece_manager/piece_manager.hpp"
#include "torrent/torrent_file.hpp"
#include "tracker/tracker_client.hpp"

class TorrentClient
{
public:
  TorrentClient(const std::string &torrent_path, const std::string &download_dir = ".",
                int max_peers = DEFAULT_MAX_PEERS);
  ~TorrentClient();

  void start();
  void stop();
  void pause();
  void resume();
  DownloadStats get_stats() const;

  bool is_complete() const;
  bool is_running() const;

  void set_on_progress(std::function< void(const DownloadStats &) > callback);
  void set_on_complete(std::function< void() > callback);
  void set_on_error(std::function< void(const std::string &) > callback);

private:
  static constexpr int DEFAULT_MAX_PEERS = 20;
  static constexpr int DEFAULT_LISTENING_PORT = 6881;

  bool load_torrent();
  void fetch_peers();
  void connect_to_peers(const std::vector< Peer > &peers);
  void update_stats();
  void check_timeouts();
  void save_state();
  void load_state();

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
  void assign_work_to_peers();

  std::unique_ptr< TorrentFile > torrent_;
  std::unique_ptr< PieceManager > piece_manager_;
  std::unique_ptr< FileManager > file_manager_;
  std::unique_ptr< TrackerClient > tracker_;

  boost::asio::io_context io_context_;
  std::unique_ptr< boost::asio::steady_timer > stats_timer_;
  std::unique_ptr< boost::asio::steady_timer > timeout_timer_;
  std::unique_ptr< std::thread > io_thread_;

  std::atomic< bool > running_{false};
  std::atomic< bool > paused_{false};
  std::atomic< bool > complete_{false};
  std::string state_file_path_;

  std::string torrent_path_;
  std::string download_dir_;
  int max_peers_;
  std::string peer_id_;
  int listening_port_;

  struct PeerContext
  {
    std::shared_ptr< PeerConnection > connection;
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
  std::map< int, PeerContext > peers_;
  int next_peer_id_ = 0;
  std::vector< Peer > pending_peers_;

  DownloadStats stats_;
  std::chrono::steady_clock::time_point stats_start_time_;
  uint64_t previous_downloaded_bytes_ = 0;
  std::chrono::steady_clock::time_point previous_stats_time_;
  mutable std::mutex stats_mutex_;

  std::function< void(const DownloadStats &) > on_progress_;
  std::function< void() > on_complete_;
  std::function< void(const std::string &) > on_error_;

  bool state_loaded_ = false;
  std::chrono::steady_clock::time_point last_save_time_;
};

#endif
