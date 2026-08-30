#ifndef TORRENT_FILE_HPP
#define TORRENT_FILE_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "bencode/value.hpp"

struct TorrentFileInfo
{
  int64_t length;
  std::vector< std::string > path;
  std::string getFileName() const;
  std::string getPathString() const;
};

class TorrentFile
{
private:
  std::map< std::string, BencodeValue > poles;
  std::string rawData;

  std::string getRawInfo() const;
  std::map< std::string, BencodeValue > getInfoDict() const;
  void validate() const;

public:
  TorrentFile() = default;
  explicit TorrentFile(const std::map< std::string, BencodeValue > &data, const std::string &rawData);

  std::string getAnnounce() const;
  std::vector< std::string > getAnnounceList() const;
  std::string getComment() const;
  std::string getCreator() const;
  int64_t getCreationDate() const;
  std::string getEncoding() const;
  std::string getName() const;
  int64_t getLength() const;
  int64_t getPieceLength() const;
  std::string getPiecesString() const;
  std::vector< std::array< unsigned char, 20 > > getPiecesArray() const;
  std::string getInfoHash() const;
  std::string getInfoHashHex() const;
  std::vector< unsigned char > getInfoHashBytes() const;

  bool isMultiFile() const;
  bool isSingleFile() const;

  std::vector< TorrentFileInfo > getFiles() const;
  TorrentFileInfo getFileInfo(size_t index) const;
  int64_t getTotalLength() const;
};

#endif
