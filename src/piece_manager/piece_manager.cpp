#include "piece_manager/piece_manager.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <mutex>
#include <random>
#include <string>
#include <vector>
#include <openssl/sha.h>
#include "log/logger.hpp"
#include "piece_manager/block_info.hpp"
#include "piece_manager/piece_info.hpp"

namespace torrent_client::piece
{
  BlockInfo Manager::get_next_block()
  {
    if (complete_ || peers_.empty()) {
      return BlockInfo(-1, 0, 0, false, false, {});
    }
    int piece_index = select_new_piece();
    if (piece_index < 0) {
      return BlockInfo(-1, 0, 0, false, false, {});
    }
    BlockInfo block = select_next_block_in_piece(piece_index);
    if (block.piece_index < 0) {
      return BlockInfo(-1, 0, 0, false, false, {});
    }
    PieceInfo &piece = pieces_[piece_index];
    for (auto &b : piece.blocks) {
      if (b.offset == block.offset && b.length == block.length) {
        b.requested = true;
        break;
      }
    }
    return block;
  }

  void Manager::receive_block(int piece_index, int offset, const std::vector< uint8_t > &data)
  {
    bool piece_completed = false;

    {
      std::lock_guard< std::mutex > lock(mutex_);

      if (piece_index < 0 || piece_index >= total_pieces_) {
        log::Logger::error("Invalid piece index: " + std::to_string(piece_index));
        return;
      }

      PieceInfo &piece = pieces_[piece_index];

      auto it = std::find_if(piece.blocks.begin(), piece.blocks.end(), [offset](const BlockInfo &block) {
        return block.offset == offset;
      });

      if (it == piece.blocks.end()) {
        log::Logger::error("Block not found: piece " + std::to_string(piece_index) + " offset "
                           + std::to_string(offset));
        return;
      }

      if (it->received) {
        log::Logger::error("Block already received: piece " + std::to_string(piece_index) + " offset "
                           + std::to_string(offset));
        return;
      }

      it->data = data;
      it->received = true;
      piece.received_blocks++;
      total_bytes_downloaded_ += data.size();

      if (piece.received_blocks == piece.total_blocks) {
        piece.state = PieceInfo::State::Complete;
        piece_completed = true;
      }
    }

    if (piece_completed) {
      if (verify_piece(piece_index)) {
        mark_piece_complete(piece_index);
      } else {
        mark_piece_corrupted(piece_index);
      }
    }
  }

  std::vector< uint8_t > Manager::get_piece_data(int piece_index) const
  {
    std::lock_guard< std::mutex > lock(mutex_);

    if (piece_index < 0 || piece_index >= total_pieces_) {
      return {};
    }

    const auto &piece = pieces_[piece_index];
    std::vector< uint8_t > data;
    data.reserve(piece_length_);

    auto sorted_blocks = piece.blocks;
    std::sort(sorted_blocks.begin(), sorted_blocks.end(), [](const BlockInfo &a, const BlockInfo &b) {
      return a.offset < b.offset;
    });

    for (const auto &block : sorted_blocks) {
      data.insert(data.end(), block.data.begin(), block.data.end());
    }
    return data;
  }

  bool Manager::verify_piece(int piece_index) const
  {
    std::lock_guard< std::mutex > lock(mutex_);

    if (piece_index < 0 || piece_index >= total_pieces_) {
      return false;
    }
    const auto &piece = pieces_[piece_index];
    if (piece.state != PieceInfo::State::Complete) {
      return false;
    }

    std::vector< uint8_t > piece_data;
    size_t total_size = 0;
    for (const auto &block : piece.blocks) {
      total_size += block.data.size();
    }
    piece_data.reserve(total_size);
    for (const auto &block : piece.blocks) {
      piece_data.insert(piece_data.end(), block.data.begin(), block.data.end());
    }
    std::vector< uint8_t > hash(SHA_DIGEST_LENGTH);
    SHA1(piece_data.data(), piece_data.size(), hash.data());

    const std::string &expected_hash = piece_hashes_[piece_index];
    if (expected_hash.size() != SHA_DIGEST_LENGTH) {
      log::Logger::error("Invalid hash length for piece " + std::to_string(piece_index));
      return false;
    }
    bool is_valid = memcmp(expected_hash.data(), hash.data(), SHA_DIGEST_LENGTH) == 0;
    if (is_valid) {
      log::Logger::info("Piece " + std::to_string(piece_index) + " verified");
    } else {
      log::Logger::error("Piece " + std::to_string(piece_index) + " NOT verified");
    }
    return is_valid;
  }

