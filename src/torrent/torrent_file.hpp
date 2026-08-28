#ifndef TORRENT_FILE_HPP
#define TORRENT_FILE_HPP

#include <map>
#include <string>
#include "bencode/value.hpp"

struct TorrentFile
{
  std::string announce;
  std::map< std::string, BencodeValue > info;
};

#endif
