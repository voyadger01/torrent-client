#ifndef TRACKER_HPP
#define TRACKER_HPP

#include <string>
#include <vector>
#include "bencode/parser.hpp"
#include "peer.hpp"
#include "responce.hpp"
#include "torrent/torrent_file.hpp"

class TrackerClient
{
private:
  std::string announce_url_;
  BencodeParser parser_;
  std::string peer_id_;
public:
  TrackerClient(const std::string &announce_url_, const std::string &peer_id);
  TrackerResponce announce(const std::string &info_hash, const std::string &size);
};

#endif
