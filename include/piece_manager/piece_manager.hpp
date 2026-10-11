#ifndef PIECE_MANAGER_HPP
#define PIECE_MANAGER_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>
#include "piece_manager/block_info.hpp"
#include "piece_manager/piece_info.hpp"

namespace torrent_client::piece
{

  class Manager
  {
  public:
    template< class HashContainer >
    Manager(const HashContainer &piece_hashes, int64_t piece_length, int64_t total_size,
            int block_size = DEFAULT_PIECE_SIZE);

    BlockInfo get_next_block();
    BlockInfo get_next_block(const std::vector< bool > &peer_bitfield);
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
    std::vector< int > get_saved_completed_pieces() const;
    bool restore_piece_data(int piece_index, const std::vector< uint8_t > &data);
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
    int64_t piece_length_;
    int64_t total_size_;
    int block_size_;
    int total_pieces_;

    std::vector< PieceInfo > pieces_;
    std::vector< bool > resume_candidates_;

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
    BlockInfo reserve_next_block(int piece_index);
    bool is_piece_downloadable_for_peer(int piece_index, const std::vector< bool > &bitfield) const;
    std::map< int, int > count_piece_rarity() const;
  };

  template< class HashContainer >
  Manager::Manager(const HashContainer &piece_hashes, int64_t piece_length, int64_t total_size, int block_size)
  {

    if (piece_length <= 0 || piece_length > std::numeric_limits< int >::max() || total_size < 0 || block_size <= 0) {
      throw std::invalid_argument(
          "Piece length must fit a positive int, block size must be positive, and total size cannot be negative");
    }
    piece_length_ = piece_length;
    total_size_ = total_size;
    block_size_ = block_size;
    total_bytes_downloaded_ = 0;
    complete_ = false;
    strategy_ = SelectionStrategy::SEQUENTIAL;

    piece_hashes_.clear();
    piece_hashes_.reserve(piece_hashes.size());

    for (const auto &hash : piece_hashes) {
      std::string hash_str;
      hash_str.resize(20);
      if constexpr (std::is_same_v< std::decay_t< decltype(hash) >, std::array< unsigned char, 20 > >) {
        std::memcpy(hash_str.data(), hash.data(), 20);
      } else {
        if (hash.size() != 20) {
          throw std::invalid_argument("Each piece hash must contain exactly 20 bytes");
        }
        std::memcpy(hash_str.data(), hash.data(), 20);
      }

      piece_hashes_.push_back(std::move(hash_str));
    }

    const uint64_t expected_pieces =
        static_cast< uint64_t >(total_size_) / piece_length_ + (total_size_ % piece_length_ == 0 ? 0 : 1);
    if (expected_pieces != piece_hashes_.size()) {
      throw std::invalid_argument("Piece hash count does not match total size and piece length");
    }
    if (piece_hashes_.size() > static_cast< size_t >(std::numeric_limits< int >::max())) {
      throw std::invalid_argument("Too many pieces");
    }
    total_pieces_ = static_cast< int >(piece_hashes_.size());

    initialize_pieces();
    complete_ = total_pieces_ == 0;
  }
}
#endif
