#include "torrent/torrent_file.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <ios>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#include <openssl/sha.h>
#include "bencode/value.hpp"

namespace
{
  template< class T >
  T getValueFromDict(const std::map< std::string, BencodeValue > &dict, const std::string &key)
  {
    auto it = dict.find(key);
    if (it == dict.end()) {
      throw std::runtime_error("Key not found: " + key + '\n');
    }
    try {
      return std::get< T >(it->second.value);
    } catch (const std::bad_variant_access &e) {
      throw std::runtime_error("Wrong type for key: " + key + '\n');
    }
  }

  bool is_string(const BencodeValue &v)
  {
    return std::holds_alternative< std::string >(v.value);
  }
  bool is_integer(const BencodeValue &v)
  {
    return std::holds_alternative< int64_t >(v.value);
  }
  bool is_dict(const BencodeValue &v)
  {
    return std::holds_alternative< std::map< std::string, BencodeValue > >(v.value);
  }
  bool is_list(const BencodeValue &v)
  {
    return std::holds_alternative< std::vector< BencodeValue > >(v.value);
  }
  std::string from_bytes_to_other(int64_t size)
  {
    if (size >= 1024 * 1024 * 1024) {
      return std::to_string(size / (1024 * 1024 * 1024)) + "GB";
    }
    if (size >= 1024 * 1024) {
      return std::to_string(size / (1024 * 1024)) + "MB";
    }
    if (size >= 1024) {
      return std::to_string(size / 1024) + "KB";
    } else {
      return std::to_string(size) + "B";
    }
  }
  std::string formatTimestamp(int64_t timestamp)
  {
    time_t time = static_cast< time_t >(timestamp);
    struct tm *tm_info = localtime(&time);
    char buffer[80];
    strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", tm_info);
    return std::string(buffer);
  }

  void calculate_offsets(std::vector< TorrentFileInfo > &files)
  {
    uint64_t offset = 0;
    for (auto &file : files) {
      file.offset = offset;
      offset += file.length;
    }
  }
}

std::map< std::string, BencodeValue > TorrentFile::getInfoDict() const
{
  auto it = poles.find("info");
  if (it == poles.end()) {
    throw std::runtime_error("No 'info' key in torrent file");
  }
  return std::get< std::map< std::string, BencodeValue > >(it->second.value);
}

void TorrentFile::validate() const
{
  if (!is_string(poles.at("announce"))) {
    throw std::runtime_error("Announce must be string\n");
  }
  const auto &info = poles.at("info");
  if (!is_dict(info)) {
    throw std::runtime_error("Info must be dictionary\n");
  }
  const auto &info_dict = std::get< std::map< std::string, BencodeValue > >(info.value);
  if (!is_string(info_dict.at("name"))) {
    throw std::runtime_error("Name must be string\n");  
  } 
  if (!is_integer(info_dict.at("piece length"))) {
    throw std::runtime_error("Piece length must be integer\n");  
  }
  if (!is_string(info_dict.at("pieces"))) {
    throw std::runtime_error("Pieces must be string\n");  
  }
  if (isSingleFile()) {
    if (!is_integer(info_dict.at("length"))) {
      throw std::runtime_error("Length must be integer\n");  
    }    
  }

}

TorrentFile::TorrentFile(const std::map< std::string, BencodeValue > &data, const std::string &rawInfoData):
  poles(data),
  rawInfoData(rawInfoData)
{
  validate();
}

std::string TorrentFile::getAnnounce() const
{
  return getValueFromDict< std::string >(poles, "announce");
}

std::vector< std::string > TorrentFile::getAnnounceList() const
{
  std::vector< std::string > result;
  auto it = poles.find("announce-list");
  if (it == poles.end()) {
    return result;
  }
  try {
    auto outerList = std::get< std::vector< BencodeValue > >(it->second.value);
    for (const auto &innerListValue : outerList) {
      auto innerList = std::get< std::vector< BencodeValue > >(innerListValue.value);
      for (const auto &urlValue : innerList) {
        result.push_back(std::get< std::string >(urlValue.value));
      }
    }
  } catch (const std::bad_variant_access &e) {
  }
  return result;
}

std::string TorrentFile::getComment() const
{
  auto it = poles.find("comment");
  if (it == poles.end()) {
    return "";
  }
  return std::get< std::string >(it->second.value);
}

std::string TorrentFile::getCreator() const
{
  auto it = poles.find("created by");
  if (it == poles.end()) {
    return "";
  }
  return std::get< std::string >(it->second.value);
}

int64_t TorrentFile::getCreationDate() const
{
  auto it = poles.find("creation date");
  if (it == poles.end()) {
    return 0;
  }
  return std::get< int64_t >(it->second.value);
}

std::string TorrentFile::getEncoding() const
{
  auto it = poles.find("encoding");
  if (it == poles.end()) {
    return "UTF-8";
  }
  return std::get< std::string >(it->second.value);
}

std::string TorrentFile::getName() const
{
  auto infoDict = getInfoDict();
  return getValueFromDict< std::string >(infoDict, "name");
}

int64_t TorrentFile::getLength() const
{
  auto infoDict = getInfoDict();
  return getValueFromDict< int64_t >(infoDict, "length");
}

