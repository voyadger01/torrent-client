#include <string>
#include <boost/test/unit_test.hpp>
#include "torrent/torrent_parser.hpp"
#include "torrent_fixtures.hpp"
#include "tracker/peer_utils.hpp"
#include "tracker/tracker_manager.hpp"

BOOST_AUTO_TEST_SUITE(trackerTests)

BOOST_AUTO_TEST_CASE(EncodesAllNonUnreservedBytesInTrackerParameters)
{
  const std::string binary("a b+\0", 5);
  BOOST_CHECK_EQUAL(torrent_client::tracker::utils::encode_url(binary), "a%20b%2B%00");
}

BOOST_AUTO_TEST_CASE(TrackerManagerConstructsItsClient)
{
  const auto torrent =
      torrent_client::torrent::Parser().parse(TorrentFixtureHelper::loadFixture("single_file.torrent"));
  torrent_client::tracker::Manager manager(torrent, "-NT0001-123456789012");
  BOOST_CHECK_EQUAL(manager.get_last_interval(), 0);
}

BOOST_AUTO_TEST_SUITE_END()
