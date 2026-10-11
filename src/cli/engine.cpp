#include "cli/engine.hpp"
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include "torrent/download_stats.hpp"
#include "torrent/torrent_client.hpp"
#include "torrent/torrent_file.hpp"
#include "torrent/torrent_parser.hpp"

namespace torrent_client::cli
{
  namespace
  {
    volatile std::sig_atomic_t stop_requested = 0;
    std::shared_ptr< torrent::Client > client;

    void signal_handler(int)
    {
      stop_requested = 1;
    }

    std::string format_size(uint64_t bytes)
    {
      const char *units[] = {"B", "KB", "MB", "GB"};
      double size = static_cast< double >(bytes);
      int i = 0;
      while (size >= 1024.0 && i < 3) {
        size /= 1024.0;
        ++i;
      }
      std::ostringstream out;
      if (i == 0) {
        out << bytes << ' ' << units[i];
      } else {
        out << std::fixed << std::setprecision(2) << size << ' ' << units[i];
      }
      return out.str();
    }

    void show_progress(const torrent::Stats &stats)
    {
      constexpr int bar_width = 20;
      int filled = static_cast< int >(stats.progress / 100.0 * bar_width);

      std::cout << "\r[";
      for (int i = 0; i < bar_width; ++i) {
        std::cout << (i < filled ? '#' : '-');
      }
      std::cout << "] " << std::fixed << std::setprecision(1) << stats.progress << "%";
      std::cout << " | " << format_size(stats.downloaded_bytes) << " / " << format_size(stats.total_bytes);
      std::cout << " | " << format_size(static_cast< uint64_t >(stats.download_speed)) << "/s";
      std::cout << " | " << stats.connected_peers << "/" << stats.total_peers << " peers";
      if (stats.eta != "N/A") {
        std::cout << " | ETA: " << stats.eta;
      }
      std::cout << std::flush;
    }

    void print_usage(const char *name)
    {
      std::cout << "Usage:\n";
      std::cout << "  " << name << " info <torrent>\n";
      std::cout << "  " << name << " files <torrent>\n";
      std::cout << "  " << name << " validate <torrent>\n";
      std::cout << "  " << name << " download <torrent> [-d <dir>] [-m <peers>]\n";
    }
  }

  int Engine::run(int argc, char **argv)
  {
    if (argc < 3) {
      print_usage(argv[0]);
      return 1;
    }

    const std::string command = argv[1];
    if (command == "info" && argc == 3) {
      return command_info(argv[2]);
    }
    if (command == "files" && argc == 3) {
      return command_files(argv[2]);
    }
    if (command == "validate" && argc == 3) {
      return command_validate(argv[2]);
    }
    if (command == "download") {
      std::string download_dir = "./downloads";
      int max_peers = 20;
      for (int i = 3; i < argc; ++i) {
        std::string arg = argv[i];
        if ((arg == "-d" || arg == "--download-dir") && i + 1 < argc) {
          download_dir = argv[++i];
        } else if ((arg == "-m" || arg == "--max-peers") && i + 1 < argc) {
          try {
            const std::string value = argv[++i];
            size_t parsed_chars = 0;
            max_peers = std::stoi(value, &parsed_chars);
            if (parsed_chars != value.size()) {
              throw std::invalid_argument("trailing characters");
            }
          } catch (const std::exception &) {
            std::cerr << "Invalid max peer count\n";
            return 1;
          }
          if (max_peers <= 0) {
            std::cerr << "Max peer count must be positive\n";
            return 1;
          }
        } else if (i == 2 && argc > 2) {
          continue;
        } else {
          print_usage(argv[0]);
          return 1;
        }
      }
      return command_download(argv[2], download_dir.c_str(), max_peers);
    }

    print_usage(argv[0]);
    return 1;
  }

  int Engine::command_info(const char *path) const
  {
    try {
      torrent::File file = torrent::Parser().parseFromFile(path);
      std::cout << "Torrent: " << path << '\n';
      std::cout << "  Name: " << file.getName() << '\n';
      std::cout << "  Size: " << format_size(file.getTotalLength()) << '\n';
      std::cout << "  Pieces: " << file.getPiecesArray().size() << '\n';
      std::cout << "  Piece size: " << format_size(file.getPieceLength()) << '\n';
      std::cout << "  Info hash: " << file.getInfoHashHex() << '\n';
      std::cout << "  Tracker: " << file.getAnnounce() << '\n';
      std::cout << "  Type: " << (file.isMultiFile() ? "multi-file" : "single-file") << '\n';
      return 0;
    } catch (const std::exception &e) {
      std::cerr << "Error: " << e.what() << '\n';
      return 1;
    }
  }

  int Engine::command_files(const char *path) const
  {
    try {
      torrent::File file = torrent::Parser().parseFromFile(path);
      auto files = file.getFiles();
      for (size_t i = 0; i < files.size(); ++i) {
        std::cout << i + 1 << ". " << files[i].getPathString() << " (" << format_size(files[i].length) << ")\n";
      }
      return 0;
    } catch (const std::exception &e) {
      std::cerr << "Error: " << e.what() << '\n';
      return 1;
    }
  }

  int Engine::command_validate(const char *path) const
  {
    try {
      torrent::Parser().parseFromFile(path);
      std::cout << "Valid torrent: " << path << '\n';
      return 0;
    } catch (const std::exception &e) {
      std::cerr << "Invalid torrent: " << e.what() << '\n';
      return 1;
    }
  }

  int Engine::command_download(const char *path, const char *download_dir, int max_peers) const
  {
    std::cout << "Downloading: " << path << '\n';
    std::cout << "Directory: " << download_dir << '\n';
    std::cout << "Max peers: " << max_peers << '\n';
    std::cout << "Press Ctrl+C to stop\n\n";

    client = std::make_shared< torrent::Client >(path, download_dir, max_peers);
    std::signal(SIGINT, signal_handler);
    client->start();

    while (!stop_requested && !client->is_complete() && client->is_running()) {
      show_progress(client->get_stats());
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }

    std::cout << '\n';
    if (stop_requested) {
      std::cout << "Download stopped by user\n";
      client->stop();
    } else if (client->is_complete()) {
      std::cout << "Download complete!\n";
    } else {
      std::cout << "Download failed\n";
    }

    client.reset();
    stop_requested = 0;
    return 0;
  }
}
