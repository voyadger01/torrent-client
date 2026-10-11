#include <boost/test/unit_test.hpp>
#include "torrent/torrent_parser.hpp"
#include "torrent_fixtures.hpp"

using torrent_client::torrent::Parser;

BOOST_AUTO_TEST_SUITE(torrentTest)

std::string validSingleFileBencode = "d8:announce22:http://bt.t-ru.org/ann"
                                     "7:comment51:https://qertyuiop.su/asdfghjk/xcvbnm/dfghjk/dfghjks"
                                     "10:created by13:vfsvfbfb fbfb"
                                     "13:creation datei1781089634e"
                                     "4:infod"
                                     "6:lengthi5984916e"
                                     "4:name45:Meyers S. - Effective C++, 3rd ed. - 2005.pdf"
                                     "12:piece lengthi262144e"
                                     "6:pieces460:"
                                     + std::string(460, 'A') + "ee";

BOOST_AUTO_TEST_CASE(ParseValidSingleFileTorrent)
{
  Parser parser;
  auto result = parser.parse(validSingleFileBencode);

  BOOST_CHECK_EQUAL(result.getName(), "Meyers S. - Effective C++, 3rd ed. - 2005.pdf");
  BOOST_CHECK_EQUAL(result.getLength(), 5984916);
  BOOST_CHECK_EQUAL(result.getPieceLength(), 262144);
  BOOST_CHECK_EQUAL(result.getPiecesString().size(), 460);
}

BOOST_AUTO_TEST_CASE(ConstructFromEmptyDataThrows)
{
  Parser parser;
  BOOST_CHECK_THROW(parser.parse(""), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(ConstructFromInvalidBencodeThrows)
{
  Parser parser;
  BOOST_CHECK_THROW(parser.parse("d8:announce22:http://tracker.com"), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(ConstructFromMissingInfoThrows)
{
  Parser parser;
  std::string noInfo = "d8:announce22:http://tracker.come";
  BOOST_CHECK_THROW(parser.parse(noInfo), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(ParseSingleFileFromFixture)
{
  Parser parser;
  auto bencode_data = TorrentFixtureHelper::loadFixture("single_file.torrent");
  auto result = parser.parse(bencode_data);

  BOOST_CHECK_EQUAL(result.getName(), "testfile.bin");
  BOOST_CHECK_EQUAL(result.getLength(), 1048576);
  BOOST_CHECK_EQUAL(result.getPieceLength(), 16384);
  BOOST_CHECK_EQUAL(result.getPiecesArray().size(), 64);
  BOOST_CHECK_EQUAL(result.getAnnounce(), "http://tracker.example.com/announce");
  BOOST_CHECK(result.getComment().empty());
  BOOST_CHECK_EQUAL(result.getCreator(), "TestGenerator");
  BOOST_CHECK_EQUAL(result.getCreationDate(), 1700000000);
  BOOST_CHECK(result.isSingleFile());
  BOOST_CHECK(!result.isMultiFile());
}

BOOST_AUTO_TEST_CASE(ParseMultiFileFromFixture)
{
  Parser parser;
  auto bencode_data = TorrentFixtureHelper::loadFixture("multi_file.torrent");
  auto result = parser.parse(bencode_data);

  BOOST_CHECK(result.isMultiFile());
  BOOST_CHECK(!result.isSingleFile());
  BOOST_CHECK_EQUAL(result.getAnnounce(), "http://tracker.example.com/announce");
  BOOST_CHECK_EQUAL(result.getName(), "nested_tree");
  BOOST_CHECK_EQUAL(result.getPieceLength(), 16384);
  BOOST_CHECK_EQUAL(result.getPiecesString().size(), 20);
  BOOST_CHECK_EQUAL(result.getFiles().size(), 3);

  auto files = result.getFiles();
  BOOST_CHECK_EQUAL(files[0].length, 1024);
  BOOST_CHECK_EQUAL(files[0].offset, 0);
  BOOST_CHECK(files[0].path == std::vector< std::string >({"nested_tree", "folder", "subdir", "file.txt"}));
  BOOST_CHECK_EQUAL(files[1].length, 2048);
  BOOST_CHECK_EQUAL(files[1].offset, 1024);
  BOOST_CHECK(files[1].path == std::vector< std::string >({"nested_tree", "folder", "subdir", "deepdir", "data.bin"}));
  BOOST_CHECK_EQUAL(files[2].length, 4096);
  BOOST_CHECK_EQUAL(files[2].offset, 3072);
  BOOST_CHECK(files[2].path == std::vector< std::string >({"nested_tree", "folder", "another", "info.csv"}));
}

BOOST_AUTO_TEST_CASE(ConstructFromMissingPiecesThrows)
{
  Parser parser;
  std::string missingPieces = "d8:announce22:http://tracker.com4:infod6:lengthi123e4:name4:testee";
  BOOST_CHECK_THROW(parser.parse(missingPieces), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(ConstructFromInvalidPiecesLengthThrows)
{
  Parser parser;
  std::string invalidPieces = "d8:announce22:http://tracker.com4:infod6:lengthi123e4:name4:test12:piece "
                              "lengthi16384e6:pieces15:abcdefghijklmnoee";
  BOOST_CHECK_THROW(parser.parse(invalidPieces), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(ConstructFromBothLengthAndFilesThrows)
{
  Parser parser;
  std::string both =
      "d8:announce22:http://tracker.com4:infod6:lengthi123e5:filesld6:lengthi10e4:pathl5:a.txteee4:name4:test12:piece "
      "lengthi16384e6:pieces20:aaaaaaaaaaaaaaaaaaaaee";
  BOOST_CHECK_THROW(parser.parse(both), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(ConstructFromInvalidAnnounceTypeThrows)
{
  Parser parser;
  std::string invalidAnnounce =
      "d8:announcei123e4:infod6:lengthi123e4:name4:test12:piece lengthi16384e6:pieces20:aaaaaaaaaaaaaaaaaaaaee";
  BOOST_CHECK_THROW(parser.parse(invalidAnnounce), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(ConstructFromMalformedBencodeThrows)
{
  Parser parser;
  BOOST_CHECK_THROW(parser.parse("d8:announce22:http://tracker.com4:infod6:lengthi123e4:name4:test12:piece "
                                 "lengthi16384e6:pieces20:aaaaaaaaaaaaaaaaaaa"),
                    std::runtime_error);
  BOOST_CHECK_THROW(parser.parse("d8:announce22:http://tracker.com4:infod6:lengthi123e4:name4:test12:piece "
                                 "lengthi16384e6:pieces20:aaaaaaaaaaaaaaaaaaaa"),
                    std::runtime_error);
}

BOOST_AUTO_TEST_CASE(RejectsPieceHashCountMismatch)
{
  Parser parser;
  const std::string invalid = "d8:announce18:http://tracker.com4:infod6:lengthi5e4:name4:test12:piece lengthi4e"
                              "6:pieces20:abcdefghijklmnopqrstee";
  BOOST_CHECK_THROW(parser.parse(invalid), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(RejectsUnsafeMultiFilePath)
{
  Parser parser;
  const std::string invalid = "d8:announce18:http://tracker.com4:infod5:filesld6:lengthi1e4:pathl2:..8:evil.txteee"
                              "4:name4:test12:piece lengthi4e6:pieces20:abcdefghijklmnopqrstee";
  BOOST_CHECK_THROW(parser.parse(invalid), std::runtime_error);
}

BOOST_AUTO_TEST_SUITE_END()