int64_t TorrentFile::getPieceLength() const
{
  auto infoDict = getInfoDict();
  return getValueFromDict< int64_t >(infoDict, "piece length");
}

std::string TorrentFile::getPiecesString() const
{
  auto infoDict = getInfoDict();
  return getValueFromDict< std::string >(infoDict, "pieces");
}

std::vector< std::array< unsigned char, 20 > > TorrentFile::getPiecesArray() const
{
  std::string piecesData = getPiecesString();
  std::vector< std::array< unsigned char, 20 > > result;
  size_t pieceCount = piecesData.size() / 20;
  result.reserve(pieceCount);
  for (size_t i = 0; i < pieceCount; ++i) {
    std::array< unsigned char, 20 > hash;
    std::memcpy(hash.data(), piecesData.data() + i * 20, 20);
    result.push_back(hash);
  }
  return result;
}

bool TorrentFile::isMultiFile() const
{
  try {
    auto infoDict = getInfoDict();
    return infoDict.find("files") != infoDict.end();
  } catch (...) {
    return false;
  }
}

bool TorrentFile::isSingleFile() const
{
  try {
    auto infoDict = getInfoDict();
    return infoDict.find("length") != infoDict.end();
  } catch (...) {
    return false;
  }
}

std::vector< TorrentFileInfo > TorrentFile::getFiles() const
{
  std::vector< TorrentFileInfo > result;
  if (isSingleFile()) {
    TorrentFileInfo fileInfo;
    fileInfo.length = getLength();
    fileInfo.path.push_back(getName());
    fileInfo.offset = 0;
    result.push_back(fileInfo);
    return result;
  }
  auto infoDict = getInfoDict();
  auto filesIt = infoDict.find("files");
  if (filesIt == infoDict.end()) {
    return result;
  }
  try {
    auto filesList = std::get< std::vector< BencodeValue > >(filesIt->second.value);
    result.reserve(filesList.size());
    for (const auto &fileValue : filesList) {
      auto fileDict = std::get< std::map< std::string, BencodeValue > >(fileValue.value);
      TorrentFileInfo fileInfo;
      fileInfo.length = getValueFromDict< int64_t >(fileDict, "length");
      auto pathIt = fileDict.find("path");
      if (pathIt != fileDict.end()) {
        auto pathList = std::get< std::vector< BencodeValue > >(pathIt->second.value);
        for (const auto &pathValue : pathList) {
          fileInfo.path.push_back(std::get< std::string >(pathValue.value));
        }
      }
      result.push_back(fileInfo);
    }
  } catch (const std::exception &e) {
    calculate_offsets(result);
    return result;
  }
  calculate_offsets(result);
  return result;
}

TorrentFileInfo TorrentFile::getFileInfo(size_t index) const
{
  auto files = getFiles();
  if (index >= files.size()) {
    throw std::out_of_range("File index out of range");
  }
  return files[index];
}

int64_t TorrentFile::getTotalLength() const
{
  if (isSingleFile()) {
    return getLength();
  }
  auto files = getFiles();
  int64_t total = 0;
  for (const auto &file : files) {
    total += file.length;
  }
  return total;
}

std::string TorrentFileInfo::getFileName() const
{
  if (path.empty()) {
    return "";
  }
  return path.back();
}

std::string TorrentFileInfo::getPathString() const
{
  std::string result;
  for (size_t i = 0; i < path.size(); ++i) {
    if (i > 0) {
      result += '/';
    }
    result += path[i];
  }
  return result;
}

std::string TorrentFile::getCreationDateStr() const
{
  return formatTimestamp(getCreationDate());
}

std::string TorrentFile::getPieceLengthStr() const
{
  return from_bytes_to_other(getPieceLength());
}

std::string TorrentFile::getInfoHash() const
{
  return getInfoHashHex();
}

std::string TorrentFile::getInfoHashHex() const
{
  auto bytes = getInfoHashBytes();
  std::stringstream ss;
  for (unsigned char c : bytes) {
    ss << std::hex << std::setw(2) << std::setfill('0') << static_cast< int >(c);
  }
  return ss.str();
}
std::vector< unsigned char > TorrentFile::getInfoHashBytes() const
{
  const std::string info = rawInfoData;
  std::vector< unsigned char > hash(SHA_DIGEST_LENGTH);
  SHA1(reinterpret_cast< const unsigned char * >(info.c_str()), info.size(), hash.data());
  return hash;
}
std::string TorrentFile::getSizeStr() const
{
  return from_bytes_to_other(getSize());
}

int64_t TorrentFile::getSize() const
{
  if (isSingleFile()) {
    return getLength();
  }
  std::vector< TorrentFileInfo > files = getFiles();
  int64_t size = 0;
  std::for_each(files.begin(), files.end(), [&size](const auto &file) {
    size += file.length;
  });
  return size;
}

std::string TorrentFileInfo::getFileSize() const
{
  return from_bytes_to_other(length);
}

std::string TorrentFile::getInfoHashBytesStr() const
{
  auto bytes = getInfoHashBytes();
  return std::string(bytes.begin(), bytes.end());
}
