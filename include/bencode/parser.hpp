#ifndef PARSER_HPP
#define PARSER_HPP

#include <string>
#include "value.hpp"

class BencodeParser
{
private:
  size_t pos;
  std::string data; // мб заменить на string_view
  std::string rawInfoData;

  std::string read_until(char delimiter);

  using list = std::vector< BencodeValue >;
  using dict = std::map< std::string, BencodeValue >;
  BencodeValue parse_integer();
  BencodeValue parse_string();
  BencodeValue parse_list();
  BencodeValue parse_dictionary(bool);
  std::string parse_key();
  size_t find_info_start();

  std::string extract_raw_dictionary(size_t start_pos) const;

public:
  BencodeParser();
  explicit BencodeParser(const std::string &data);

  BencodeValue parse();
  BencodeValue parse(const std::string &str);
  BencodeValue parse_root();

  std::string getData() const noexcept;
  std::string getRawInfo() const noexcept;
};

#endif
