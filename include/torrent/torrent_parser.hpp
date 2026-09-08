#pragma once

#include <string>
#include "bencode/parser.hpp"
#include "torrent_file.hpp"

class TorrentParser
{
private:
  BencodeParser parser;

public:
  TorrentParser();
  TorrentParser(const std::string &data);
  TorrentFile parse();
  TorrentFile parse(const std::string &str);
  TorrentFile parseFromFile(const std::string &filename);
};
