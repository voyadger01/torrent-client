#ifndef VALUE_HPP
#define VALUE_HPP

#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

namespace torrent_client::bencode
{

  struct Value
  {
    std::variant< int64_t, std::string, std::vector< Value >, std::map< std::string, Value > >
        value; // заменить на typedef
  };

}
#endif
