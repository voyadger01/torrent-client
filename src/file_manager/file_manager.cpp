#include "file_manager/file_manager.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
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

  bool Manager::write_piece(int piece_index, int64_t piece_length, const std::vector< uint8_t > &data)
  {
    if (piece_index < 0 || piece_length <= 0 || data.empty()) {
      log::Logger::warn("Invalid or empty data for piece " + std::to_string(piece_index));
      return false;
    }
    const uint64_t piece_length_unsigned = static_cast< uint64_t >(piece_length);
    if (static_cast< uint64_t >(piece_index) > std::numeric_limits< uint64_t >::max() / piece_length_unsigned) {
      log::Logger::error("Piece offset overflows uint64_t");
      return false;
    }
    const uint64_t offset = static_cast< uint64_t >(piece_index) * piece_length_unsigned;
    return write_data(offset, data);
  }

  bool Manager::write_data(uint64_t offset, const std::vector< uint8_t > &data)
  {
    if (data.empty()) {
      return true;
    }
    std::lock_guard< std::mutex > lock(mutex_);
    if (offset > total_size_ || data.size() > total_size_ - offset) {
      log::Logger::error("Write data out of bounds: offset=" + std::to_string(offset)
                         + ", size=" + std::to_string(data.size()) + ", total=" + std::to_string(total_size_));
      return false;
    }

    size_t data_offset = 0;
    std::vector< std::fstream * > touched_streams;
    while (data_offset < data.size()) {
      const uint64_t absolute_offset = offset + data_offset;
      const torrent::FileInfo *file_info = find_file_by_offset(absolute_offset);
      if (!file_info) {
        log::Logger::error("No file found for offset " + std::to_string(absolute_offset));
        return false;
      }

      const uint64_t file_offset = absolute_offset - file_info->offset;
      const uint64_t bytes_in_file = static_cast< uint64_t >(file_info->length) - file_offset;
      const size_t chunk_size = static_cast< size_t >(
          std::min< uint64_t >(bytes_in_file, static_cast< uint64_t >(data.size() - data_offset)));
      if (chunk_size == 0) {
        log::Logger::error("Unable to advance while writing torrent data");
        return false;
      }

      const std::string full_path = build_full_path(file_info->getPathString());
      auto &file_stream = get_file_stream(full_path);
      file_stream.clear();
      file_stream.seekp(static_cast< std::streamoff >(file_offset), std::ios::beg);
      if (!file_stream) {
        log::Logger::error("Failed to seek in file: " + full_path);
        return false;
      }
      file_stream.write(reinterpret_cast< const char * >(data.data() + data_offset),
                        static_cast< std::streamsize >(chunk_size));
      if (!file_stream) {
        log::Logger::error("Failed to write to file: " + full_path);
        return false;
      }
      if (std::find(touched_streams.begin(), touched_streams.end(), &file_stream) == touched_streams.end()) {
        touched_streams.push_back(&file_stream);
      }
      data_offset += chunk_size;
    }

    for (auto *stream : touched_streams) {
      stream->flush();
      if (!*stream) {
        log::Logger::error("Failed to flush a downloaded file");
        return false;
      }
    }
    downloaded_bytes_ += data.size();
    log::Logger::debug("Wrote " + std::to_string(data.size()) + " bytes at offset " + std::to_string(offset));
    return true;
  }

  std::vector< uint8_t > Manager::read_data(uint64_t offset, size_t length)
  {
    std::lock_guard< std::mutex > lock(mutex_);
    if (offset > total_size_ || length > total_size_ - offset) {
      return {};
    }
    std::vector< uint8_t > result;
    result.reserve(length);
    size_t data_offset = 0;
    while (data_offset < length) {
      const uint64_t absolute_offset = offset + data_offset;
      const torrent::FileInfo *file_info = find_file_by_offset(absolute_offset);
      if (!file_info) {
        return {};
      }
      const uint64_t file_offset = absolute_offset - file_info->offset;
      const uint64_t bytes_in_file = static_cast< uint64_t >(file_info->length) - file_offset;
      const size_t chunk_size =
          static_cast< size_t >(std::min< uint64_t >(bytes_in_file, static_cast< uint64_t >(length - data_offset)));
      if (chunk_size == 0) {
        return {};
      }
      const std::string full_path = build_full_path(file_info->getPathString());
      if (!std::filesystem::exists(full_path)) {
        return {};
      }
      auto &stream = get_file_stream(full_path);
      stream.flush();
      stream.clear();
      stream.seekg(static_cast< std::streamoff >(file_offset), std::ios::beg);
      if (!stream) {
        return {};
      }
      const size_t old_size = result.size();
      result.resize(old_size + chunk_size);
      stream.read(reinterpret_cast< char * >(result.data() + old_size), static_cast< std::streamsize >(chunk_size));
      if (stream.gcount() != static_cast< std::streamsize >(chunk_size)) {
        return {};
      }
      data_offset += chunk_size;
    }
    return result;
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
    return downloaded_bytes_;
  }

  bool Manager::is_piece_written(int piece_index, int piece_length) const
  {
    if (piece_index < 0 || piece_length <= 0) {
      return false;
    }
    const uint64_t offset = static_cast< uint64_t >(piece_index) * static_cast< uint64_t >(piece_length);
    if (offset >= total_size_) {
      return false;
    }
    const uint64_t piece_size = std::min< uint64_t >(static_cast< uint64_t >(piece_length), total_size_ - offset);
    uint64_t position = offset;
    uint64_t remaining = piece_size;
    while (remaining > 0) {
      const torrent::FileInfo *file_info = find_file_by_offset(position);
      if (!file_info) {
        return false;
      }
      const std::string full_path = build_full_path(file_info->getPathString());
      if (!std::filesystem::exists(full_path)) {
        return false;
      }
      const uint64_t file_offset = position - file_info->offset;
      const uint64_t bytes_here =
          std::min< uint64_t >(remaining, static_cast< uint64_t >(file_info->length) - file_offset);
      if (std::filesystem::file_size(full_path) < file_offset + bytes_here) {
        return false;
      }
      position += bytes_here;
      remaining -= bytes_here;
    }
    return true;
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

    downloaded_bytes_ = 0;
    log::Logger::info("File initialization complete");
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
    const std::filesystem::path relative(relative_path);
    if (relative.empty() || relative.is_absolute() || relative.has_root_name() || relative.has_root_directory()
        || relative_path.find(':') != std::string::npos) {
      throw std::runtime_error("Torrent contains an absolute or empty output path");
    }
    for (const auto &component : relative) {
      if (component == ".." || component == ".") {
        throw std::runtime_error("Torrent output path attempts to escape the download directory");
      }
    }
    return (std::filesystem::path(download_dir_) / relative).lexically_normal().string();
  }

  const torrent::FileInfo *Manager::find_file_by_offset(uint64_t offset) const
  {
    const auto upper =
        std::upper_bound(files_.begin(), files_.end(), offset, [](uint64_t value, const torrent::FileInfo &file_info) {
          return value < file_info.offset;
        });

    auto candidate = upper;
    while (candidate != files_.begin()) {
      --candidate;
      if (candidate->offset > offset) {
        continue;
      }
      if (candidate->length > 0 && offset - candidate->offset < static_cast< uint64_t >(candidate->length)) {
        return &*candidate;
      }
      if (candidate->offset < offset) {
        break;
      }
    }
    return nullptr;
  }
}
