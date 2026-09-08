#ifndef RESPONCE_HPP
#define RESPONCE_HPP

#include <cstdint>
#include <vector>
#include "peer.hpp"

struct TrackerResponce
{
  std::vector< Peer > peers;
  int64_t interval;
};

#endif
