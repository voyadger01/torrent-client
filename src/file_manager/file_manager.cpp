#include "file_manager/file_manager.hpp"
#include <filesystem>
#include <fstream>
#include "log/logger.hpp"

namespace torrent_client::file
{
#ifdef _WIN32
#include <io.h>
#define F_OK 0
#else
#include <unistd.h>
#endif

  Manager::Manager(const torrent::File &torrent, const std::string &download_dir):
    download_dir_(download_dir),
    total_size_(torrent.getTotalLength()),
    initialized_(false),
    downloaded_bytes_(0)
  {
    files_ = torrent.getFiles();
    if (files_.empty()) {
      log::Logger::error("No files found in torrent");
      return;
    }
    log::Logger::info("Manager initialized:");
    log::Logger::info("  - " + std::to_string(files_.size()) + " files");
    log::Logger::info("  - Total size: " + std::to_string(total_size_) + " bytes");
    log::Logger::info("  - Download directory: " + download_dir_);

    initialize_files();
  }

  Manager::~Manager()
  {
    close_all_files();
  }

  void Manager::write_piece(int piece_index, int piece_length, const std::vector< uint8_t > &data)
  {
    if (data.empty()) {
      log::Logger::warn("Empty data for piece " + std::to_string(piece_index));
      return;
    }
    uint64_t offset = static_cast< uint64_t >(piece_index) * piece_length;
    write_data(offset, data);
    std::lock_guard< std::mutex > lock(mutex_);
    downloaded_bytes_ += data.size();
  }

  void Manager::write_data(uint64_t offset, const std::vector< uint8_t > &data)
  {
    if (data.empty())
      return;
    std::lock_guard< std::mutex > lock(mutex_);
    if (offset + data.size() > total_size_) {
      log::Logger::error("Write data out of bounds: offset=" + std::to_string(offset)
                         + ", size=" + std::to_string(data.size()) + ", total=" + std::to_string(total_size_));
      return;
    }
    const torrent::FileInfo *file_info = find_file_by_offset(offset);
    if (!file_info) {
      log::Logger::error("No file found for offset " + std::to_string(offset));
      return;
    }
    uint64_t file_offset = offset - file_info->offset;
    std::string full_path = build_full_path(file_info->getPathString());
    auto &file_stream = get_file_stream(full_path);
    file_stream.seekp(static_cast< std::streamoff >(file_offset), std::ios::beg);
    if (!file_stream) {
      log::Logger::error("Failed to seek in file: " + full_path);
      return;
    }

    file_stream.write(reinterpret_cast< const char * >(data.data()), data.size());
    if (!file_stream) {
      log::Logger::error("Failed to write to file: " + full_path);
      return;
    }
    file_stream.flush();

    log::Logger::debug("Wrote " + std::to_string(data.size()) + " bytes at offset " + std::to_string(offset)
                       + " (file: " + file_info->getPathString() + ")");
  }

  bool Manager::exists() const
  {
    std::lock_guard< std::mutex > lock(mutex_);

    for (const auto &file_info : files_) {
      std::string full_path = build_full_path(file_info.getPathString());
      if (!std::filesystem::exists(full_path)) {
        return false;
      }

      auto file_size = std::filesystem::file_size(full_path);
      if (file_size < static_cast< uint64_t >(file_info.length)) {
        return false;
      }
    }
    return true;
  }

  uint64_t Manager::get_downloaded_size() const
  {
    std::lock_guard< std::mutex > lock(mutex_);

    if (!initialized_) {
      return 0;
    }
    if (downloaded_bytes_ > 0) {
      return downloaded_bytes_;
    }
    uint64_t total = 0;
    for (const auto &file_info : files_) {
      std::string full_path = build_full_path(file_info.getPathString());
      if (std::filesystem::exists(full_path)) {
        auto file_size = std::filesystem::file_size(full_path);
        total += file_size;
      }
    }
    return total;
  }

  bool Manager::is_piece_written(int piece_index, int piece_length) const
  {
    uint64_t offset = static_cast< uint64_t >(piece_index) * piece_length;
    uint64_t piece_size = piece_length;
    if (offset + piece_size > total_size_) {
      piece_size = total_size_ - offset;
    }

    const torrent::FileInfo *file_info = find_file_by_offset(offset);
    if (!file_info) {
      return false;
    }
    std::string full_path = build_full_path(file_info->getPathString());
    if (!std::filesystem::exists(full_path)) {
      return false;
    }
    auto file_size = std::filesystem::file_size(full_path);
    uint64_t file_offset = offset - file_info->offset;
    return file_size >= file_offset + piece_size;
  }

