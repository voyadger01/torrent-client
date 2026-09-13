#ifndef EXCEPTION_HPP
#define EXCEPTION_HPP

#include <stdexcept>
#include <string>

namespace torrent_client::torrent
{
  class ParserException: public std::runtime_error
  {
  public:
    explicit ParserException(const std::string &msg):
      std::runtime_error(msg)
    {}
  };

}
#endif
