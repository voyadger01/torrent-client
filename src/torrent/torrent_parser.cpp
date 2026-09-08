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

TorrentParser::TorrentParser():
  parser()
{}

TorrentParser::TorrentParser(const std::string &data):
  parser(data)
{}

TorrentFile TorrentParser::parse()
{
  TorrentFile res;
  try {
    auto parsed_value = parser.parse_root();
    res = TorrentFile(std::get< std::map< std::string, BencodeValue > >(parsed_value.value), parser.getRawInfo());  } 
  catch (const std::exception &e) {
    throw TorrentParserException(e.what());
  }
  return res;
}

TorrentFile TorrentParser::parse(const std::string &str)
{
  parser = BencodeParser(str);
  return parse();
}

TorrentFile TorrentParser::parseFromFile(const std::string &filename)
{
  std::ifstream file(filename);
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
