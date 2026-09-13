#ifndef BLOCK_INFO_HPP
#define BLOCK_INFO_HPP

#include <cstdint>
#include <vector>

namespace torrent_client::piece
{
  struct BlockInfo
  {
    int piece_index;
    int offset;
    int length;
    bool requested;
    bool received;
    std::vector< uint8_t > data;
  };

}
#endif
