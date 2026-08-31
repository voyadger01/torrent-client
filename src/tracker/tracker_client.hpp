#ifndef TRACKER_HPP
#define TRACKER_HPP

#include <cstdint>
#include <httplib.h>
#include <string>
#include "bencode/parser.hpp"
#include "responce.hpp"

class TrackerClient
{
private:
  std::string announce_path_;
  std::string tracker_host_;
  std::string peer_id_;
  BencodeParser parser_;
  void parse_url(const std::string &url);
  TrackerResponce parse_responce(const std::string &body);

public:
  TrackerClient(const std::string &announce_url, const std::string &peer_id);
  TrackerResponce announce(const std::string &info_hash, int64_t size);
  void set_url(const std::string &announce_url);
  void set_peer_id(const std::string &peer_id);
};

#endif
