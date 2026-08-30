#include "torrent_parser.hpp"
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include "bencode/parser.hpp"
#include "bencode/value.hpp"
#include "torrent/torrent_file.hpp"
#include "torrent/exception.hpp"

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
    res = TorrentFile(std::get< std::map< std::string, BencodeValue > >(parser.parse().value), parser.getRawInfo());
  } catch (const std::exception &e) {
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
  std::string content;
  if (file.is_open()) {
    std::stringstream buffer;
    buffer << file.rdbuf();
    content = buffer.str();
    file.close();
  }
  return parse(content);
}
