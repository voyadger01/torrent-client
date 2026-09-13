#ifndef TRACKER_HPP
#define TRACKER_HPP

#include <cstdint>
#include <httplib.h>
#include <string>
#include "bencode/parser.hpp"
#include "responce.hpp"

namespace torrent_client::tracker
{

  class Client
  {
  private:
    std::string announce_path_;
    std::string tracker_host_;
    std::string peer_id_;
    bencode::Parser parser_;
    void parse_url(const std::string &url);
    Responce parse_responce(const std::string &body);

  public:
    Client(const std::string &announce_url, const std::string &peer_id);
    Responce announce(const std::string &info_hash, int64_t size);
    void set_url(const std::string &announce_url);
    void set_peer_id(const std::string &peer_id);
  };

}
#endif
