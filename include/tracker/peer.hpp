#ifndef PEER_HPP
#define PEER_HPP

#include <cstdint>
#include <string>

namespace torrent_client::tracker
{

  struct Peer
  {
    std::string ip;
    uint16_t port;
  };

}
#endif
