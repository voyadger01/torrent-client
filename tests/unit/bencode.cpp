#include <boost/test/tools/old/interface.hpp>
#include <boost/test/unit_test.hpp>
#include <boost/test/unit_test_suite.hpp>
#include <cstdint>
#include <stdexcept>
#include "bencode/parser.hpp"

BOOST_AUTO_TEST_SUITE(bencodeTest)

BOOST_AUTO_TEST_CASE(empty)
{
  BencodeParser parser("");
  BOOST_CHECK_THROW(parser.parse(), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(bad_argument)
{
  BencodeParser parser("fadsfdfd");
  BOOST_CHECK_THROW(parser.parse(), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(default_integer)
{
  BencodeParser parser("i42e");
  BOOST_CHECK_EQUAL(std::get< int64_t >(parser.parse().value), 42);
}

BOOST_AUTO_TEST_CASE(negative_integer)
{
  BencodeParser parser("i-42e");
  BOOST_CHECK_EQUAL(std::get< int64_t >(parser.parse().value), -42);
}

BOOST_AUTO_TEST_SUITE_END()
