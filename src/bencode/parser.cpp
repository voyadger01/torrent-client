#include "bencode/parser.hpp"
#include <cctype>
#include <cstddef>
#include <stdexcept>
#include <string>
#include "bencode/value.hpp"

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

BencodeValue BencodeParser::parse_integer()
{
  pos++;
  if (pos + 1 < data.size() && data[pos] == '0' && std::isdigit(data[pos + 1])) {
    throw std::invalid_argument("Zero leading\n");
  }
  return BencodeValue{std::stoll(read_until('e'))};
}

BencodeValue BencodeParser::parse_string()
{
  size_t length = std::stoll(read_until(':'));
  if (pos + length > data.size()) {
    throw std::invalid_argument("Provided length != length of string\n");
  }
  std::string str = data.substr(pos, length);
  pos += length;
  return BencodeValue{str};
}

BencodeValue BencodeParser::parse_list()
{
  pos++;
  list list;
  while (pos < data.size() && data[pos] != 'e') {
    list.push_back(parse());
  }
  if (pos >= data.size()) {
    throw std::invalid_argument("Unclosed list in bencode\n");
  }
  pos++;
  return BencodeValue{list};
}

BencodeValue BencodeParser::parse_dictionary(bool is_root)
{
  pos++;
  dict dict;
  bool is_info_dict = false;
  size_t info_start = 0;
  size_t info_end = 0;

  while (pos < data.size() && data[pos] != 'e') {
    BencodeValue keyValue = parse();
    if (!std::holds_alternative< std::string >(keyValue.value)) {
      throw std::invalid_argument("Dictionary key is not a string\n");
    }
    std::string key = std::get< std::string >(keyValue.value);
    if (is_root && key == "info") {
      is_info_dict = true;
      info_start = pos; 
    }
    BencodeValue value = parse();
    if (is_root && key == "info") {
      info_end = pos;
    }
    dict[key] = value;
  }
  if (pos >= data.size()) {
    throw std::invalid_argument("Unclosed dictionary in bencode\n");
  }
  pos++;
  if (is_root && is_info_dict) {
    rawInfoData = data.substr(info_start, info_end - info_start);
  }

  return BencodeValue{dict};
}

std::string BencodeParser::extract_raw_dictionary(size_t start_pos) const
{
  if (start_pos >= data.length() || data[start_pos] != 'd') {
    throw std::invalid_argument("Not a dictionary at given position");
  }
  size_t depth = 1;
  size_t i = start_pos + 1;
  while (i < data.length() && depth > 0) {
    char c = data[i];
    if (c == 'd' || c == 'l') {
      depth++;
      i++;
    } else if (c == 'e') {
      depth--;
      i++;
    } else if (c == 'i') {
      i++;
      while (i < data.length() && data[i] != 'e') {
        i++;
      }
      if (i < data.length()) {
        i++;
      }
    } else if (std::isdigit(c)) {
      size_t len = 0;
      while (i < data.length() && std::isdigit(data[i])) {
        len = len * 10 + (data[i] - '0');
        i++;
      }
      if (i < data.length() && data[i] == ':') {
        i++;
        i += len;
      } else {
        i++;
      }
    } else {
      i++;
    }
  }
  if (depth != 0) {
    throw std::invalid_argument("Unbalanced brackets in dictionary");
  }
  return data.substr(start_pos, i - start_pos);
}

BencodeParser::BencodeParser():
  pos(0),
  data(""),
  rawInfoData("")
{}

BencodeParser::BencodeParser(const std::string &data):
  pos(0),
  data(data),
  rawInfoData("")
{}

BencodeValue BencodeParser::parse()
{
  if (pos >= data.size()) {
    throw std::invalid_argument("Unexpected end of data\n");
  }
  char c = data[pos];

  if (c == 'i') {
    return parse_integer();
  }
  if (std::isdigit(c)) {
    return parse_string();
  }
  if (c == 'l') {
    return parse_list();
  }
  if (c == 'd') {
    return parse_dictionary(false);
  }

  throw std::invalid_argument("Unknown symbol\n");
}

BencodeValue BencodeParser::parse(const std::string &str)
{
  data = str;
  pos = 0;
  rawInfoData = "";

  if (pos >= data.size()) {
    throw std::invalid_argument("Empty data\n");
  }
  if (data[pos] != 'd') {
    throw std::invalid_argument("Root is not a dictionary\n");
  }

  return parse_dictionary(true);
}

BencodeValue BencodeParser::parse_root()
{
  if (pos >= data.size()) {
    throw std::invalid_argument("Empty data\n");
  }
  if (data[pos] != 'd') {
    throw std::invalid_argument("Root is not a dictionary\n");
  }
  return parse_dictionary(true);
}

std::string BencodeParser::getData() const noexcept
{
  return data;
}

std::string BencodeParser::getRawInfo() const noexcept
{
  return rawInfoData;
}
