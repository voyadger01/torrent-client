#ifndef TRACKER_MANAGER_HPP
#define TRACKER_MANAGER_HPP

#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "torrent/torrent_file.hpp"
#include "tracker_client.hpp"

class TrackerManager
{
private:
  const TorrentFile &torrent_;
  std::unique_ptr< TrackerClient > client_;
  std::string peer_id_;
  std::string last_successful_url_;
  int64_t last_interval_;

public:
  TrackerManager(const TorrentFile &torrent, const std::string &peer_id);
  std::vector< Peer > get_peers();
  std::vector< Peer > refresh_peers();
  int64_t get_last_interval() const;
};

#endif
