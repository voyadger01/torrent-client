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

BOOST_AUTO_TEST_CASE(zero_integer)
{
  BencodeParser parser("i0e");
  BOOST_CHECK_EQUAL(std::get< int64_t >(parser.parse().value), 0);
}

BOOST_AUTO_TEST_CASE(invalid_integer_empty)
{
  BencodeParser parser("ie");
  BOOST_CHECK_THROW(parser.parse(), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(invalid_integer_leading_zero)
{
  BencodeParser parser("i042e");
  BOOST_CHECK_THROW(parser.parse(), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(default_string)
{
  BencodeParser parser("4:meow");
  BOOST_CHECK_EQUAL(std::get< std::string >(parser.parse().value), "meow");
}

BOOST_AUTO_TEST_CASE(bad_string)
{
  BencodeParser parser("5:meow");
  BOOST_CHECK_THROW(parser.parse(), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(empty_string)
{
  BencodeParser parser("0:");
  BOOST_CHECK_EQUAL(std::get< std::string >(parser.parse().value), "");
}

BOOST_AUTO_TEST_CASE(string_with_spaces)
{
  BencodeParser parser("11:hello world");
  BOOST_CHECK_EQUAL(std::get< std::string >(parser.parse().value), "hello world");
}

BOOST_AUTO_TEST_CASE(string_with_numbers)
{
  BencodeParser parser("6:123456");
  BOOST_CHECK_EQUAL(std::get< std::string >(parser.parse().value), "123456");
}

BOOST_AUTO_TEST_CASE(list)
{
  BencodeParser parser("5:meow");
  BOOST_CHECK_THROW(parser.parse(), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(empty_list)
{
  BencodeParser parser("le");
  auto result = parser.parse().value;
  auto list = std::get< std::vector<BencodeValue> >(result);
  BOOST_CHECK_EQUAL(list.size(), 0);
}

BOOST_AUTO_TEST_CASE(list_with_integers)
{
  BencodeParser parser("li1ei2ei3ee");
  auto result = parser.parse().value;
  auto list = std::get< std::vector<BencodeValue> >(result);
  BOOST_CHECK_EQUAL(list.size(), 3);
  BOOST_CHECK_EQUAL(std::get< int64_t >(list[0].value), 1);
  BOOST_CHECK_EQUAL(std::get< int64_t >(list[1].value), 2);
  BOOST_CHECK_EQUAL(std::get< int64_t >(list[2].value), 3);
}

BOOST_AUTO_TEST_CASE(list_with_strings)
{
  BencodeParser parser("l3:foo3:bar3:baz e");
  auto result = parser.parse().value;
  auto list = std::get< std::vector<BencodeValue> >(result);
  BOOST_CHECK_EQUAL(list.size(), 3);
  BOOST_CHECK_EQUAL(std::get< std::string >(list[0].value), "foo");
  BOOST_CHECK_EQUAL(std::get< std::string >(list[1].value), "bar");
  BOOST_CHECK_EQUAL(std::get< std::string >(list[2].value), "baz");
}

BOOST_AUTO_TEST_CASE(list_with_mixed_types)
{
  BencodeParser parser("li42e3:fooe");
  auto result = parser.parse().value;
  auto list = std::get< std::vector<BencodeValue> >(result);
  BOOST_CHECK_EQUAL(list.size(), 2);
  BOOST_CHECK_EQUAL(std::get< int64_t >(list[0].value), 42);
  BOOST_CHECK_EQUAL(std::get< std::string >(list[1].value), "foo");
}

BOOST_AUTO_TEST_CASE(empty_dict)
{
  BencodeParser parser("de");
  auto result = parser.parse().value;
  auto dict = std::get< std::map<std::string, BencodeValue> >(result);
  BOOST_CHECK_EQUAL(dict.size(), 0);
}

BOOST_AUTO_TEST_CASE(dict_single_pair)
{
  BencodeParser parser("d3:foo3:bare");
  auto result = parser.parse().value;
  auto dict = std::get< std::map<std::string, BencodeValue> >(result);
  BOOST_CHECK_EQUAL(dict.size(), 1);
  BOOST_CHECK_EQUAL(std::get< std::string >(dict.at("foo").value), "bar");
}

BOOST_AUTO_TEST_CASE(dict_multiple_pairs)
{
  BencodeParser parser("d3:fooi42e3:bar5:helloe");
  auto result = parser.parse().value;
  auto dict = std::get< std::map<std::string, BencodeValue> >(result);
  BOOST_CHECK_EQUAL(dict.size(), 2);
  BOOST_CHECK_EQUAL(std::get< int64_t >(dict.at("foo").value), 42);
  BOOST_CHECK_EQUAL(std::get< std::string >(dict.at("bar").value), "hello");
}

BOOST_AUTO_TEST_CASE(complex_nested_structure)
{
  BencodeParser parser("d4:listli1e2:d3:foo3:baree");
  auto result = parser.parse().value;
  auto dict = std::get< std::map<std::string, BencodeValue> >(result);
  BOOST_CHECK_EQUAL(dict.size(), 1);
  
  auto list = std::get< std::vector<BencodeValue> >(dict.at("list").value);
  BOOST_CHECK_EQUAL(list.size(), 2);
  
  BOOST_CHECK_EQUAL(std::get< int64_t >(list[0].value), 1);
  
  auto nested_dict = std::get< std::map<std::string, BencodeValue> >(list[1].value);
  BOOST_CHECK_EQUAL(nested_dict.size(), 1);
  BOOST_CHECK_EQUAL(std::get< std::string >(nested_dict.at("foo").value), "bar");
}

BOOST_AUTO_TEST_SUITE_END()
