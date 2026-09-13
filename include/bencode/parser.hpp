#ifndef PARSER_HPP
#define PARSER_HPP

#include <string>
#include "value.hpp"

namespace torrent_client::bencode
{

  class Parser
  {
  private:
    size_t pos;
    std::string data; // мб заменить на string_view
    std::string rawInfoData;

    std::string read_until(char delimiter);

    using list = std::vector< Value >;
    using dict = std::map< std::string, Value >;
    Value parse_integer();
    Value parse_string();
    Value parse_list();
    Value parse_dictionary(bool);
    std::string parse_key();
    size_t find_info_start();

    std::string extract_raw_dictionary(size_t start_pos) const;

  public:
    Parser();
    explicit Parser(const std::string &data);

    Value parse();
    Value parse(const std::string &str);
    Value parse_root();

    std::string getData() const noexcept;
    std::string getRawInfo() const noexcept;
  };

}
#endif
