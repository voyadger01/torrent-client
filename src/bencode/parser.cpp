#include "parser.hpp"
#include "value.hpp"
#include <cctype>
#include <cstddef>
#include <stdexcept>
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
  if (c == 'l') {
    pos++;
    list list;
    while (data[pos] != 'e') {
      list.push_back(parse());
    }
    pos++;
    return BencodeValue{list};
  }
  if (c == 'd')
  {
    pos++;
    dict dict;
    while (data[pos] != 'e') {
      std::string key = std::get< std::string >(parse().value);
      BencodeValue value = parse();
      dict[key] = value;
    }
    pos++;
    return BencodeValue{dict};
  }
  throw std::invalid_argument("Unknown symbol\n");
}
