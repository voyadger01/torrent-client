#ifndef PARSER_HPP
#define PARSER_HPP

#include <cstddef>
#include <string>
#include "value.hpp"
class BencodeParser
{
private:
  size_t pos;
  std::string data;
  using list = std::vector< BencodeValue >;
  using dict = std::map< std::string, BencodeValue >;
  std::string read_until(char delimiter);

public:
  BencodeParser();
  explicit BencodeParser(const std::string &);
  BencodeValue parse();
  BencodeValue parse(const std::string &);
  std::string getData() const noexcept;
};

#endif
