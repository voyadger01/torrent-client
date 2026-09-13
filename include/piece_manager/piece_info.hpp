#ifndef PIECE_INFO_HPP
#define PIECE_INFO_HPP

#include <vector>
#include "block_info.hpp"

namespace torrent_client::piece
{

  struct PieceInfo
  {
    enum class State { Missing, Downloading, Complete, Corrupted };
    State state;
    std::vector< BlockInfo > blocks;
    int total_blocks;
    int received_blocks;
  };

}
#endif
