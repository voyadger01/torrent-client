#include "tracker/tracker_manager.hpp"
#include <stdexcept>
#include <string>
#include <vector>
#include "log/logger.hpp"
#include "tracker/responce.hpp"
#include "tracker/tracker_client.hpp"

namespace torrent_client::tracker
{
  Manager::Manager(const torrent::File &torrent, const std::string &peer_id):
    torrent_(torrent),
    client_(std::make_unique< Client >(torrent.getAnnounce(), peer_id)),
    peer_id_(peer_id),
    last_interval_(0)
  {}

  std::vector< Peer > Manager::get_peers()
  {
    std::vector< std::string > announces;
    if (!torrent_.getAnnounceList().empty()) {
      announces = torrent_.getAnnounceList();
    } else {
      announces.push_back(torrent_.getAnnounce());
    }

    for (const auto &announce : announces) {
      client_->set_url(announce);
      const auto info_hash_bytes = torrent_.getInfoHashBytes();
      const std::string info_hash_str(info_hash_bytes.begin(), info_hash_bytes.end());
      Responce responce;
      try {
        responce = client_->announce(info_hash_str, torrent_.getSize());
      } catch (const std::runtime_error &e) {
        log::Logger::info(std::string("Tracker " + announce + "failed: ") + e.what() + '\n');
        continue;
      }
      last_interval_ = responce.interval;
      last_successful_url_ = announce;
      return responce.peers;
    }
    throw std::runtime_error("All trackers failed\n");
  }

  std::vector< Peer > Manager::refresh_peers()
  {
    if (last_successful_url_.empty()) {
      return get_peers();
    }
    Client client(last_successful_url_, peer_id_);
    const auto info_hash_bytes = torrent_.getInfoHashBytes();
    const std::string info_hash_str(info_hash_bytes.begin(), info_hash_bytes.end());
    auto response = client.announce(info_hash_str, torrent_.getSize());
    last_interval_ = response.interval;
    return response.peers;
  }

  int64_t Manager::get_last_interval() const
  {
    return last_interval_;
  }
}
