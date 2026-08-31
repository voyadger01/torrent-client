#ifndef ENGINE_HPP
#define ENGINE_HPP

#include <functional>
#include <istream>
#include <map>
#include <ostream>
#include <string>
#include "torrent/torrent_parser.hpp"

class CLIEngine // протестить
{
private:
  using cmd_t = std::function< void(std::istream &, std::ostream &) >;
  std::map< std::string, cmd_t > commands_;
  void registerCommands() noexcept;
  TorrentParser parser;

  void cmdInfo(std::istream &, std::ostream &);
  void cmdHelp(std::istream &, std::ostream &);

public:
  CLIEngine() noexcept;
  void run(std::istream &, std::ostream &);
};

#endif