  void Manager::mark_piece_complete(int piece_index)
  {
    bool call_piece_completed = false;
    bool call_on_complete = false;
    double prog = 0.0;

    {
      std::lock_guard< std::mutex > lock(mutex_);
      if (piece_index < 0 || piece_index >= total_pieces_) {
        return;
      }
      auto &piece = pieces_[piece_index];
      piece.state = PieceInfo::State::Complete;
      log::Logger::info("Piece " + std::to_string(piece_index) + " marked as complete");

      call_piece_completed = true;

      int completed = 0;
      for (const auto &p : pieces_) {
        if (p.state == PieceInfo::State::Complete) {
          completed++;
        }
      }
      prog = (static_cast< double >(completed) / total_pieces_) * 100.0;

      if (completed == total_pieces_) {
        complete_ = true;
        call_on_complete = true;
        log::Logger::info("All pieces were downloaded");
      }
    }

    if (call_piece_completed && on_piece_completed_) {
      on_piece_completed_(piece_index);
    }
    if (on_progress_) {
      on_progress_(prog);
    }
    if (call_on_complete && on_complete_) {
      on_complete_();
    }
  }

  void Manager::mark_piece_corrupted(int piece_index)
  {
    bool call_corrupted = false;
    {
      std::lock_guard< std::mutex > lock(mutex_);
      if (piece_index < 0 || piece_index >= total_pieces_) {
        return;
      }
      auto &piece = pieces_[piece_index];
      if (piece.state == PieceInfo::State::Corrupted) {
        return;
      }
      piece.state = PieceInfo::State::Corrupted;
      piece.received_blocks = 0;
      for (auto &block : piece.blocks) {
        block.requested = false;
        block.received = false;
        block.data.clear();
      }
      log::Logger::warn("Piece " + std::to_string(piece_index) + " marked as corrupted, will be redownloaded...");
      call_corrupted = true;
    }
    if (call_corrupted && on_piece_corrupted_) {
      on_piece_corrupted_(piece_index);
    }
  }

  void Manager::update_peer_bitfield(int peer_id, const std::vector< bool > &bitfield)
  {
    std::lock_guard< std::mutex > lock(mutex_);

    auto &peer = peers_[peer_id];
    peer.bitfield = bitfield;
    peer.active = true;
  }

  void Manager::update_peer_have(int peer_id, int piece_index)
  {
    std::lock_guard< std::mutex > lock(mutex_);

    auto &peer = peers_[peer_id];
    if (piece_index >= static_cast< int >(peer.bitfield.size())) {
      peer.bitfield.resize(piece_index + 1, false);
    }
    peer.bitfield[piece_index] = true;
    peer.active = true;
  }

  void Manager::remove_peer(int peer_id)
  {
    std::lock_guard< std::mutex > lock(mutex_);

    auto it = peers_.find(peer_id);
    if (it != peers_.end()) {
      it->second.active = false;
    }
  }

  bool Manager::is_piece_complete(int piece_index) const
  {
    std::lock_guard< std::mutex > lock(mutex_);
    if (piece_index < 0 || piece_index >= total_pieces_) {
      return false;
    }
    return pieces_[piece_index].state == PieceInfo::State::Complete;
  }

  std::vector< int > Manager::get_completed_pieces() const
  {
    std::lock_guard< std::mutex > lock(mutex_);

    std::vector< int > completed;
    for (int i = 0; i < total_pieces_; ++i) {
      if (pieces_[i].state == PieceInfo::State::Complete) {
        completed.push_back(i);
      }
    }
    return completed;
  }

  std::vector< bool > Manager::get_bitfield() const
  {
    std::lock_guard< std::mutex > lock(mutex_);

    std::vector< bool > bitfield(total_pieces_, false);
    for (int i = 0; i < total_pieces_; ++i) {
      if (pieces_[i].state == PieceInfo::State::Complete) {
        bitfield[i] = true;
      }
    }
    return bitfield;
  }

  int Manager::total_pieces() const
  {
    return total_pieces_;
  }

