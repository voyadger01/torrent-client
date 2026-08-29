#include "parser.hpp"
#include <cctype>
#include <cstddef>
#include <stdexcept>
#include <string>
#include "value.hpp"

BencodeParser::BencodeParser():
  pos(0),
  data("")
{}

BencodeParser::BencodeParser(const std::string &data):
  pos(0),
  data(data)
{}

std::string BencodeParser::read_until(char delimiter)
{
  size_t found_pos = data.find(delimiter, pos);
  if (found_pos == std::string::npos) {
    throw std::invalid_argument("Can`t find delimiter\n");
  }
  std::string read = data.substr(pos, found_pos - pos);
  pos = found_pos + 1;
  return read;
}

BencodeValue BencodeParser::parse()
{
  if (pos >= data.size()) {
    throw std::invalid_argument("Unexpected end of data\n");
  }
  char c = data[pos];
  if (c == 'i') {
    pos++;
    if (pos + 1 < data.size() && data[pos] == '0' && std::isdigit(data[pos + 1])) {
      throw std::invalid_argument("Zero leading\n");
    }
    return BencodeValue{std::stoi(read_until('e'))};
  }
  if (std::isdigit(c)) {
    size_t length = std::stoi(read_until(':'));
    std::string str = data.substr(pos, length);
    pos += length;
    if (str.length() != length) {
      throw std::invalid_argument("Provided length != length of string\n");
    }
    return BencodeValue{str};
  }
  if (c == 'l') {
    pos++;
    list list;
    while (data[pos] != 'e') {
      list.push_back(parse());
    }
    if (pos >= data.size()) {
      throw std::invalid_argument("Unclosed dictionary in bencode\n");
    }
    pos++;
    return BencodeValue{list};
  }
  if (c == 'd') {
    pos++;
    dict dict;
    while (data[pos] != 'e') {
      std::string key = std::get< std::string >(parse().value);
      BencodeValue value = parse();
      dict[key] = value;
    }
    if (pos >= data.size()) {
      throw std::invalid_argument("Unclosed dictionary in bencode\n");
    }
    pos++;
    return BencodeValue{dict};
  }
  throw std::invalid_argument("Unknown symbol\n");
}

BencodeValue BencodeParser::parse(const std::string &str)
{
  data = str;
  return parse();
}
