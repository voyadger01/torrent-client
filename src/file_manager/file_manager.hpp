#ifndef FILE_MANAGER_HPP
#define FILE_MANAGER_HPP

#include <mutex>
#include "torrent/torrent_file.hpp"
class FileManager
{
public:
  FileManager(const TorrentFile &torrent, const std::string &download_dir = ".");
  ~FileManager();
  void write_piece(int piece_index, int piece_length, const std::vector< uint8_t > &data);
  void write_data(uint64_t offset, const std::vector< uint8_t > &data);
  bool exists() const;
  uint64_t get_downloaded_size() const;
  bool is_piece_written(int piece_index, int piece_length) const;
  std::vector< TorrentFileInfo > get_files() const;
  uint64_t get_total_size() const;
  std::string get_download_directory() const;

private:
  void create_directories();
  void initialize_files();
  std::fstream &get_file_stream(const std::string &file_path);
  void close_all_files();

  std::vector< TorrentFileInfo > files_;
  std::string download_dir_;
  uint64_t total_size_;
  mutable std::mutex mutex_;
  mutable std::map< std::string, std::fstream > open_files_;
  bool initialized_;
  uint64_t downloaded_bytes_;
};

#endif
