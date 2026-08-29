#include <string>
#include "bencode/parser.hpp"
#include "torrent_file.hpp"

class TorrentParser
{
private:
  BencodeParser parser;

public:
  TorrentParser(const std::string &data);
  TorrentFile parse();
};
