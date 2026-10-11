#include "tracker/tracker_client.hpp"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <httplib.h>
#include <map>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>
#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#endif
#include "bencode/value.hpp"
#include "tracker/peer.hpp"
#include "tracker/peer_utils.hpp"
#include "tracker/responce.hpp"

namespace torrent_client::tracker
{
  namespace
  {
    void extract_binary_peers(std::vector< Peer > &res, const std::string &binary_data)
    {
      if (binary_data.size() % 6 != 0) {
        throw std::runtime_error("Tracker error: invalid peers data\n");
      }
      for (size_t i = 0; i < binary_data.size(); i += 6) {
        Peer peer;

        uint32_t ip_raw;
        memcpy(&ip_raw, &binary_data[i], 4);
        ip_raw = ntohl(ip_raw);

        peer.ip = std::to_string((ip_raw >> 24) & 0xFF) + ".";
        peer.ip += std::to_string((ip_raw >> 16) & 0xFF) + ".";
        peer.ip += std::to_string((ip_raw >> 8) & 0xFF) + ".";
        peer.ip += std::to_string(ip_raw & 0xFF);

        uint16_t port_raw;
        memcpy(&port_raw, &binary_data[i + 4], 2);
        peer.port = ntohs(port_raw);

        res.push_back(peer);
      }
    }

    void extract_list_peers(std::vector< Peer > &res, const std::vector< bencode::Value > &list)
    {
      for (const auto &item : list) {
        if (!std::holds_alternative< std::map< std::string, bencode::Value > >(item.value)) {
          continue;
        }
        const auto &dict = std::get< std::map< std::string, bencode::Value > >(item.value);
        Peer peer;
        if (dict.count("ip") && std::holds_alternative< std::string >(dict.at("ip").value)) {
          peer.ip = std::get< std::string >(dict.at("ip").value);
        }
        if (dict.count("port") && std::holds_alternative< int64_t >(dict.at("port").value)) {
          peer.port = static_cast< uint16_t >(std::get< int64_t >(dict.at("port").value));
        }
        res.push_back(peer);
      }
    }

    void extract_dict_peers(std::vector< Peer > &res, const std::map< std::string, bencode::Value > &dict)
    {
      if (dict.count("peers") && std::holds_alternative< std::string >(dict.at("peers").value)) {
        const std::string &binary_data = std::get< std::string >(dict.at("peers").value);
        return extract_binary_peers(res, binary_data);
      }
    }

    std::vector< Peer > extract_peers(bencode::Value &peers_value)
    {
      std::vector< Peer > res;
      if (std::holds_alternative< std::string >(peers_value.value)) {
        const auto &binary_data = std::get< std::string >(peers_value.value);
        extract_binary_peers(res, binary_data);
      } else if (std::holds_alternative< std::vector< bencode::Value > >(peers_value.value)) {
        const auto &list = std::get< std::vector< bencode::Value > >(peers_value.value);
        extract_list_peers(res, list);
      } else if (std::holds_alternative< std::map< std::string, bencode::Value > >(peers_value.value)) {
        const auto &dict = std::get< std::map< std::string, bencode::Value > >(peers_value.value);
        extract_dict_peers(res, dict);
      }
      return res;
    }
  }

  Client::Client(const std::string &announce_url, const std::string &peer_id):
    peer_id_(peer_id),
    parser_()
  {
    parse_url(announce_url);
  }

  Responce Client::announce(const std::string &info_hash, int64_t size)
  {
    httplib::Client client(tracker_host_);
    std::string path = announce_path_ + "?";
    path += "info_hash=" + utils::encode_url(info_hash);
    path += "&peer_id=" + utils::encode_url(peer_id_);
    path += "&port=6881";
    path += "&uploaded=0";
    path += "&downloaded=0";
    path += "&left=" + std::to_string(size);
    client.set_connection_timeout(5);
    client.set_read_timeout(10);
    auto res = client.Get(path);
    if (!res || res->status != 200) {
      throw std::runtime_error("tracker request failed: "
                               + (res ? std::to_string(res->status) + '\n' : "no response\n"));
    }
    return parse_responce(res->body);
  }

  void Client::set_url(const std::string &announce_url)
  {
    parse_url(announce_url);
  }

  void Client::set_peer_id(const std::string &peer_id)
  {
    peer_id_ = peer_id;
  }

  void Client::parse_url(const std::string &url)
  {
    size_t scheme_end = url.find("://");
    if (scheme_end == std::string::npos) {
      throw std::runtime_error("Invalid tracker URL: no protocol\n");
    }
    std::string after_scheme = url.substr(scheme_end + 3);
    size_t path_start = after_scheme.find("/");
    if (path_start == std::string::npos) {
      tracker_host_ = after_scheme;
      announce_path_ = "/";
    } else {
      tracker_host_ = after_scheme.substr(0, path_start);
      announce_path_ = after_scheme.substr(path_start);
    }
  }

  Responce Client::parse_responce(const std::string &body)
  {
    Responce responce;
    bencode::Value parsed = parser_.parse(body);
    auto dict = std::get< std::map< std::string, bencode::Value > >(parsed.value);
    if (dict.count("failure reason")) {
      const auto &reason = std::get< std::string >(dict.at("failure reason").value);
      throw std::runtime_error("Tracker error: " + reason + '\n');
    }

    responce.interval = std::get< int64_t >(dict.at("interval").value);

    auto peers_value = dict.at("peers");
    responce.peers = extract_peers(peers_value);
    return responce;
  }
}
