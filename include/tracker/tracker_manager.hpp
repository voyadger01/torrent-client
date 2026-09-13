#ifndef TRACKER_MANAGER_HPP
#define TRACKER_MANAGER_HPP

#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "torrent/torrent_file.hpp"
#include "tracker_client.hpp"

namespace torrent_client::tracker
{

  class Manager
  {
  private:
    const torrent::File &torrent_;
    std::unique_ptr< Client > client_;
    std::string peer_id_;
    std::string last_successful_url_;
    int64_t last_interval_;

  public:
    Manager(const torrent::File &torrent, const std::string &peer_id);
    std::vector< Peer > get_peers();
    std::vector< Peer > refresh_peers();
    int64_t get_last_interval() const;
  };

}
#endif
