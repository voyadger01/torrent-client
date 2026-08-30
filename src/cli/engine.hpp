#ifndef ENGINE_HPP
#define ENGINE_HPP

#include <functional>
#include <istream>
#include <map>
#include <ostream>
#include <string>
#include "torrent/torrent_parser.hpp"

class CLIEngine
{
private:
  TorrentParser parser;
  std::map< std::string, std::function< void(std::istream&, std::ostream&) > > commands;
  void registerCommands() noexcept;

  void info(std::istream&, std::ostream&);
  void faq(std::istream&, std::ostream&);
  
public:
  CLIEngine() noexcept;
  void run();
};

#endif
