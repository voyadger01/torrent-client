#include "torrent_parser.hpp"
#include <string>
#include "bencode/parser.hpp"
#include "torrent/torrent_file.hpp"

TorrentParser::TorrentParser():
  parser()
{}

TorrentParser::TorrentParser(const std::string &data):
  parser(data)
{}

TorrentFile TorrentParser::parse()
{}

TorrentFile TorrentParser::parse(const std::string &str)
{
  parser = BencodeParser(str);
  return parse();
}
