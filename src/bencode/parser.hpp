#ifndef PARSER_HPP
#define PARSER_HPP

#include "value.hpp"
#include <cstddef>
#include <string_view>
class BencodeParser
{
private:
  size_t pos;
  std::string_view data;
  using list = std::vector< BencodeValue >;
  using dict = std::map< std::string, BencodeValue >;
  
public:
  explicit BencodeParser(std::string_view);
  BencodeValue parse();  
};

#endif
