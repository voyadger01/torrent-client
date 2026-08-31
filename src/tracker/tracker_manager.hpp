#ifndef TRACKER_MANAGER_HPP
#define TRACKER_MANAGER_HPP

#include <memory>
#include <vector>
#include "torrent/torrent_file.hpp"
#include "tracker_client.hpp"

class TrackerManager
{
private:
  std::unique_ptr< TrackerClient > client_;
  std::string last_successful_url_;
  std::vector< std::string > announce_url_;

public:
  TrackerManager(const TorrentFile &torrent, const std::string &peer_id);
  std::vector< Peer > get_peers();
  std::vector< Peer > refresh_peers();
};

#endif
