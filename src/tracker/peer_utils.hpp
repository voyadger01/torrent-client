#ifndef PEER_UTILS_HPP
#define PEER_UTILS_HPP

#include <string>

namespace peer_utils
{
  std::string encode_url(const std::string&);
  std::string generate_peer_id(); 
}

#endif
