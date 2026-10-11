#include "piece_manager/piece_manager.hpp"
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
#include <boost/test/unit_test.hpp>
#include <openssl/sha.h>

namespace
{
  std::array< unsigned char, 20 > sha1(const std::string &data)
  {
    std::array< unsigned char, 20 > result{};
    SHA1(reinterpret_cast< const unsigned char * >(data.data()), data.size(), result.data());
    return result;
  }

  std::vector< uint8_t > bytes(const std::string &data)
  {
    return std::vector< uint8_t >(data.begin(), data.end());
  }
}

BOOST_AUTO_TEST_SUITE(pieceManagerTests)

BOOST_AUTO_TEST_CASE(SelectsOnlyPiecesAvailableFromCurrentPeer)
{
  const std::vector< std::array< unsigned char, 20 > > hashes = {sha1("abcdef"), sha1("ghij")};
  torrent_client::piece::Manager manager(hashes, 6, 10, 4);

  const auto block = manager.get_next_block(std::vector< bool >{false, true});
  BOOST_CHECK_EQUAL(block.piece_index, 1);
  BOOST_CHECK_EQUAL(block.offset, 0);
  BOOST_CHECK_EQUAL(block.length, 4);

  const auto no_block = manager.get_next_block(std::vector< bool >{false, true});
  BOOST_CHECK_EQUAL(no_block.piece_index, -1);

  manager.receive_block(1, 0, bytes("ghij"));
  BOOST_CHECK(manager.is_piece_complete(1));
  BOOST_CHECK_EQUAL(manager.completed_bytes(), 4);
}

BOOST_AUTO_TEST_CASE(RejectsWrongSizedBlockAndAllowsRetry)
{
  const std::vector< std::array< unsigned char, 20 > > hashes = {sha1("abcdef")};
  torrent_client::piece::Manager manager(hashes, 6, 6, 4);
  const std::vector< bool > bitfield{true};

  auto block = manager.get_next_block(bitfield);
  BOOST_CHECK_EQUAL(block.offset, 0);
  BOOST_CHECK_EQUAL(block.length, 4);
  manager.receive_block(0, 0, bytes("abc"));

  block = manager.get_next_block(bitfield);
  BOOST_CHECK_EQUAL(block.piece_index, 0);
  BOOST_CHECK_EQUAL(block.offset, 0);
  manager.receive_block(0, 0, bytes("abcd"));

  block = manager.get_next_block(bitfield);
  BOOST_CHECK_EQUAL(block.offset, 4);
  BOOST_CHECK_EQUAL(block.length, 2);
  manager.receive_block(0, 4, bytes("ef"));

  BOOST_CHECK(manager.is_piece_complete(0));
  BOOST_CHECK(manager.is_complete());
  BOOST_CHECK_EQUAL(manager.completed_bytes(), 6);
}

BOOST_AUTO_TEST_CASE(RejectsInvalidConfiguration)
{
  const std::vector< std::array< unsigned char, 20 > > hashes;
  BOOST_CHECK_THROW((torrent_client::piece::Manager(hashes, 0, 0)), std::invalid_argument);
  BOOST_CHECK_THROW((torrent_client::piece::Manager(hashes, 4, 4)), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(ResumeStateRequiresOnDiskPieceHashValidation)
{
  namespace fs = std::filesystem;
  const auto state_path = fs::temp_directory_path() / "torrent_client_piece_manager_resume_test.state";
  fs::remove(state_path);

  const std::vector< std::array< unsigned char, 20 > > hashes = {sha1("abcdef")};
  {
    torrent_client::piece::Manager original(hashes, 6, 6, 4);
    const std::vector< bool > bitfield{true};
    auto block = original.get_next_block(bitfield);
    original.receive_block(0, block.offset, bytes("abcd"));
    block = original.get_next_block(bitfield);
    original.receive_block(0, block.offset, bytes("ef"));
    BOOST_REQUIRE(original.is_complete());
    original.save_state(state_path.string());
  }

  torrent_client::piece::Manager resumed(hashes, 6, 6, 4);
  resumed.load_state(state_path.string());
  BOOST_CHECK_EQUAL(resumed.completed_pieces(), 0);
  BOOST_REQUIRE_EQUAL(resumed.get_saved_completed_pieces().size(), 1);
  BOOST_CHECK_EQUAL(resumed.get_saved_completed_pieces().front(), 0);
  BOOST_CHECK(resumed.restore_piece_data(0, bytes("abcdef")));
  BOOST_CHECK(resumed.is_complete());

  torrent_client::piece::Manager corrupted(hashes, 6, 6, 4);
  corrupted.load_state(state_path.string());
  BOOST_REQUIRE_EQUAL(corrupted.get_saved_completed_pieces().size(), 1);
  BOOST_CHECK(!corrupted.restore_piece_data(0, bytes("xxxxxx")));
  BOOST_CHECK(!corrupted.is_piece_complete(0));
  const auto retry = corrupted.get_next_block(std::vector< bool >{true});
  BOOST_CHECK_EQUAL(retry.piece_index, 0);
  fs::remove(state_path);
}

BOOST_AUTO_TEST_CASE(EmptyTorrentIsAlreadyComplete)
{
  const std::vector< std::array< unsigned char, 20 > > no_hashes;
  torrent_client::piece::Manager manager(no_hashes, 16, 0, 4);
  BOOST_CHECK(manager.is_complete());
  BOOST_CHECK_EQUAL(manager.progress(), 100.0);
  BOOST_CHECK_EQUAL(manager.get_next_block(std::vector< bool >{}).piece_index, -1);
}

BOOST_AUTO_TEST_SUITE_END()
