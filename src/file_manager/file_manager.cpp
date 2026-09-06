#include "file_manager.hpp"
#include "log/logger.hpp"

#ifdef _WIN32
#include <io.h>
#define F_OK 0
#else
#include <unistd.h>
#endif

FileManager::FileManager(const TorrentFile &torrent, const std::string &download_dir):
  download_dir_(download_dir),
  total_size_(torrent.getTotalLength()),
  initialized_(false),
  downloaded_bytes_(0)
{
  files_ = torrent.getFiles();
  if (files_.empty()) {
    Logger::error("No files found in torrent");
    return;
  }
  Logger::info("FileManager initialized:");
  Logger::info("  - " + std::to_string(files_.size()) + " files");
  Logger::info("  - Total size: " + std::to_string(total_size_) + " bytes");
  Logger::info("  - Download directory: " + download_dir_);

  initialize_files();
}
