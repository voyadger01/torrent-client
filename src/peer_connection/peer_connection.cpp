#include "peer_connection.hpp"
#include <stdexcept>
#include <string>
#include <boost/asio/ip/address.hpp>
#include <boost/system/detail/error_code.hpp>
#include "log/logger.hpp"

PeerConnection::PeerConnection(boost::asio::io_context &io_context, const Peer &peer, const std::string &info_hash,
                               const std::string &peer_id):
  peer_id_(peer_id),
  info_hash_(info_hash),
  socket_(io_context),
  state_(State::Disconnected),
  choked_(true),
  interested_(false),
  peer_choked_(true),
  peer_interested_(false)
{
  boost::system::error_code ec;
  auto address = boost::asio::ip::make_address(peer.ip);
  if (ec) {
    throw std::runtime_error("Invalid IP address: " + peer.ip);
  }
  endpoint_ = boost::asio::ip::tcp::endpoint(address, peer.port);
  Logger::debug("PeerConnection created for " + peer.ip + ":" + std::to_string(peer.port));
}

PeerConnection::~PeerConnection()
{
  close_socket();
}

void PeerConnection::start()
{
  if (state_ != State::Disconnected) {
    Logger::error("start() called in wrong state");
    return;
  }
  state_ = State::Connecting;
  Logger::info("Starting connection to " + endpoint_.address().to_string() + ":" + std::to_string(endpoint_.port()));
  socket_.async_connect(endpoint_, [self = shared_from_this()](const boost::system::error_code &ec) {
    if (!ec) {
      Logger::info("Connected to peer");
      self->state_ = State::Connected;
      self->send_handshake();
    } else {
      Logger::error("Connection failed");
      self->close_socket();
      if (self->on_disconnect_) {
        self->on_disconnect_();
      }
    }
  });
}


