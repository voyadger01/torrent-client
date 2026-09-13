#pragma once

#include <string>
#include "bencode/parser.hpp"
#include "torrent_file.hpp"

namespace torrent_client::torrent
{

  class Parser
  {
  private:
    bencode::Parser parser;

  public:
    Parser();
    Parser(const std::string &data);
    File parse();
    File parse(const std::string &str);
    File parseFromFile(const std::string &filename);
  };
}
