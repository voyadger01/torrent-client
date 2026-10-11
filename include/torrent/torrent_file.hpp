#ifndef TORRENT_FILE_HPP
#define TORRENT_FILE_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "bencode/value.hpp"

namespace torrent_client::torrent
{

  struct FileInfo
  {
    int64_t length = 0;
    std::vector< std::string > path;
    uint64_t offset = 0;

    std::string getFileName() const;
    std::string getPathString() const;
    std::string getFileSize() const;
  };

  class File
  {
  private:
    std::map< std::string, bencode::Value > poles;
    std::string rawInfoData;

    std::map< std::string, bencode::Value > getInfoDict() const;
    void validate() const;

  public:
    File() = default;
    explicit File(const std::map< std::string, bencode::Value > &data, const std::string &rawInfoData);

    std::string getAnnounce() const;
    std::vector< std::string > getAnnounceList() const;
    std::string getComment() const;
    std::string getCreator() const;
    int64_t getCreationDate() const;
    std::string getCreationDateStr() const;
    std::string getEncoding() const;
    std::string getName() const;
    int64_t getLength() const;
    int64_t getPieceLength() const;
    std::string getPieceLengthStr() const;
    std::string getPiecesString() const;
    std::vector< std::array< unsigned char, 20 > > getPiecesArray() const;
    std::string getInfoHash() const;
    std::string getInfoHashHex() const;
    std::vector< unsigned char > getInfoHashBytes() const;
    std::string getInfoHashBytesStr() const;

    bool isMultiFile() const;
    bool isSingleFile() const;

    std::string getSizeStr() const;
    int64_t getSize() const;
    std::vector< FileInfo > getFiles() const;
    FileInfo getFileInfo(size_t index) const;
    int64_t getTotalLength() const;
  };

}
#endif
