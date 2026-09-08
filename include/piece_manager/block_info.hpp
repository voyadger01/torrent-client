#ifndef BLOCK_INFO_HPP
#define BLOCK_INFO_HPP

#include <cstdint>
#include <vector>
struct BlockInfo
{
  int piece_index;
  int offset;
  int length;
  bool requested;
  bool received;
  std::vector< uint8_t > data;
};

#endif
