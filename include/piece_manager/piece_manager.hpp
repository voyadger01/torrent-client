#ifndef PIECE_MANAGER_HPP
#define PIECE_MANAGER_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "piece_manager/block_info.hpp"
#include "piece_manager/piece_info.hpp"

namespace torrent_client::piece
{

  class Manager
  {
  public:
    template< class HashContainer >
    Manager(const HashContainer &piece_hashes, int piece_length, int total_size, int block_size = DEFAULT_PIECE_SIZE);

    BlockInfo get_next_block();
    void receive_block(int piece_index, int offset, const std::vector< uint8_t > &data);
    std::vector< uint8_t > get_piece_data(int piece_index) const;

    bool verify_piece(int piece_index) const;
    void mark_piece_complete(int piece_index);
    void mark_piece_corrupted(int piece_index);

    void update_peer_bitfield(int peer_id, const std::vector< bool > &bitfield);
    void update_peer_have(int peer_id, int piece_index);
    void remove_peer(int peer_id);

    bool is_piece_complete(int piece_index) const;
    std::vector< int > get_completed_pieces() const;
    std::vector< bool > get_bitfield() const;
    int total_pieces() const;
    int completed_pieces() const;
    size_t completed_bytes() const;
    double progress() const;
    bool is_complete() const;

    void save_state(const std::string &filename) const;
    void load_state(const std::string &filename);

    void set_on_piece_completed(std::function< void(int piece_index) > callback);
    void set_on_piece_corrupted(std::function< void(int piece_index) > callback);
    void set_on_complete(std::function< void() > callback);
    void set_on_progress(std::function< void(double progress) > callback);

    enum class SelectionStrategy { SEQUENTIAL, RANDOM, RAREST_FIRST };
    void set_selection_strategy(SelectionStrategy strategy);

  private:
    static constexpr int DEFAULT_PIECE_SIZE = 16384;

    std::vector< std::string > piece_hashes_;
    int piece_length_;
    int total_size_;
    int block_size_;
    int total_pieces_;

    std::vector< PieceInfo > pieces_;

    std::function< void(int) > on_piece_completed_;
    std::function< void(int) > on_piece_corrupted_;
    std::function< void() > on_complete_;
    std::function< void(double) > on_progress_;

    SelectionStrategy strategy_;
    bool complete_;
    mutable std::mutex mutex_;
    struct PeerInfo
    {
      std::vector< bool > bitfield;
      bool active;
    };
    std::map< int, PeerInfo > peers_;
    size_t total_bytes_downloaded_ = 0;

    void initialize_pieces();
    void initialize_blocks(int piece_index);

    int select_new_piece() const;
    int select_sequential() const;
    int select_random() const;
    int select_rarest_first() const;
    BlockInfo select_next_block_in_piece(int piece_index);
    bool is_piece_downloadable(int piece_index) const;
    std::map< int, int > count_piece_rarity() const;
  };

  template< class HashContainer >
  Manager::Manager(const HashContainer &piece_hashes, int piece_length, int total_size, int block_size)
  {

    piece_length_ = piece_length;
    total_size_ = total_size;
    block_size_ = block_size;
    total_bytes_downloaded_ = 0;
    complete_ = false;

    piece_hashes_.clear();
    piece_hashes_.reserve(piece_hashes.size());

    for (const auto &hash : piece_hashes) {
      std::string hash_str;
      hash_str.resize(20);
      if constexpr (std::is_same_v< std::decay_t< decltype(hash) >, std::array< unsigned char, 20 > >) {
        std::memcpy(hash_str.data(), hash.data(), 20);
      } else {
        size_t copy_size = std::min< size_t >(20, hash.size());
        std::memcpy(hash_str.data(), hash.data(), copy_size);
        if (copy_size < 20) {
          std::memset(hash_str.data() + copy_size, 0, 20 - copy_size);
        }
      }

      piece_hashes_.push_back(hash_str);
    }

    total_pieces_ = static_cast< int >(piece_hashes_.size());

    initialize_pieces();
  }
}
#endif
