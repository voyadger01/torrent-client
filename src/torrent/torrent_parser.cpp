#include "torrent_parser.hpp"
#include <string>

TorrentParser::TorrentParser(const std::string &data):
  parser(data)
{}

TorrentFile TorrentParser::parse()
{}
