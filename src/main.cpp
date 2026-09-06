#include <chrono>
#include <csignal>
#include <iostream>
#include <memory>
#include <thread>
#include <CLI/CLI.hpp>
#include "torrent/torrent_client.hpp"
#include "torrent/torrent_file.hpp"
#include "torrent/torrent_parser.hpp"

static volatile std::sig_atomic_t g_stop_requested = 0;
static std::shared_ptr< TorrentClient > g_client = nullptr;

void signal_handler(int)
{
  g_stop_requested = 1;
  if (g_client) {
    std::cout << "\nStopping download..." << std::endl;
    g_client->stop();
  }
}
std::string format_size(uint64_t bytes)
{
  const char *units[] = {"B", "KB", "MB", "GB"};
  double size = static_cast< double >(bytes);
  int i = 0;
  while (size >= 1024.0 && i < 3) {
    size /= 1024.0;
    i++;
  }
  char buf[32];
  if (i == 0) {
    snprintf(buf, sizeof(buf), "%llu %s", (unsigned long long)bytes, units[i]);
  } else {
    snprintf(buf, sizeof(buf), "%.2f %s", size, units[i]);
  }
  return std::string(buf);
}

void show_progress(const DownloadStats &stats)
{
  int bar_width = 20;
  int filled = static_cast< int >(stats.progress / 100.0 * bar_width);

  std::cout << "\r[";
  for (int i = 0; i < bar_width; ++i) {
    std::cout << (i < filled ? '#' : '-');
  }
  std::cout << "] ";

  std::cout << std::fixed << std::setprecision(1) << stats.progress << "%";

  std::cout << " | " << format_size(stats.downloaded_bytes) << " / " << format_size(stats.total_bytes);

  std::cout << " | " << format_size(static_cast< uint64_t >(stats.download_speed)) << "/s";

  std::cout << " | " << stats.connected_peers << "/" << stats.total_peers << " peers";

  if (stats.eta != "N/A") {
    std::cout << " | ETA: " << stats.eta;
  }

  std::cout << std::flush;
}
void cmd_info(const std::string &path)
{
  try {
    TorrentParser parser;
    TorrentFile file = parser.parseFromFile(path);

    std::cout << "\nTorrent: " << path << "\n";
    std::cout << "  Name: " << file.getName() << "\n";
    std::cout << "  Size: " << format_size(file.getTotalLength()) << "\n";
    std::cout << "  Pieces: " << file.getPiecesArray().size() << "\n";
    std::cout << "  Piece size: " << format_size(file.getPieceLength()) << "\n";
    std::cout << "  Info hash: " << file.getInfoHashHex() << "\n";
    std::cout << "  Tracker: " << file.getAnnounce() << "\n";

    if (file.isMultiFile()) {
      auto files = file.getFiles();
      std::cout << "  Files (" << files.size() << "):\n";
      for (size_t i = 0; i < files.size(); ++i) {
        std::cout << "    " << (i + 1) << ". " << files[i].getPathString() << " (" << format_size(files[i].length)
                  << ")\n";
      }
    }
    std::cout << "\n";

  } catch (const std::exception &e) {
    std::cerr << "Error: " << e.what() << "\n";
  }
}

void cmd_download(const std::string &path, const std::string &download_dir, int max_peers)
{
  std::cout << "Downloading: " << path << "\n";
  std::cout << "  Directory: " << download_dir << "\n";
  std::cout << "  Max peers: " << max_peers << "\n";
  std::cout << "Press Ctrl+C to stop\n\n";

  g_client = std::make_shared< TorrentClient >(path, download_dir, max_peers);
  std::signal(SIGINT, signal_handler);

  g_client->start();
  while (!g_stop_requested && !g_client->is_complete() && g_client->is_running()) {
    auto stats = g_client->get_stats();
    show_progress(stats);
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
  }

  std::cout << "\n";

  if (g_stop_requested) {
    std::cout << "Download stopped by user\n";
    g_client->stop();
  } else if (g_client->is_complete()) {
    std::cout << "Download complete!\n";
    std::cout << "  Saved to: " << download_dir << "\n";
  } else {
    std::cout << "Download failed\n";
  }

  g_client = nullptr;
  g_stop_requested = 0;
}

void cmd_status()
{
  if (!g_client || g_client->is_complete()) {
    std::cout << "No active download\n";
    return;
  }

  auto stats = g_client->get_stats();

  std::cout << "\nStatus:\n";
  std::cout << "  Progress: " << std::fixed << std::setprecision(1) << stats.progress << "%\n";
  std::cout << "  Downloaded: " << format_size(stats.downloaded_bytes) << " / " << format_size(stats.total_bytes)
            << "\n";
  std::cout << "  Speed: " << format_size(static_cast< uint64_t >(stats.download_speed)) << "/s\n";
  std::cout << "  Pieces: " << stats.completed_pieces << " / " << stats.total_pieces << "\n";
  std::cout << "  Peers: " << stats.connected_peers << " connected\n";
  std::cout << "  ETA: " << stats.eta << "\n";
}

int main(int argc, char **argv)
{
  CLI::App app{"BitTorrent Client", "torrent-client"};
  app.require_subcommand(1);

  std::string download_dir = "./downloads";
  int max_peers = 20;

  app.add_option("-d,--download-dir", download_dir, "Download directory");
  app.add_option("-m,--max-peers", max_peers, "Max peers");

  auto info_cmd = app.add_subcommand("info", "Show torrent info");
  std::string info_path;
  info_cmd->add_option("torrent", info_path, "Torrent file")->required();
  info_cmd->callback([&]() {
    cmd_info(info_path);
  });
  auto dl_cmd = app.add_subcommand("download", "Download torrent");
  std::string dl_path;
  dl_cmd->add_option("torrent", dl_path, "Torrent file")->required();
  dl_cmd->callback([&]() {
    cmd_download(dl_path, download_dir, max_peers);
  });
  auto status_cmd = app.add_subcommand("status", "Show download status");
  status_cmd->callback(cmd_status);

  try {
    CLI11_PARSE(app, argc, argv);
  } catch (const CLI::ParseError &e) {
    return app.exit(e);
  }

  return 0;
}
