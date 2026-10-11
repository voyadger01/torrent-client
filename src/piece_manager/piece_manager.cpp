#include "piece_manager/piece_manager.hpp"
#include <algorithm>
#include <climits>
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
    std::lock_guard< std::mutex > lock(mutex_);
    if (complete_ || peers_.empty()) {
      return BlockInfo{-1, 0, 0, false, false, {}};
    }

    const int piece_index = select_new_piece();
    return reserve_next_block(piece_index);
  }

  BlockInfo Manager::get_next_block(const std::vector< bool > &peer_bitfield)
  {
    std::lock_guard< std::mutex > lock(mutex_);
    if (complete_) {
      return BlockInfo{-1, 0, 0, false, false, {}};
    }

    std::vector< int > candidates;
    candidates.reserve(total_pieces_);
    for (int i = 0; i < total_pieces_; ++i) {
      if (i < static_cast< int >(peer_bitfield.size()) && peer_bitfield[i]
          && pieces_[i].state != PieceInfo::State::Complete) {
        candidates.push_back(i);
      }
    }

    if (strategy_ == SelectionStrategy::RANDOM) {
      std::random_device rd;
      std::mt19937 gen(rd());
      std::shuffle(candidates.begin(), candidates.end(), gen);
    } else if (strategy_ == SelectionStrategy::RAREST_FIRST) {
      const auto rarity = count_piece_rarity();
      std::stable_sort(candidates.begin(), candidates.end(), [&rarity](int a, int b) {
        const auto rarity_a = rarity.find(a);
        const auto rarity_b = rarity.find(b);
        const int count_a = rarity_a == rarity.end() ? 0 : rarity_a->second;
        const int count_b = rarity_b == rarity.end() ? 0 : rarity_b->second;
        return count_a < count_b;
      });
    }

    for (const int piece_index : candidates) {
      if (is_piece_downloadable_for_peer(piece_index, peer_bitfield)) {
        auto block = reserve_next_block(piece_index);
        if (block.piece_index >= 0) {
          return block;
        }
      }
    }
    return BlockInfo{-1, 0, 0, false, false, {}};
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
        log::Logger::warn("Ignoring duplicate block: piece " + std::to_string(piece_index) + " offset "
                          + std::to_string(offset));
        return;
      }
      if (!it->requested) {
        log::Logger::warn("Ignoring unrequested block: piece " + std::to_string(piece_index) + " offset "
                          + std::to_string(offset));
        return;
      }
      if (data.size() != static_cast< size_t >(it->length)) {
        it->requested = false;
        log::Logger::warn("Ignoring block with unexpected length for piece " + std::to_string(piece_index));
        return;
      }

      it->data = data;
      it->received = true;
      it->requested = false;
      piece.received_blocks++;
      total_bytes_downloaded_ += data.size();

      if (piece.received_blocks == piece.total_blocks) {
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
    if (piece.total_blocks == 0 || piece.received_blocks != piece.total_blocks) {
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

    {
      std::lock_guard< std::mutex > lock(mutex_);
      if (piece_index < 0 || piece_index >= total_pieces_) {
        return;
      }
      auto &piece = pieces_[piece_index];
      if (piece.state == PieceInfo::State::Complete) {
        return;
      }
      piece.state = PieceInfo::State::Complete;
      log::Logger::info("Piece " + std::to_string(piece_index) + " marked as complete");

      call_piece_completed = true;

      int completed = 0;
      for (const auto &p : pieces_) {
        if (p.state == PieceInfo::State::Complete) {
          completed++;
        }
      }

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
      on_progress_(progress());
    }
    if (call_on_complete && is_complete() && on_complete_) {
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
      complete_ = false;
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
    peer.bitfield.assign(static_cast< size_t >(total_pieces_), false);
    std::copy_n(bitfield.begin(), std::min(bitfield.size(), peer.bitfield.size()), peer.bitfield.begin());
    peer.active = true;
  }

  void Manager::update_peer_have(int peer_id, int piece_index)
  {
    std::lock_guard< std::mutex > lock(mutex_);

    if (piece_index < 0 || piece_index >= total_pieces_) {
      return;
    }
    auto &peer = peers_[peer_id];
    if (peer.bitfield.size() != static_cast< size_t >(total_pieces_)) {
      peer.bitfield.resize(static_cast< size_t >(total_pieces_), false);
    }
    peer.bitfield[static_cast< size_t >(piece_index)] = true;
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

  std::vector< int > Manager::get_saved_completed_pieces() const
  {
    std::lock_guard< std::mutex > lock(mutex_);
    std::vector< int > candidates;
    for (int i = 0; i < static_cast< int >(resume_candidates_.size()); ++i) {
      if (resume_candidates_[static_cast< size_t >(i)]) {
        candidates.push_back(i);
      }
    }
    return candidates;
  }

  bool Manager::restore_piece_data(int piece_index, const std::vector< uint8_t > &data)
  {
    {
      std::lock_guard< std::mutex > lock(mutex_);
      if (piece_index < 0 || piece_index >= total_pieces_) {
        return false;
      }
      PieceInfo &piece = pieces_[static_cast< size_t >(piece_index)];
      size_t expected_size = 0;
      for (const auto &block : piece.blocks) {
        expected_size += static_cast< size_t >(block.length);
      }
      if (data.size() != expected_size || expected_size == 0) {
        piece.state = PieceInfo::State::Missing;
        piece.received_blocks = 0;
        for (auto &block : piece.blocks) {
          block.requested = false;
          block.received = false;
          block.data.clear();
        }
        resume_candidates_[static_cast< size_t >(piece_index)] = false;
        return false;
      }

      size_t offset = 0;
      for (auto &block : piece.blocks) {
        const size_t block_size = static_cast< size_t >(block.length);
        block.data.assign(data.begin() + static_cast< std::ptrdiff_t >(offset),
                          data.begin() + static_cast< std::ptrdiff_t >(offset + block_size));
        block.requested = false;
        block.received = true;
        offset += block_size;
      }
      piece.received_blocks = piece.total_blocks;
      piece.state = PieceInfo::State::Downloading;
      resume_candidates_[static_cast< size_t >(piece_index)] = false;
    }

    if (verify_piece(piece_index)) {
      mark_piece_complete(piece_index);
      return true;
    }
    mark_piece_corrupted(piece_index);
    return false;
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
        int64_t piece_size = piece_length_;
        if (i == total_pieces_ - 1) {
          piece_size = total_size_ - static_cast< int64_t >(total_pieces_ - 1) * piece_length_;
        }
        bytes += static_cast< size_t >(piece_size);
      }
    }
    return bytes;
  }

  double Manager::progress() const
  {
    std::lock_guard< std::mutex > lock(mutex_);

    if (total_pieces_ == 0) {
      return complete_ ? 100.0 : 0.0;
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
    std::ifstream file(filename, std::ios::binary);
    if (!file) {
      log::Logger::info("No state file found");
      return;
    }

    int32_t num_pieces = 0;
    file.read(reinterpret_cast< char * >(&num_pieces), sizeof(num_pieces));
    if (!file || num_pieces != total_pieces_) {
      log::Logger::warn("Ignoring invalid state file (piece count mismatch or truncated header)");
      return;
    }

    std::vector< uint8_t > saved_states(static_cast< size_t >(total_pieces_), 0);
    std::vector< int32_t > saved_received(static_cast< size_t >(total_pieces_), 0);
    for (int i = 0; i < total_pieces_; ++i) {
      file.read(reinterpret_cast< char * >(&saved_states[static_cast< size_t >(i)]), sizeof(uint8_t));
      file.read(reinterpret_cast< char * >(&saved_received[static_cast< size_t >(i)]), sizeof(int32_t));
      if (!file) {
        log::Logger::warn("Ignoring truncated state file");
        return;
      }
      if (saved_states[static_cast< size_t >(i)] > static_cast< uint8_t >(PieceInfo::State::Corrupted)
          || saved_received[static_cast< size_t >(i)] < 0) {
        log::Logger::warn("Ignoring invalid state file contents");
        return;
      }
    }
    int64_t saved_downloaded_bytes = 0;
    file.read(reinterpret_cast< char * >(&saved_downloaded_bytes), sizeof(saved_downloaded_bytes));
    if (!file || saved_downloaded_bytes < 0) {
      log::Logger::warn("Ignoring truncated or invalid state file footer");
      return;
    }

    std::lock_guard< std::mutex > lock(mutex_);
    complete_ = total_pieces_ == 0;
    total_bytes_downloaded_ = 0;
    resume_candidates_.assign(static_cast< size_t >(total_pieces_), false);
    for (int i = 0; i < total_pieces_; ++i) {
      const size_t index = static_cast< size_t >(i);

      resume_candidates_[index] = saved_states[index] == static_cast< uint8_t >(PieceInfo::State::Complete);
      pieces_[index].state = PieceInfo::State::Missing;
      pieces_[index].received_blocks = 0;
      initialize_blocks(i);
    }
    log::Logger::info("State loaded; verifying completed pieces against downloaded files");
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
    pieces_.resize(static_cast< size_t >(total_pieces_));
    resume_candidates_.assign(static_cast< size_t >(total_pieces_), false);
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

    int64_t piece_size_64 = piece_length_;
    if (piece_index == total_pieces_ - 1) {
      piece_size_64 = total_size_ - static_cast< int64_t >(total_pieces_ - 1) * piece_length_;
    }
    const int piece_size = static_cast< int >(piece_size_64);

    if (piece_size <= 0) {
      log::Logger::error("Invalid piece size for piece " + std::to_string(piece_index));
      return;
    }
    int total_blocks = 0;
    for (int64_t offset = 0; offset < piece_size; offset += block_size_) {
      const int block_offset = static_cast< int >(offset);
      const int block_len = static_cast< int >(std::min< int64_t >(block_size_, piece_size - offset));

      BlockInfo block;
      block.piece_index = piece_index;
      block.offset = block_offset;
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

  BlockInfo Manager::reserve_next_block(int piece_index)
  {
    if (piece_index < 0 || piece_index >= total_pieces_) {
      return BlockInfo{-1, 0, 0, false, false, {}};
    }
    BlockInfo block = select_next_block_in_piece(piece_index);
    if (block.piece_index < 0) {
      return block;
    }
    PieceInfo &piece = pieces_[piece_index];
    for (auto &candidate : piece.blocks) {
      if (candidate.offset == block.offset && candidate.length == block.length) {
        candidate.requested = true;
        piece.state = PieceInfo::State::Downloading;
        break;
      }
    }
    return block;
  }

  bool Manager::is_piece_downloadable_for_peer(int piece_index, const std::vector< bool > &bitfield) const
  {
    if (piece_index < 0 || piece_index >= total_pieces_ || piece_index >= static_cast< int >(bitfield.size())
        || !bitfield[static_cast< size_t >(piece_index)]) {
      return false;
    }
    const PieceInfo &piece = pieces_[piece_index];
    if (piece.state == PieceInfo::State::Complete) {
      return false;
    }
    return std::any_of(piece.blocks.begin(), piece.blocks.end(), [](const BlockInfo &block) {
      return !block.requested && !block.received;
    });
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
    const bool has_unrequested_block =
        std::any_of(piece.blocks.begin(), piece.blocks.end(), [](const BlockInfo &block) {
          return !block.requested && !block.received;
        });
    if (!has_unrequested_block) {
      return false;
    }

    for (const auto &[peer_id, peer] : peers_) {
      if (peer.active && piece_index < static_cast< int >(peer.bitfield.size()) && peer.bitfield[piece_index]) {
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
