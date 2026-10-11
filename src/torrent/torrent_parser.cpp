#include "torrent/torrent_parser.hpp"
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include "bencode/parser.hpp"
#include "bencode/value.hpp"
#include "torrent/exception.hpp"
#include "torrent/torrent_file.hpp"

namespace torrent_client::torrent
{
  Parser::Parser():
    parser()
  {}

  Parser::Parser(const std::string &data):
    parser(data)
  {}

  File Parser::parse()
  {
    File res;
    try {
      auto parsed_value = parser.parse_root();
      res = File(std::get< std::map< std::string, bencode::Value > >(parsed_value.value), parser.getRawInfo());
    } catch (const std::exception &e) {
      throw ParserException(e.what());
    }
    return res;
  }

  File Parser::parse(const std::string &str)
  {
    parser = bencode::Parser(str);
    return parse();
  }

  File Parser::parseFromFile(const std::string &filename)
  {
    std::ifstream file(filename, std::ios::binary);
    if (!file.is_open()) {
      throw std::runtime_error("Can`t open file\n");
    }
    std::string content;
    std::stringstream buffer;
    buffer << file.rdbuf();
    content = buffer.str();
    file.close();
    return parse(content);
  }
}
