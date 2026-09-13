#include "cli/engine.hpp"

int main(int argc, char **argv)
{
  return torrent_client::cli::Engine().run(argc, argv);
}
