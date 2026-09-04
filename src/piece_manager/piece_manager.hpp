#ifndef PIECE_MANAGER_HPP
#define PIECE_MANAGER_HPP

#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "piece_manager/block_info.hpp"
#include "piece_manager/piece_info.hpp"


class PieceManager
{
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

  bool complete_;
  std::mutex mutex_;
  struct PeerInfo {
    std::vector< bool > bitfield;
    bool active;
  };
  std::map< int, PeerInfo > peers_;

  void initialize_pieces();
  void initialize_blocks(int piece_index, int piece_size);

  int select_new_piece();
  BlockInfo select_next_block_in_piece(int piece_index);
public:
  PieceManager(const std::vector< std::string > &piece_hashes, int piece_length, int total_size,
               int block_size = DEFAULT_PIECE_SIZE);

  BlockInfo get_next_block();
  bool verify_piece(int piece_index) const;
  void update_peer_bitfield(int peer_id, const std::vector< bool > &bitfield);

  void set_on_piece_completed(std::function< void(int piece_index) > callback);
  void set_on_piece_corrupted(std::function< void(int piece_index) > callback);
  void set_on_complete(std::function< void() > callback);
  void set_on_progress(std::function< void(double progress) > callback);
};

#endif
