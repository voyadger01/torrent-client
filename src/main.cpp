#include "cli/engine.hpp"
#include "log/log_dest.hpp"
#include "log/logger.hpp"

int main(int argc, char **argv)
{
  torrent_client::log::Logger::getInstance().init(torrent_client::log::Destination::CONSOLE);
  return torrent_client::cli::Engine().run(argc, argv);
}
