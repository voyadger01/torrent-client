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
    peer_id_(peer_id)
  {
    client_->set_peer_id(peer_id);
  }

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
      std::string info_hash_str(torrent_.getInfoHashBytes().begin(), torrent_.getInfoHashBytes().end());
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
    std::string info_hash_str(torrent_.getInfoHashBytes().begin(), torrent_.getInfoHashBytes().end());
    auto response = client.announce(info_hash_str, torrent_.getSize());
    last_interval_ = response.interval;
    return response.peers;
  }

  int64_t Manager::get_last_interval() const
  {
    return last_interval_;
  }
}
