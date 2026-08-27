#ifndef PARSER_HPP
#define PARSER_HPP

#include "value.hpp"
#include <cstddef>
#include <string>
class BencodeParser
{
private:
  size_t pos;
  std::string data;
  using list = std::vector< BencodeValue >;
  using dict = std::map< std::string, BencodeValue >;
  std::string read_until(char delimiter);
public:
  explicit BencodeParser(const std::string&);
  BencodeValue parse();  
};

#endif
