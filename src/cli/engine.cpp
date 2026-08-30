#include "engine.hpp"
#include <exception>
#include <iostream>
#include <string>
#include "torrent/exception.hpp"

CLIEngine::CLIEngine() noexcept:
  parser()
{
  registerCommands();
}

void CLIEngine::registerCommands() noexcept
{
  commands_["info"] = [this](auto& in, auto& out) { cmdInfo(in, out); };
  commands_["help"] = [this](auto& in, auto& out) { cmdHelp(in, out); };
}

void CLIEngine::run(std::istream& in, std::ostream& out)
{
  std::string cmd;
  while (in >> cmd) {
    try {
      commands_.at(cmd)(in, out);
    } catch (const TorrentParserException& e) {
      out << e.what();
      in.ignore(std::numeric_limits< std::streamsize >::max(), '\n');
    } catch (const std::exception &) {
      out << "<INVALID COMMAND>\n";
      in.ignore(std::numeric_limits< std::streamsize >::max(), '\n');
    }
  }
}


