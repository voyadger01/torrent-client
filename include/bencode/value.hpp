#ifndef VALUE_HPP
#define VALUE_HPP

#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

struct BencodeValue
{
  std::variant< int64_t, std::string, std::vector< BencodeValue >, std::map< std::string, BencodeValue > >
      value; // заменить на typedef
};

#endif