  int Manager::completed_pieces() const
  {
    std::lock_guard< std::mutex > lock(mutex_);

    int count = 0;
    for (const auto &piece : pieces_) {
      if (piece.state == PieceInfo::State::Complete) {
        count++;
      }
    }
    return count;
  }

  size_t Manager::completed_bytes() const
  {
    std::lock_guard< std::mutex > lock(mutex_);

    size_t bytes = 0;
    for (int i = 0; i < static_cast< int >(pieces_.size()); ++i) {
      const auto &piece = pieces_[i];
      if (piece.state == PieceInfo::State::Complete) {
        int piece_size = piece_length_;
        if (i == total_pieces_ - 1) {
          piece_size = total_size_ - (total_pieces_ - 1) * piece_length_;
        }
        bytes += piece_size;
      }
    }
    return bytes;
  }

  double Manager::progress() const
  {
    std::lock_guard< std::mutex > lock(mutex_);

    if (total_pieces_ == 0) {
      return 0.0;
    }

    int completed = 0;
    for (const auto &piece : pieces_) {
      if (piece.state == PieceInfo::State::Complete) {
        completed++;
      }
    }

    return (static_cast< double >(completed) / total_pieces_) * 100.0;
  }

  bool Manager::is_complete() const
  {
    std::lock_guard< std::mutex > lock(mutex_);
    return complete_;
  }

  void Manager::save_state(const std::string &filename) const
  {
    std::lock_guard< std::mutex > lock(mutex_);
    std::ofstream file(filename, std::ios::binary);
    if (!file) {
      log::Logger::error("Failed to save state to " + filename);
      return;
    }
    int32_t num_pieces = total_pieces_;
    file.write(reinterpret_cast< const char * >(&num_pieces), sizeof(num_pieces));
    for (const auto &piece : pieces_) {
      uint8_t state = static_cast< uint8_t >(piece.state);
      file.write(reinterpret_cast< const char * >(&state), sizeof(state));
      int32_t received_blocks = piece.received_blocks;
      file.write(reinterpret_cast< const char * >(&received_blocks), sizeof(received_blocks));
    }
    int64_t downloaded_bytes = total_bytes_downloaded_;
    file.write(reinterpret_cast< const char * >(&downloaded_bytes), sizeof(downloaded_bytes));
    log::Logger::info("State saved to " + filename);
  }

  void Manager::load_state(const std::string &filename)
  {
    std::lock_guard< std::mutex > lock(mutex_);
    std::ifstream file(filename, std::ios::binary);
    if (!file) {
      log::Logger::error("No state file found");
      return;
    }
    int32_t num_pieces = 0;
    file.read(reinterpret_cast< char * >(&num_pieces), sizeof(num_pieces));
    if (num_pieces != total_pieces_) {
      log::Logger::error("State file has different number of pieces");
      return;
    }
    for (int i = 0; i < total_pieces_; ++i) {
      uint8_t state_byte = 0;
      file.read(reinterpret_cast< char * >(&state_byte), sizeof(state_byte));
      pieces_[i].state = static_cast< PieceInfo::State >(state_byte);
      int32_t received_blocks = 0;
      file.read(reinterpret_cast< char * >(&received_blocks), sizeof(received_blocks));
      pieces_[i].received_blocks = received_blocks;
      initialize_blocks(i);
    }
    int64_t downloaded_bytes = 0;
    file.read(reinterpret_cast< char * >(&downloaded_bytes), sizeof(downloaded_bytes));
    total_bytes_downloaded_ = downloaded_bytes;
    log::Logger::info("State loaded from " + filename);
  }

  void Manager::set_on_piece_completed(std::function< void(int) > callback)
  {
    on_piece_completed_ = std::move(callback);
  }

  void Manager::set_on_piece_corrupted(std::function< void(int) > callback)
  {
    on_piece_corrupted_ = std::move(callback);
  }

  void Manager::set_on_complete(std::function< void() > callback)
  {
    on_complete_ = std::move(callback);
  }

  void Manager::set_on_progress(std::function< void(double) > callback)
  {
    on_progress_ = std::move(callback);
  }

  void Manager::set_selection_strategy(SelectionStrategy strategy)
  {
    std::lock_guard< std::mutex > lock(mutex_);
    strategy_ = strategy;
  }

