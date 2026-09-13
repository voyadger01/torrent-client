#ifndef RESPONCE_HPP
#define RESPONCE_HPP

#include <cstdint>
#include <vector>
#include "peer.hpp"

namespace torrent_client::tracker
{

  struct Responce
  {
    std::vector< Peer > peers;
    int64_t interval;
  };

}
#endif
