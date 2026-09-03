#include "peer_connection.hpp"
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <boost/asio/buffer.hpp>
#include <boost/asio/error.hpp>
#include <boost/asio/ip/address.hpp>
#include <boost/asio/read.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/write.hpp>
#include <boost/system/detail/error_code.hpp>
#include <netinet/in.h>
#include <sys/stat.h>
#include <sys/types.h>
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
      Logger::error("Connection failed: " + ec.message());
      self->close_socket();
      if (self->on_disconnect_) {
        self->on_disconnect_();
      }
    }
  });
}

void PeerConnection::set_on_bitfield(std::function< void(const std::vector< bool > &) > callback)
{
  on_bitfield_ = std::move(callback);
}

void PeerConnection::set_on_have(std::function< void(int) > callback)
{
  on_have_ = std::move(callback);
}

void PeerConnection::set_on_unchoke(std::function< void() > callback)
{
  on_unchoke_ = std::move(callback);
}

void PeerConnection::set_on_choke(std::function< void() > callback)
{
  on_choke_ = std::move(callback);
}

void PeerConnection::set_on_piece(std::function< void(int, int, const std::vector< uint8_t > &) > callback)
{
  on_piece_ = std::move(callback);
}

void PeerConnection::set_on_disconnect(std::function< void() > callback)
{
  on_disconnect_ = std::move(callback);
}

void PeerConnection::set_on_error(std::function< void() > callback)
{
  on_error_ = std::move(callback);
}

void PeerConnection::send_handshake()
{
  state_ = State::Handshaking;

  Logger::info("Sending handshake");
  std::vector< uint8_t > handshake = make_handshake();
  boost::asio::async_write(socket_, boost::asio::buffer(handshake),
                           [self = shared_from_this()](const boost::system::error_code &ec, size_t) {
                             if (!ec) {
                               Logger::info("Handshake sent");
                               self->read_handshake_response();
                             } else {
                               Logger::error("Handshake send failed: " + ec.message());
                               self->close_socket();
                               if (self->on_error_) {
                                 self->on_error_();
                               }
                               return;
                             }
                           });
}

std::vector< uint8_t > PeerConnection::make_handshake()
{
  std::vector< uint8_t > handshake;
  handshake.reserve(68);
  handshake.push_back(19);
  const char *protocol = "BitTorrent protocol";
  handshake.insert(handshake.end(), protocol, protocol + 19);
  handshake.insert(handshake.end(), 8, 0);
  handshake.insert(handshake.end(), info_hash_.begin(), info_hash_.end());
  handshake.insert(handshake.end(), peer_id_.begin(), peer_id_.end());
  return handshake;
}

bool PeerConnection::validate_handshake(const std::vector< uint8_t > &buf, size_t bytes)
{
  bool res = bytes == 68;
  res = res && buf.at(0) == 19;
  res = res && (std::string(buf.begin() + 1, buf.begin() + 20) == "BitTorrent protocol");
  res = res && (std::string(buf.begin() + 28, buf.begin() + 48) == info_hash_);
  return res;
}

void PeerConnection::read_handshake_response()
{
  buffer_.resize(68);
  boost::asio::async_read(socket_, boost::asio::buffer(buffer_),
                          [self = shared_from_this()](const boost::system::error_code &ec, size_t bytes_read) {
                            if (!ec) {
                              if (!self->validate_handshake(self->buffer_, bytes_read)) {
                                Logger::error("Bad handshake peer response");
                                if (self->on_error_) {
                                  self->on_error_();
                                }
                              }
                              self->state_ = State::Ready;
                              self->start_keepalive_timer();
                              self->read_loop();
                            } else {
                              Logger::error("Handshake read failure: " + ec.message());
                              self->close_socket();
                              if (self->on_disconnect_) {
                                self->on_disconnect_();
                              }
                            }
                          });
}

void PeerConnection::start_keepalive_timer()
{
  keepalive_timer_ = std::make_shared< boost::asio::steady_timer >(socket_.get_executor().context());
  if (state_ != State::Ready) {
    return;
  }
  keepalive_timer_->expires_after(std::chrono::minutes(2));
  keepalive_timer_->async_wait([self = shared_from_this()](const boost::system::error_code &ec) {
    if (!ec && self->state_ == State::Ready) {
      self->send_keepalive();
      self->start_keepalive_timer();
    }
  });
}

void PeerConnection::send_keepalive()
{
  if (state_ != State::Ready) {
    return;
  }
  uint32_t zero = 0;
  boost::asio::async_write(socket_, boost::asio::buffer(&zero, sizeof(zero)),
                           [self = shared_from_this()](const boost::system::error_code &ec, size_t) {
                             if (ec) {
                               Logger::error("Keepalive failed: " + ec.message());
                               self->close_socket();
                               if (self->on_disconnect_) {
                                 self->on_disconnect_();
                               } else {
                                 Logger::debug("Keepalive sent");
                               }
                             }
                           });
}

