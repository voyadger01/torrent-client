#include "parser.hpp"

BencodeParser::BencodeParser(std::string_view data):
  pos(0),
  data(data)
{}

BencodeValue BencodeParser::parse()
{
  return BencodeValue{};
}
