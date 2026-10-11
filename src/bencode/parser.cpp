#include "bencode/parser.hpp"
#include <cctype>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <system_error>
#include "bencode/value.hpp"

namespace torrent_client::bencode
{
  std::string Parser::read_until(char delimiter)
  {
    size_t found_pos = data.find(delimiter, pos);
    if (found_pos == std::string::npos) {
      throw std::invalid_argument("Can`t find delimiter\n");
    }
    std::string read = data.substr(pos, found_pos - pos);
    pos = found_pos + 1;
    return read;
  }

  Value Parser::parse_integer()
  {
    ++pos;
    const size_t end = data.find('e', pos);
    if (end == std::string::npos) {
      throw std::invalid_argument("Unterminated bencode integer");
    }
    if (end == pos) {
      throw std::invalid_argument("Empty bencode integer");
    }

    const std::string token = data.substr(pos, end - pos);
    const size_t first_digit = token.front() == '-' ? 1 : 0;
    if (first_digit == token.size()) {
      throw std::invalid_argument("Invalid bencode integer");
    }
    for (size_t i = first_digit; i < token.size(); ++i) {
      if (!std::isdigit(static_cast< unsigned char >(token[i]))) {
        throw std::invalid_argument("Invalid character in bencode integer");
      }
    }
    if ((token[first_digit] == '0' && token.size() - first_digit > 1) || token == "-0") {
      throw std::invalid_argument("Non-canonical bencode integer");
    }

    int64_t value = 0;
    const char *begin = token.data();
    const char *finish = begin + token.size();
    const auto result = std::from_chars(begin, finish, value);
    if (result.ec != std::errc{} || result.ptr != finish) {
      throw std::invalid_argument("Bencode integer is out of range");
    }
    pos = end + 1;
    return Value{value};
  }

  Value Parser::parse_string()
  {
    const size_t colon = data.find(':', pos);
    if (colon == std::string::npos) {
      throw std::invalid_argument("Missing ':' in bencode string length");
    }
    if (colon == pos) {
      throw std::invalid_argument("Empty bencode string length");
    }

    const std::string token = data.substr(pos, colon - pos);
    for (unsigned char c : token) {
      if (!std::isdigit(c)) {
        throw std::invalid_argument("Invalid bencode string length");
      }
    }
    if (token.size() > 1 && token.front() == '0') {
      throw std::invalid_argument("Non-canonical bencode string length");
    }

    size_t length = 0;
    const auto conversion = std::from_chars(token.data(), token.data() + token.size(), length);
    if (conversion.ec != std::errc{} || conversion.ptr != token.data() + token.size()) {
      throw std::invalid_argument("Bencode string length is out of range");
    }

    pos = colon + 1;
    if (length > data.size() - pos) {
      throw std::invalid_argument("Bencode string length exceeds remaining data");
    }
    std::string str = data.substr(pos, length);
    pos += length;
    return Value{std::move(str)};
  }

  Value Parser::parse_list()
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
    return Value{list};
  }

  Value Parser::parse_dictionary(bool is_root)
  {
    pos++;
    dict dict;
    bool is_info_dict = false;
    size_t info_start = 0;
    size_t info_end = 0;

    while (pos < data.size() && data[pos] != 'e') {
      Value keyValue = parse();
      if (!std::holds_alternative< std::string >(keyValue.value)) {
        throw std::invalid_argument("Dictionary key is not a string\n");
      }
      std::string key = std::get< std::string >(keyValue.value);
      if (is_root && key == "info") {
        is_info_dict = true;
        info_start = pos;
      }
      Value value = parse();
      if (is_root && key == "info") {
        info_end = pos;
      }
      if (!dict.emplace(key, std::move(value)).second) {
        throw std::invalid_argument("Duplicate bencode dictionary key: " + key);
      }
    }
    if (pos >= data.size()) {
      throw std::invalid_argument("Unclosed dictionary in bencode\n");
    }
    pos++;
    if (is_root && is_info_dict) {
      rawInfoData = data.substr(info_start, info_end - info_start);
    }

    return Value{dict};
  }

  std::string Parser::extract_raw_dictionary(size_t start_pos) const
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

  Parser::Parser():
    pos(0),
    data(""),
    rawInfoData("")
  {}

  Parser::Parser(const std::string &data):
    pos(0),
    data(data),
    rawInfoData("")
  {}

  Value Parser::parse()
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

  Value Parser::parse(const std::string &str)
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

    Value root = parse_dictionary(true);
    if (pos != data.size()) {
      throw std::invalid_argument("Trailing data after bencode root dictionary");
    }
    return root;
  }

  Value Parser::parse_root()
  {
    if (pos >= data.size()) {
      throw std::invalid_argument("Empty data\n");
    }
    if (data[pos] != 'd') {
      throw std::invalid_argument("Root is not a dictionary\n");
    }
    Value root = parse_dictionary(true);
    if (pos != data.size()) {
      throw std::invalid_argument("Trailing data after bencode root dictionary");
    }
    return root;
  }

  std::string Parser::getData() const noexcept
  {
    return data;
  }

  std::string Parser::getRawInfo() const noexcept
  {
    return rawInfoData;
  }
}