void PeerConnection::read_loop()
{
  if (state_ != State::Ready) {
    return;
  }
  read_length();
}

void PeerConnection::read_length()
{
  boost::asio::async_read(socket_, boost::asio::buffer(&message_length_, sizeof(message_length_)),
                          [self = shared_from_this()](const boost::system::error_code &ec, size_t) {
                            if (ec) {
                              self->handle_read_error(ec);
                              if (self->on_error_) {
                                self->on_error_();
                              }
                              return;
                            }
                            self->on_length_received();
                          });
}

void PeerConnection::on_length_received()
{
  message_length_ = ntohl(message_length_);
  if (message_length_ == 0) {
    read_loop();
    return;
  }
  read_message_id();
}

void PeerConnection::read_message_id()
{
  boost::asio::async_read(socket_, boost::asio::buffer(&message_id_, sizeof(message_id_)),
                          [self = shared_from_this()](const boost::system::error_code &ec, size_t) {
                            if (ec) {
                              self->handle_read_error(ec);
                              if (self->on_error_) {
                                self->on_error_();
                              }
                              return;
                            }
                            self->read_payload();
                          });
}

void PeerConnection::read_payload()
{
  buffer_.resize(message_length_ - 1);
  boost::asio::async_read(socket_, boost::asio::buffer(buffer_),
                          [self = shared_from_this()](const boost::system::error_code &ec, size_t) {
                            if (ec) {
                              self->handle_read_error(ec);
                              if (self->on_error_) {
                                self->on_error_();
                              }

                              return;
                            }
                            self->handle_message();
                          });
}

void PeerConnection::handle_message()
{
  process_message(message_id_, buffer_);
  read_loop();
}

void PeerConnection::process_message(uint8_t message_id, const std::vector< uint8_t > &payload)
{
  switch (message_id) {
  case 0:
    handle_choke();
    break;
  case 1:
    handle_unchoke();
    break;
  case 2:
    handle_interested();
    break;
  case 3:
    handle_not_interested();
    break;
  case 4:
    handle_have(payload);
    break;
  case 5:
    handle_bitfield(payload);
    break;
  case 6:
    handle_request(payload);
    break;
  case 7:
    handle_piece(payload);
    break;
  case 8:
    handle_cancel(payload);
    break;
  default:
    Logger::warn("Unknown message ID: " + std::to_string(message_id));
  }
}

void PeerConnection::handle_unchoke()
{
  choked_ = false;
  Logger::info("Peer unchoked us");
  if (on_unchoke_) {
    on_unchoke_();
  }
}

void PeerConnection::handle_choke()
{
  choked_ = true;
  Logger::info("Peer chocked us");
  if (on_choke_) {
    on_choke_();
  }
}

void PeerConnection::handle_interested()
{
  peer_interested_ = true;
  Logger::info("Peer is interested in us");
}

void PeerConnection::handle_not_interested()
{
  peer_interested_ = false;
  Logger::info("Peer is not interested in us");
}

void PeerConnection::handle_have(const std::vector< uint8_t > &payload)
{
  if (payload.size() < 4) {
    Logger::error("Payload too small");
    return;
  }
  int piece_index = 0;
  std::memcpy(&piece_index, payload.data(), 4);
  piece_index = ntohl(piece_index);
  if (piece_index >= static_cast< int >(bitfield_.size())) {
    bitfield_.resize(piece_index, false);
  }
  bitfield_[piece_index] = true;
  Logger::info("Peer has piece " + std::to_string(piece_index));
  if (on_have_) {
    on_have_(piece_index);
  }
}

void PeerConnection::handle_request(const std::vector< uint8_t > &)
{
  Logger::info("Ignoring request because no upload implemented");
}

void PeerConnection::handle_piece(const std::vector< uint8_t > &payload)
{
  if (payload.size() < 8) {
    Logger::error("Payload too small");
    return;
  }
  int piece_index = 0;
  std::memcpy(&piece_index, payload.data(), 4);
  piece_index = ntohl(piece_index);

  int offset = 0;
  std::memcpy(&offset, payload.data() + 4, 4);
  offset = ntohl(offset);

  std::vector< uint8_t > data(payload.begin() + 8, payload.end());
  Logger::info("Received piece " + std::to_string(piece_index) + " offset: " + std::to_string(offset)
               + " size: " + std::to_string(data.size()));
  if (on_piece_) {
    on_piece_(piece_index, offset, data);
  }
}

