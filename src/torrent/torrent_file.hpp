#ifndef TORRENT_FILE_HPP
#define TORRENT_FILE_HPP

#include <array>
#include <cstdint>
#include <string>
#include "bencode/value.hpp"

struct TorrentFile
{
  std::map< std::string, BencodeValue > poles;

  std::string getAnnounce();
  std::vector< std::string > getAnnounceList();
  std::string getComment();
  std::string getCreator();
  int64_t getCreationDate();
  std::string getEncoding();
  std::string getName();
  int64_t getLength();
  int64_t getPieceLength();
  std::string getPiecesString();
  std::vector< std::array< unsigned char, 20 > > getPiecesArray();
};

#endif
