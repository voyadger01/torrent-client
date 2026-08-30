#ifndef EXCEPTION_HPP
#define EXCEPTION_HPP

#include <stdexcept>
#include <string>
class TorrentParserException: public std::runtime_error
{
public:
  explicit TorrentParserException(const std::string& msg):
    std::runtime_error(msg)
  {}
};

#endif 
