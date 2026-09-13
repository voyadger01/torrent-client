#ifndef DOWNLOAD_STATS_HPP
#define DOWNLOAD_STATS_HPP

#include <cstdint>
#include <string>

namespace torrent_client::torrent
{

  struct Stats
  {
    double progress;
    uint64_t downloaded_bytes;
    uint64_t total_bytes;
    int completed_pieces;
    int total_pieces;
    int connected_peers;
    int total_peers;
    double download_speed;
    std::string eta;
  };

}
#endif
