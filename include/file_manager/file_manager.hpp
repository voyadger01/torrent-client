#ifndef FILE_MANAGER_HPP
#define FILE_MANAGER_HPP

#include <mutex>
#include <string>
#include "torrent/torrent_file.hpp"

namespace torrent_client::file
{
  class Manager
  {
  public:
    Manager(const torrent::File &torrent, const std::string &download_dir = ".");
    ~Manager();
    bool write_piece(int piece_index, int64_t piece_length, const std::vector< uint8_t > &data);
    bool write_data(uint64_t offset, const std::vector< uint8_t > &data);
    std::vector< uint8_t > read_data(uint64_t offset, size_t length);
    bool exists() const;
    uint64_t get_downloaded_size() const;
    bool is_piece_written(int piece_index, int piece_length) const;
    std::vector< torrent::FileInfo > get_files() const;
    uint64_t get_total_size() const;
    std::string get_download_directory() const;

  private:
    void create_directories();
    void initialize_files();
    void process_single_file(const torrent::FileInfo &file_info);
    bool file_exists_and_valid(const std::string &path, uint64_t expected_size);
    void create_or_resize_file(const std::string &path, const torrent::FileInfo &file_info);
    void resize_file_to_size(std::fstream &file, const std::string &path, uint64_t size);
    std::fstream &get_file_stream(const std::string &file_path);
    void close_all_files();
    std::string build_full_path(const std::string &) const;
    const torrent::FileInfo *find_file_by_offset(uint64_t offset) const;

    std::vector< torrent::FileInfo > files_;
    std::string download_dir_;
    uint64_t total_size_;
    mutable std::mutex mutex_;
    mutable std::map< std::string, std::fstream > open_files_;
    bool initialized_;
    uint64_t downloaded_bytes_;
  };

}
#endif
