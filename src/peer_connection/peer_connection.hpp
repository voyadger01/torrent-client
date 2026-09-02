#ifndef PEER_CONNECTION_HPP
#define PEER_CONNECTION_HPP

#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <boost/asio.hpp>
#include <boost/asio/ip/tcp.hpp>

class PeerConnection: public std::enable_shared_from_this< PeerConnection >
{
private:
  std::string peer_id_;
  std::string remote_peer_id_;
  std::string info_hash_;

  boost::asio::ip::tcp::socket socket_;
  boost::asio::ip::tcp::endpoint endpoint_;

  enum class State { Disconnected, Connecting, Connected, Handshaking, Ready, Error };
  State state_;

  bool choked_;
  bool interested_;
  bool peer_choked_;
  bool peer_interested_;

  std::vector< uint8_t > buffer_;

  std::function< void(const std::vector< bool > &) > on_bitfield_;
  std::function< void(int) > on_have_;
  std::function< void() > on_unchoke_;
  std::function< void() > on_choke_;
  std::function< void(int, int, const std::vector< uint8_t > &) > on_piece_;
  std::function< void() > on_disconnect_;
  std::function< void(const std::string &) > on_error_;

public:
  void start();
  void stop();


};

#endif