  void Manager::initialize_pieces()
  {
    pieces_.resize(total_pieces_);
    for (int i = 0; i < total_pieces_; i++) {
      pieces_[i].state = PieceInfo::State::Missing;
      pieces_[i].received_blocks = 0;
      pieces_[i].total_blocks = 0;

      initialize_blocks(i);
    }
  }

  void Manager::initialize_blocks(int piece_index)
  {
    if (piece_index < 0 || piece_index >= total_pieces_) {
      return;
    }
    PieceInfo &piece = pieces_[piece_index];
    piece.blocks.clear();

    int piece_size = piece_length_;
    if (piece_index == total_pieces_ - 1) {
      piece_size = total_size_ - (total_pieces_ - 1) * piece_length_;
    }

    if (piece_size <= 0) {
      log::Logger::error("Invalid piece size for piece " + std::to_string(piece_index));
      return;
    }
    int total_blocks = 0;
    for (int offset = 0; offset < piece_size; offset += block_size_) {
      int block_len = std::min(block_size_, piece_size - offset);

      BlockInfo block;
      block.piece_index = piece_index;
      block.offset = offset;
      block.length = block_len;
      block.requested = false;
      block.received = false;
      if (piece.state != PieceInfo::State::Complete && piece.state != PieceInfo::State::Corrupted) {
        block.data.clear();
      }
      piece.blocks.push_back(block);
      total_blocks++;
    }
    piece.total_blocks = total_blocks;
  }

  int Manager::select_new_piece() const
  {
    switch (strategy_) {
    case SelectionStrategy::RAREST_FIRST:
      return select_rarest_first();
    case SelectionStrategy::SEQUENTIAL:
      return select_sequential();
    case SelectionStrategy::RANDOM:
      return select_random();
    default:
      return select_sequential();
    }
  }

  int Manager::select_sequential() const
  {
    for (int i = 0; i < total_pieces_; ++i) {
      if (is_piece_downloadable(i)) {
        return i;
      }
    }
    return -1;
  }

  int Manager::select_random() const
  {
    std::vector< int > available;
    for (int i = 0; i < total_pieces_; ++i) {
      if (is_piece_downloadable(i)) {
        available.push_back(i);
      }
    }
    if (available.empty()) {
      return -1;
    }
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, available.size() - 1);
    return available[dis(gen)];
  }

  int Manager::select_rarest_first() const
  {
    std::map< int, int > rarity = count_piece_rarity();
    int best_piece = -1;
    int best_rarity = INT_MAX;

    for (int i = 0; i < total_pieces_; ++i) {
      if (!is_piece_downloadable(i)) {
        continue;
      }
      if (rarity.find(i) == rarity.end() || rarity[i] == 0) {
        continue;
      }
      if (rarity[i] < best_rarity) {
        best_rarity = rarity[i];
        best_piece = i;
      }
    }

    return best_piece;
  }

  BlockInfo Manager::select_next_block_in_piece(int piece_index)
  {
    if (piece_index < 0 || piece_index >= total_pieces_) {
      return BlockInfo{-1, 0, 0, false, false, {}};
    }
    const auto &piece = pieces_[piece_index];
    for (const auto &block : piece.blocks) {
      if (!block.requested && !block.received) {
        return block;
      }
    }
    return BlockInfo{-1, 0, 0, false, false, {}};
  }

  bool Manager::is_piece_downloadable(int piece_index) const
  {
    if (piece_index < 0 || piece_index >= total_pieces_) {
      return false;
    }
    const auto &piece = pieces_[piece_index];
    if (piece.state == PieceInfo::State::Complete) {
      return false;
    }
    if (piece.state == PieceInfo::State::Downloading) {
      return false;
    }
    if (piece.state == PieceInfo::State::Corrupted) {
      return true;
    }

    for (const auto &[peer_id, peer] : peers_) {
      if (!peer.active) {
        continue;
      }
      if (piece_index < static_cast< int >(peer.bitfield.size()) && peer.bitfield[piece_index]) {
        return true;
      }
    }
    return false;
  }

  std::map< int, int > Manager::count_piece_rarity() const
  {
    std::map< int, int > rarity;
    for (const auto &[peer_id, peer] : peers_) {
      if (!peer.active) {
        continue;
      }
      for (size_t i = 0; i < peer.bitfield.size(); ++i) {
        if (peer.bitfield[i]) {
          rarity[i]++;
        }
      }
    }
    return rarity;
  }
}
