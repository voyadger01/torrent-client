#include "bencode/parser.hpp"
#include "torrent_file.hpp"
#include <string>

class TorrentParser
{
private:
  BencodeParser parser;
public:
  TorrentParser(const std::string& data):
    parser(data)
  {}
  TorrentFile parse();
};