void PeerConnection::handle_cancel(const std::vector< uint8_t > &)
{
  Logger::info("Ignoring cancel because no upload implemented");
}

void PeerConnection::handle_bitfield(const std::vector< uint8_t > &payload)
{
  bitfield_.clear();
  bitfield_.reserve(payload.size() * 8);
  for (uint8_t byte : payload) {
    for (int i = 7; i >= 0; --i) {
      bitfield_.push_back((byte >> i) & 1);
    }
  }
  int count = std::count(bitfield_.begin(), bitfield_.end(), true);
  Logger::info("Bitfield received: " + std::to_string(bitfield_.size()) + " pieces, " + std::to_string(count)
               + " available");
  if (on_bitfield_) {
    on_bitfield_(bitfield_);
  }
}

void PeerConnection::close_socket()
{
  boost::system::error_code ec;
  if (socket_.is_open()) {
    ec = socket_.close(ec);
    if (ec) {
      Logger::warn("Socket close error: " + ec.message());
    }
  }
  state_ = State::Disconnected;
}

std::string PeerConnection::get_remote_peer_id() const
{
  return remote_peer_id_;
}

std::vector< bool > PeerConnection::get_bitfield() const
{
  return bitfield_;
}

bool PeerConnection::has_piece(int piece_index) const
{
  return piece_index >= 0 && piece_index < static_cast< int >(bitfield_.size()) && bitfield_[piece_index];
}

bool PeerConnection::is_choked() const
{
  return choked_;
}

bool PeerConnection::is_peer_interested() const
{
  return peer_interested_;
}

void PeerConnection::stop()
{
  Logger::info("Stopping connection");
  if (keepalive_timer_) {
    keepalive_timer_->cancel();
    keepalive_timer_.reset();
  }

  close_socket();
  state_ = State::Disconnected;
  if (on_disconnect_) {
    on_disconnect_();
  }
}

void PeerConnection::send_message(uint8_t message_id, const std::vector< uint8_t > &payload)
{
  if (state_ != State::Ready) {
    Logger::error("Wrong state for sending message");
    return;
  }

  std::vector< uint8_t > message;
  message.reserve(5 + payload.size());
  uint32_t length = htonl(payload.size() + 1);
  message.insert(message.end(), reinterpret_cast< const uint8_t * >(&length),
                 reinterpret_cast< const uint8_t * >(&length) + 4);
  message.push_back(message_id);
  message.insert(message.end(), payload.begin(), payload.end());

  boost::asio::async_write(socket_, boost::asio::buffer(message),
                           [self = shared_from_this(), message_id](const boost::system::error_code &ec, size_t) {
                             if (ec) {
                               Logger::error("Send message " + std::to_string(message_id) + "failed: " + ec.message());
                               self->close_socket();
                               if (self->on_disconnect_) {
                                 self->on_disconnect_();
                               }
                             }
                           });
}

void PeerConnection::send_interested()
{
  if (state_ != State::Ready) {
    Logger::error("Wrong state for interested");
    return;
  }
  interested_ = true;
  send_message(2, std::vector< uint8_t >{});
}

void PeerConnection::send_not_interested()
{
  if (state_ != State::Ready) {
    Logger::error("Wrong state for interested");
    return;
  }
  interested_ = false;
  send_message(2, std::vector< uint8_t >{});
}

void PeerConnection::request_block(int piece_index, int offset, int length) // вынести логику
{
  if (state_ != State::Ready) {
    Logger::error("Wrong state for interested");
    return;
  }
  if (choked_) {
    Logger::error("Cannot request block while chocked");
    return;
  }
  std::vector< uint8_t > payload(12);
  uint32_t idx = ntohl(piece_index);
  std::memcpy(payload.data(), &idx, 4);

  uint32_t off = ntohl(offset);
  std::memcpy(payload.data() + 4, &off, 4);

  uint32_t len = ntohl(length);
  std::memcpy(payload.data() + 8, &length, 4);
  send_message(6, payload);
  Logger::info("Requested piece " + std::to_string(piece_index) + " offset " + std::to_string(offset) + " length " + std::to_string(length));
}

void PeerConnection::cancel_request(int piece_index, int offset, int length)
{
  if (state_ != State::Ready) {
    Logger::error("Wrong state for cancel");
    return;
  }
  std::vector< uint8_t > payload(12);
  uint32_t idx = ntohl(piece_index);
  std::memcpy(payload.data(), &idx, 4);

  uint32_t off = ntohl(offset);
  std::memcpy(payload.data() + 4, &off, 4);

  uint32_t len = ntohl(length);
  std::memcpy(payload.data() + 8, &length, 4);
  send_message(6, payload);
  Logger::info("Cancel request piece " + std::to_string(piece_index) + " offset " + std::to_string(offset));

}
