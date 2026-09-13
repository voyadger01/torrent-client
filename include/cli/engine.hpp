#pragma once

namespace torrent_client::cli
{
  class Engine
  {
  public:
    int run(int argc, char **argv);

  private:
    int command_info(const char *path) const;
    int command_files(const char *path) const;
    int command_validate(const char *path) const;
    int command_download(const char *path, const char *download_dir, int max_peers) const;
  };
}
