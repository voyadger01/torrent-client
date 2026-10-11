#include "file_manager/file_manager.hpp"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include <boost/test/unit_test.hpp>
#include "torrent/torrent_parser.hpp"
#include "torrent_fixtures.hpp"

BOOST_AUTO_TEST_SUITE(fileManagerTests)

BOOST_AUTO_TEST_CASE(WritesAcrossMultiFileBoundary)
{
  namespace fs = std::filesystem;
  using torrent_client::file::Manager;
  using torrent_client::torrent::Parser;

  const fs::path dir = fs::temp_directory_path() / "torrent_client_file_manager_boundary_test";
  fs::remove_all(dir);
  const auto torrent_data = TorrentFixtureHelper::loadFixture("multi_file.torrent");
  const auto torrent = Parser().parse(torrent_data);

  {
    Manager manager(torrent, dir.string());
    const std::vector< uint8_t > data{'a', 'b', 'c', 'd', 'e', 'f'};
    BOOST_CHECK(manager.write_data(1022, data));
    BOOST_CHECK_EQUAL(manager.get_downloaded_size(), data.size());

    std::ifstream first(dir / "nested_tree/folder/subdir/file.txt", std::ios::binary);
    std::ifstream second(dir / "nested_tree/folder/subdir/deepdir/data.bin", std::ios::binary);
    first.seekg(1022);
    char first_bytes[2]{};
    first.read(first_bytes, 2);
    BOOST_CHECK_EQUAL(std::string(first_bytes, 2), "ab");

    char second_bytes[4]{};
    second.read(second_bytes, 4);
    BOOST_CHECK_EQUAL(std::string(second_bytes, 4), "cdef");
    BOOST_CHECK(!manager.write_data(7167, std::vector< uint8_t >{1, 2}));
  }
  fs::remove_all(dir);
}

BOOST_AUTO_TEST_SUITE_END()
