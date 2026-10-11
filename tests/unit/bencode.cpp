#include <cstdint>
#include <stdexcept>
#include <boost/test/tools/old/interface.hpp>
#include <boost/test/unit_test.hpp>
#include <boost/test/unit_test_suite.hpp>
#include "bencode/parser.hpp"

using torrent_client::bencode::Parser;
using torrent_client::bencode::Value;

BOOST_AUTO_TEST_SUITE(bencodeTest)

BOOST_AUTO_TEST_CASE(empty)
{
  Parser parser("");
  BOOST_CHECK_THROW(parser.parse(), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(bad_argument)
{
  Parser parser("fadsfdfd");
  BOOST_CHECK_THROW(parser.parse(), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(default_integer)
{
  Parser parser("i42e");
  BOOST_CHECK_EQUAL(std::get< int64_t >(parser.parse().value), 42);
}

BOOST_AUTO_TEST_CASE(negative_integer)
{
  Parser parser("i-42e");
  BOOST_CHECK_EQUAL(std::get< int64_t >(parser.parse().value), -42);
}

BOOST_AUTO_TEST_CASE(zero_integer)
{
  Parser parser("i0e");
  BOOST_CHECK_EQUAL(std::get< int64_t >(parser.parse().value), 0);
}

BOOST_AUTO_TEST_CASE(invalid_integer_empty)
{
  Parser parser("ie");
  BOOST_CHECK_THROW(parser.parse(), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(invalid_integer_leading_zero)
{
  Parser parser("i042e");
  BOOST_CHECK_THROW(parser.parse(), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(default_string)
{
  Parser parser("4:meow");
  BOOST_CHECK_EQUAL(std::get< std::string >(parser.parse().value), "meow");
}

BOOST_AUTO_TEST_CASE(bad_string)
{
  Parser parser("5:meow");
  BOOST_CHECK_THROW(parser.parse(), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(empty_string)
{
  Parser parser("0:");
  BOOST_CHECK_EQUAL(std::get< std::string >(parser.parse().value), "");
}

BOOST_AUTO_TEST_CASE(string_with_spaces)
{
  Parser parser("11:hello world");
  BOOST_CHECK_EQUAL(std::get< std::string >(parser.parse().value), "hello world");
}

BOOST_AUTO_TEST_CASE(string_with_numbers)
{
  Parser parser("6:123456");
  BOOST_CHECK_EQUAL(std::get< std::string >(parser.parse().value), "123456");
}

BOOST_AUTO_TEST_CASE(list)
{
  Parser parser("li1ei2ei3ee");
  auto result = parser.parse().value;
  auto list = std::get< std::vector< Value > >(result);
  BOOST_CHECK_EQUAL(list.size(), 3);
  BOOST_CHECK_EQUAL(std::get< int64_t >(list[0].value), 1);
  BOOST_CHECK_EQUAL(std::get< int64_t >(list[1].value), 2);
  BOOST_CHECK_EQUAL(std::get< int64_t >(list[2].value), 3);
}

BOOST_AUTO_TEST_CASE(empty_list)
{
  Parser parser("le");
  auto result = parser.parse().value;
  auto list = std::get< std::vector< Value > >(result);
  BOOST_CHECK_EQUAL(list.size(), 0);
}

BOOST_AUTO_TEST_CASE(list_with_strings)
{
  Parser parser("l3:foo3:bar3:baze");
  auto result = parser.parse().value;
  auto list = std::get< std::vector< Value > >(result);
  BOOST_CHECK_EQUAL(list.size(), 3);
  BOOST_CHECK_EQUAL(std::get< std::string >(list[0].value), "foo");
  BOOST_CHECK_EQUAL(std::get< std::string >(list[1].value), "bar");
  BOOST_CHECK_EQUAL(std::get< std::string >(list[2].value), "baz");
}

BOOST_AUTO_TEST_CASE(list_with_mixed_types)
{
  Parser parser("li42e3:fooe");
  auto result = parser.parse().value;
  auto list = std::get< std::vector< Value > >(result);
  BOOST_CHECK_EQUAL(list.size(), 2);
  BOOST_CHECK_EQUAL(std::get< int64_t >(list[0].value), 42);
  BOOST_CHECK_EQUAL(std::get< std::string >(list[1].value), "foo");
}

BOOST_AUTO_TEST_CASE(empty_dict)
{
  Parser parser("de");
  auto result = parser.parse().value;
  auto dict = std::get< std::map< std::string, Value > >(result);
  BOOST_CHECK_EQUAL(dict.size(), 0);
}

BOOST_AUTO_TEST_CASE(dict_single_pair)
{
  Parser parser("d3:foo3:bare");
  auto result = parser.parse().value;
  auto dict = std::get< std::map< std::string, Value > >(result);
  BOOST_CHECK_EQUAL(dict.size(), 1);
  BOOST_CHECK_EQUAL(std::get< std::string >(dict.at("foo").value), "bar");
}

BOOST_AUTO_TEST_CASE(dict_multiple_pairs)
{
  Parser parser("d3:fooi42e3:bar5:helloe");
  auto result = parser.parse().value;
  auto dict = std::get< std::map< std::string, Value > >(result);
  BOOST_CHECK_EQUAL(dict.size(), 2);
  BOOST_CHECK_EQUAL(std::get< int64_t >(dict.at("foo").value), 42);
  BOOST_CHECK_EQUAL(std::get< std::string >(dict.at("bar").value), "hello");
}

BOOST_AUTO_TEST_CASE(complex_nested_structure)
{
  Parser parser("d4:listli1ed3:foo3:bareee");
  auto result = parser.parse().value;
  auto dict = std::get< std::map< std::string, Value > >(result);
  BOOST_CHECK_EQUAL(dict.size(), 1);

  auto list = std::get< std::vector< Value > >(dict.at("list").value);
  BOOST_CHECK_EQUAL(list.size(), 2);

  BOOST_CHECK_EQUAL(std::get< int64_t >(list[0].value), 1);

  auto nested_dict = std::get< std::map< std::string, Value > >(list[1].value);
  BOOST_CHECK_EQUAL(nested_dict.size(), 1);
  BOOST_CHECK_EQUAL(std::get< std::string >(nested_dict.at("foo").value), "bar");
}

BOOST_AUTO_TEST_CASE(invalid_integer_negative_zero)
{
  Parser parser("i-0e");
  BOOST_CHECK_THROW(parser.parse(), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(invalid_integer_trailing_characters)
{
  Parser parser("i12x3e");
  BOOST_CHECK_THROW(parser.parse(), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(invalid_string_negative_length)
{
  Parser parser("-1:x");
  BOOST_CHECK_THROW(parser.parse(), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(invalid_string_length_overflow)
{
  Parser parser("999999999999999999999999999999999999999999999999999999999999999999999999999999:");
  BOOST_CHECK_THROW(parser.parse(), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(binary_string_preserves_null_bytes)
{
  Parser parser(std::string("3:a\0b", 5));
  const auto parsed = parser.parse();
  BOOST_CHECK_EQUAL(std::get< std::string >(parsed.value).size(), 3);
  BOOST_CHECK_EQUAL(std::get< std::string >(parsed.value)[1], '\0');
}

BOOST_AUTO_TEST_CASE(root_dictionary_rejects_trailing_data)
{
  Parser parser;
  BOOST_CHECK_THROW(parser.parse("degarbage"), std::invalid_argument);
}

BOOST_AUTO_TEST_SUITE_END()
