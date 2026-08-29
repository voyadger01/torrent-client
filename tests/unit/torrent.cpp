#include <boost/test/unit_test.hpp>
#include "torrent/torrent_parser.hpp"

BOOST_AUTO_TEST_SUITE(torrentTest)

std::string validSingleFileBencode = "d8:announce22:http://bt.t-ru.org/ann"
                                     "7:comment51:https://qertyuiop.su/asdfghjk/xcvbnm/dfghjk/dfghjks"
                                     "10:created by13:vfsvfbfb fbfb"
                                     "11:creation datei1781089634e"
                                     "4:infod"
                                     "6:lengthi5984916e"
                                     "4:name45:Meyers S. - Effective C++, 3rd ed. - 2005.pdf"
                                     "12:piece lengthi262144e"
                                     "6:pieces460:"
                                     + std::string(460, 'A') + "ee";

BOOST_AUTO_TEST_CASE(ParseValidSingleFileTorrent)
{
  TorrentParser parser;
  auto result = parser.parse(validSingleFileBencode);

  BOOST_CHECK_EQUAL(result.getName(), "Meyers S. - Effective C++, 3rd ed. - 2005.pdf");
  BOOST_CHECK_EQUAL(result.getLength(), 5984916);
  BOOST_CHECK_EQUAL(result.getPieceLength(), 262144);
  BOOST_CHECK_EQUAL(result.getPiecesString().size(), 460);
}

BOOST_AUTO_TEST_CASE(ConstructFromEmptyDataThrows)
{
  TorrentParser parser;
  BOOST_CHECK_THROW(parser.parse(""), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(ConstructFromInvalidBencodeThrows)
{
  TorrentParser parser;
  BOOST_CHECK_THROW(parser.parse("d8:announce22:http://tracker.com"), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(ConstructFromMissingInfoThrows)
{
  TorrentParser parser;
  std::string noInfo = "d8:announce22:http://tracker.come";
  BOOST_CHECK_THROW(parser.parse(noInfo), std::runtime_error);
}

BOOST_AUTO_TEST_SUITE_END()
