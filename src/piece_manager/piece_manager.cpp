#include "piece_manager.hpp"
#include <algorithm>
#include <cstddef>
#include <vector>
#include "piece_manager/block_info.hpp"
#include "piece_manager/piece_info.hpp"

PieceManager::PieceManager(const std::vector< std::string > &piece_hashes, int piece_length, int total_size,
                           int block_size):
  piece_hashes_(piece_hashes),
  piece_length_(piece_length),
  total_size_(total_size),
  block_size_(block_size),
  total_pieces_(piece_hashes.size()),
  complete_(false)
{
  initialize_pieces();
}

void PieceManager::initialize_pieces()
{
  pieces_.resize(total_pieces_);
  for (int i = 0; i < total_pieces_; i++) {
    pieces_[i].state = PieceInfo::State::Missing;
    pieces_[i].received_blocks = 0;
    pieces_[i].total_blocks = 0;

    int piece_size = piece_length_;
    if (i == total_pieces_ - 1) {
      piece_size = total_size_ - (total_pieces_ - 1) * piece_length_;
    }

    initialize_blocks(i, piece_size);
  }
}

void PieceManager::initialize_blocks(int piece_index, int piece_size)
{
  if (piece_index < 0 || piece_index >= total_pieces_) {
    return;
  }
  PieceInfo &piece = pieces_[piece_index];
  piece.blocks.clear();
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
