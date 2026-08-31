#ifndef TRACKER_HPP
#define TRACKER_HPP

#include <string>
#include "bencode/parser.hpp"
#include "responce.hpp"

class TrackerClient
{
private:
  std::string announce_url_;
  BencodeParser parser_;
  std::string peer_id_;
public:
  TrackerClient(const std::string &announce_url_, const std::string &peer_id);
  TrackerResponce announce(const std::string &info_hash, const std::string &size);
  void set_url(const std::string& announce_url);
  void set_peer_id(const std::string& peer_id);
};

#endif
