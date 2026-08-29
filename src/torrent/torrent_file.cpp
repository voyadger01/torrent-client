#include "torrent_file.hpp"
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>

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
  std::map< std::string, BencodeValue > getInfoDict(const TorrentFile &tf)
  {
    auto it = tf.poles.find("info");
    if (it == tf.poles.end()) {
      throw std::runtime_error("No 'info' key in torrent file");
    }
    return std::get< std::map< std::string, BencodeValue > >(it->second.value);
  }
}

std::string TorrentFile::getAnnounce()
{
  return getValueFromDict< std::string >(poles, "announce");
}


std::vector< std::string > TorrentFile::getAnnounceList()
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

std::string TorrentFile::getComment()
{
  auto it = poles.find("comment");
  if (it == poles.end()) {
    return "";
  }
  return std::get< std::string >(it->second.value);
}

std::string TorrentFile::getCreator()
{
  auto it = poles.find("created by");
  if (it == poles.end()) {
    return "";
  }
  return std::get< std::string >(it->second.value);
}

int64_t TorrentFile::getCreationDate()
{
  auto it = poles.find("creation date");
  if (it == poles.end()) {
    return 0;
  }
  return std::get< int64_t >(it->second.value);
}

std::string TorrentFile::getEncoding()
{
  auto it = poles.find("encoding");
  if (it == poles.end()) {
    return "UTF-8";
  }
  return std::get< std::string >(it->second.value);
}

std::string TorrentFile::getName()
{
  auto infoDict = getInfoDict(*this);
  return getValueFromDict< std::string >(infoDict, "name");
}

int64_t TorrentFile::getLength()
{
  auto infoDict = getInfoDict(*this);
  return getValueFromDict< int64_t >(infoDict, "length");
}

int64_t TorrentFile::getPieceLength()
{
  auto infoDict = getInfoDict(*this);
  return getValueFromDict< int64_t >(infoDict, "piece length");
}

std::string TorrentFile::getPiecesString()
{
  auto infoDict = getInfoDict(*this);
  return getValueFromDict< std::string >(infoDict, "pieces");
}

std::vector< std::array< unsigned char, 20 > > TorrentFile::getPiecesArray()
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