  std::vector< torrent::FileInfo > Manager::get_files() const
  {
    std::lock_guard< std::mutex > lock(mutex_);
    return files_;
  }

  uint64_t Manager::get_total_size() const
  {
    return total_size_;
  }

  std::string Manager::get_download_directory() const
  {
    return download_dir_;
  }

  void Manager::create_directories()
  {
    for (const auto &file_info : files_) {
      std::string full_path = build_full_path(file_info.getPathString());
      std::filesystem::path path_obj(full_path);

      if (path_obj.has_parent_path()) {
        std::filesystem::create_directories(path_obj.parent_path());
      }
    }
  }
  void Manager::initialize_files()
  {
    std::lock_guard< std::mutex > lock(mutex_);
    create_directories();
    for (const auto &file_info : files_) {
      process_single_file(file_info);
    }
    initialized_ = true;
    uint64_t total = 0;
    for (const auto &file_info : files_) {
      std::string full_path = build_full_path(file_info.getPathString());
      if (std::filesystem::exists(full_path)) {
        auto file_size = std::filesystem::file_size(full_path);
        total += file_size;
      }
    }
    downloaded_bytes_ = total;
    log::Logger::info("File initialization complete. Total downloaded: " + std::to_string(downloaded_bytes_)
                      + " bytes");
  }

  void Manager::process_single_file(const torrent::FileInfo &file_info)
  {
    std::string full_path = build_full_path(file_info.getPathString());
    if (file_exists_and_valid(full_path, file_info.length)) {
      log::Logger::debug("File exists: " + file_info.getPathString() + " ("
                         + std::to_string(std::filesystem::file_size(full_path)) + " bytes)");
      return;
    }
    create_or_resize_file(full_path, file_info);
  }

  bool Manager::file_exists_and_valid(const std::string &path, uint64_t expected_size)
  {
    if (!std::filesystem::exists(path)) {
      return false;
    }
    auto file_size = std::filesystem::file_size(path);
    if (file_size >= expected_size) {
      return true;
    }
    log::Logger::info("Resizing file: " + path + " from " + std::to_string(file_size) + " to "
                      + std::to_string(expected_size));
    return false;
  }

  void Manager::create_or_resize_file(const std::string &path, const torrent::FileInfo &file_info)
  {
    std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out | std::ios::trunc);
    if (!file) {
      log::Logger::error("Failed to create file: " + path);
      return;
    }
    if (file_info.length > 0) {
      resize_file_to_size(file, path, file_info.length);
    } else {
      log::Logger::info("Created empty file: " + file_info.getPathString());
    }
    file.close();
  }

  void Manager::resize_file_to_size(std::fstream &file, const std::string &path, uint64_t size)
  {
    file.seekp(size - 1, std::ios::beg);
    if (!file) {
      log::Logger::error("Failed to resize file: " + path);
      return;
    }
    char zero = 0;
    file.write(&zero, 1);
    file.flush();
    log::Logger::info("Created file: " + path + " (" + std::to_string(size) + " bytes)");
  }

  std::fstream &Manager::get_file_stream(const std::string &file_path)
  {
    auto it = open_files_.find(file_path);
    if (it != open_files_.end()) {
      return it->second;
    }
    std::fstream file(file_path, std::ios::binary | std::ios::in | std::ios::out);
    if (!file) {
      throw std::runtime_error("Failed to open file: " + file_path);
    }
    auto result = open_files_.emplace(file_path, std::move(file));
    return result.first->second;
  }

  void Manager::close_all_files()
  {
    std::lock_guard< std::mutex > lock(mutex_);
    for (auto &[path, file] : open_files_) {
      if (file.is_open()) {
        file.flush();
        file.close();
      }
    }
    open_files_.clear();
    log::Logger::debug("Closed all open files");
  }

  std::string Manager::build_full_path(const std::string &relative_path) const
  {
    std::filesystem::path result = std::filesystem::path(download_dir_) / relative_path;
    return result.string();
  }

  const torrent::FileInfo *Manager::find_file_by_offset(uint64_t offset) const
  {
    for (const auto &file_info : files_) {
      if (offset >= file_info.offset && offset < file_info.offset + static_cast< uint64_t >(file_info.length)) {
        return &file_info; // std::optional было лучше сделать, но лень
      }
    }
    return nullptr;
  }
}
