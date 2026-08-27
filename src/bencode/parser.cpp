#include "parser.hpp"
#include "value.hpp"
#include <cctype>
#include <cstddef>
#include <string>

BencodeParser::BencodeParser(const std::string& data):
  pos(0),
  data(data)
{}

std::string BencodeParser::read_until(char delimiter)
{
  char c = data[pos];
  std::string read;
  while (c != delimiter) {
    pos++;
    c = data[pos];
    if (c == 'e') {
      break;
    }
    read += c;
  }
  return read;
}

BencodeValue BencodeParser::parse()
{
  char c = data[pos];
  if (c == 'i') {
    return BencodeValue{std::stoi(read_until('e'))};
  }
  if (std::isdigit(c)) {
    size_t length = std::stoi(read_until(':'));
    std::string str = data.substr(pos, length);
    pos += length;
    return BencodeValue{str};
  }
  return BencodeValue{};
}
