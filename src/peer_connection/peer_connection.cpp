#include "peer_connection/peer_connection.hpp"
#include <limits>
#include <string>
#include <boost/asio/io_context.hpp>
#include "log/logger.hpp"

namespace torrent_client::peer
{
  void Connection::close_socket()
  {
    boost::system::error_code ec;
    if (socket_.is_open()) {
      ec = socket_.close(ec);
      if (ec) {
        log::Logger::warn("Socket close error: " + ec.message());
      }
    }
    state_ = State::Disconnected;
    outgoing_messages_.clear();
    write_in_progress_ = false;
  }

  void Connection::send_handshake()
  {
    state_ = State::Handshaking;

    log::Logger::info("Sending handshake");
    auto handshake = std::make_shared< std::vector< uint8_t > >(make_handshake());
    boost::asio::async_write(socket_, boost::asio::buffer(*handshake),
                             [self = shared_from_this(), handshake](const boost::system::error_code &ec, size_t) {
                               if (!ec) {
                                 log::Logger::info("Handshake sent");
                                 self->read_handshake_response();
                               } else {
                                 log::Logger::error("Handshake send failed: " + ec.message());
                                 self->close_socket();
                                 if (self->on_error_) {
                                   self->on_error_(self->numeric_peer_id_, "");
                                 }
                                 return;
                               }
                             });
  }

  std::vector< uint8_t > Connection::make_handshake()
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

  void Connection::read_handshake_response()
  {
    buffer_.resize(68);
    boost::asio::async_read(socket_, boost::asio::buffer(buffer_),
                            [self = shared_from_this()](const boost::system::error_code &ec, size_t bytes_read) {
                              if (!ec) {
                                if (!self->validate_handshake(self->buffer_, bytes_read)) {
                                  log::Logger::error("Bad handshake peer response");
                                  self->close_socket();
                                  if (self->on_error_) {
                                    self->on_error_(self->numeric_peer_id_, "Invalid peer handshake");
                                  }
                                  return;
                                }
                                self->remote_peer_id_.assign(self->buffer_.begin() + 48, self->buffer_.begin() + 68);
                                self->state_ = State::Ready;
                                if (self->on_ready_) {
                                  self->on_ready_();
                                }
                                self->start_keepalive_timer();
                                self->read_loop();
                              } else {
                                log::Logger::warn("Handshake response from " + self->endpoint_.address().to_string()
                                                  + ":" + std::to_string(self->endpoint_.port())
                                                  + " failed: " + ec.message());
                                self->close_socket();
                                if (self->on_disconnect_) {
                                  self->on_disconnect_();
                                }
                              }
                            });
  }

  bool Connection::validate_handshake(const std::vector< uint8_t > &buf, size_t bytes)
  {
    bool res = bytes == 68;
    res = res && buf.at(0) == 19;
    res = res && (std::string(buf.begin() + 1, buf.begin() + 20) == "BitTorrent protocol");
    res = res && (std::string(buf.begin() + 28, buf.begin() + 48) == info_hash_);
    return res;
  }

  void Connection::start_keepalive_timer()
  {
    keepalive_timer_ = std::make_shared< boost::asio::steady_timer >(io_context_);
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

  void Connection::read_loop()
  {
    if (state_ != State::Ready) {
      return;
    }
    read_length();
  }

  void Connection::process_message(uint8_t message_id, const std::vector< uint8_t > &payload)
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
      log::Logger::warn("Unknown message ID: " + std::to_string(message_id));
    }
  }

  void Connection::handle_choke()
  {
    choked_ = true;
    log::Logger::info("Peer chocked us");
    if (on_choke_) {
      on_choke_();
    }
  }

  void Connection::handle_unchoke()
  {
    choked_ = false;
    log::Logger::info("Peer unchoked us");
    if (on_unchoke_) {
      on_unchoke_();
    }
  }

  void Connection::handle_interested()
  {
    peer_interested_ = true;
    log::Logger::info("Peer is interested in us");
  }

  void Connection::handle_not_interested()
  {
    peer_interested_ = false;
    log::Logger::info("Peer is not interested in us");
  }

  void Connection::handle_have(const std::vector< uint8_t > &payload)
  {
    if (payload.size() != 4) {
      log::Logger::error("Invalid HAVE payload length");
      return;
    }
    uint32_t network_index = 0;
    std::memcpy(&network_index, payload.data(), sizeof(network_index));
    const uint32_t raw_index = ntohl(network_index);
    if (raw_index > static_cast< uint32_t >(std::numeric_limits< int >::max())
        || (total_pieces_ >= 0 && raw_index >= static_cast< uint32_t >(total_pieces_))) {
      log::Logger::warn("Ignoring out-of-range HAVE piece index");
      return;
    }
    const int piece_index = static_cast< int >(raw_index);
    if (bitfield_.size() <= raw_index) {
      bitfield_.resize(static_cast< size_t >(raw_index) + 1, false);
    }
    bitfield_[raw_index] = true;
    log::Logger::info("Peer has piece " + std::to_string(piece_index));
    if (on_have_) {
      on_have_(piece_index);
    }
  }

  void Connection::handle_bitfield(const std::vector< uint8_t > &payload)
  {
    if (total_pieces_ >= 0) {
      const size_t expected_size = (static_cast< size_t >(total_pieces_) + 7) / 8;
      if (payload.size() != expected_size) {
        log::Logger::error("Peer bitfield size does not match torrent piece count");
        if (on_error_) {
          on_error_(numeric_peer_id_, "Invalid peer bitfield size");
        }
        return;
      }
    }
    bitfield_.clear();
    bitfield_.reserve(payload.size() * 8);
    for (uint8_t byte : payload) {
      for (int i = 7; i >= 0; --i) {
        bitfield_.push_back((byte >> i) & 1);
      }
    }
    if (total_pieces_ >= 0 && bitfield_.size() > static_cast< size_t >(total_pieces_)) {
      bitfield_.resize(static_cast< size_t >(total_pieces_));
    }
    int count = static_cast< int >(std::count(bitfield_.begin(), bitfield_.end(), true));
    log::Logger::info("Bitfield received: " + std::to_string(bitfield_.size()) + " pieces, " + std::to_string(count)
                      + " available");
    if (on_bitfield_) {
      on_bitfield_(bitfield_);
    }
  }

  void Connection::handle_request(const std::vector< uint8_t > &)
  {
    log::Logger::info("Ignoring request because no upload implemented");
  }

  void Connection::handle_piece(const std::vector< uint8_t > &payload)
  {
    if (payload.size() < 8) {
      log::Logger::error("Payload too small");
      return;
    }
    int piece_index = 0;
    std::memcpy(&piece_index, payload.data(), 4);
    piece_index = ntohl(piece_index);

    int offset = 0;
    std::memcpy(&offset, payload.data() + 4, 4);
    offset = ntohl(offset);

    std::vector< uint8_t > data(payload.begin() + 8, payload.end());
    log::Logger::info("Received piece " + std::to_string(piece_index) + " offset: " + std::to_string(offset)
                      + " size: " + std::to_string(data.size()));
    if (on_piece_) {
      on_piece_(piece_index, offset, data);
    }
  }

  void Connection::handle_cancel(const std::vector< uint8_t > &)
  {
    log::Logger::info("Ignoring cancel because no upload implemented");
  }

  void Connection::read_length()
  {
    boost::asio::async_read(socket_, boost::asio::buffer(&message_length_, sizeof(message_length_)),
                            [self = shared_from_this()](const boost::system::error_code &ec, size_t) {
                              if (ec) {
                                if (self->on_error_) {
                                  self->on_error_(self->numeric_peer_id_, "");
                                }
                                return;
                              }
                              self->on_length_received();
                            });
  }

  void Connection::on_length_received()
  {
    message_length_ = ntohl(message_length_);
    if (message_length_ > MAX_MESSAGE_LENGTH) {
      log::Logger::error("Peer message exceeds maximum allowed length");
      close_socket();
      if (on_error_) {
        on_error_(numeric_peer_id_, "Peer message too large");
      }
      return;
    }
    if (message_length_ == 0) {
      read_loop();
      return;
    }
    read_message_id();
  }

  void Connection::read_message_id()
  {
    boost::asio::async_read(socket_, boost::asio::buffer(&message_id_, sizeof(message_id_)),
                            [self = shared_from_this()](const boost::system::error_code &ec, size_t) {
                              if (ec) {
                                if (self->on_error_) {
                                  self->on_error_(self->numeric_peer_id_, "");
                                }
                                return;
                              }
                              self->read_payload();
                            });
  }

  void Connection::read_payload()
  {
    buffer_.resize(message_length_ - 1);
    boost::asio::async_read(socket_, boost::asio::buffer(buffer_),
                            [self = shared_from_this()](const boost::system::error_code &ec, size_t) {
                              if (ec) {
                                if (self->on_error_) {
                                  self->on_error_(self->numeric_peer_id_, "");
                                }

                                return;
                              }
                              self->handle_message();
                            });
  }

  void Connection::handle_message()
  {
    process_message(message_id_, buffer_);
    read_loop();
  }

  void Connection::send_message(uint8_t message_id, const std::vector< uint8_t > &payload)
  {
    if (state_ != State::Ready) {
      log::Logger::error("Wrong state for sending message");
      return;
    }
    if (payload.size() >= MAX_MESSAGE_LENGTH) {
      log::Logger::error("Outgoing peer message exceeds maximum allowed length");
      return;
    }

    auto message = std::make_shared< std::vector< uint8_t > >();
    message->reserve(5 + payload.size());
    const uint32_t length = htonl(static_cast< uint32_t >(payload.size() + 1));
    message->insert(message->end(), reinterpret_cast< const uint8_t * >(&length),
                    reinterpret_cast< const uint8_t * >(&length) + 4);
    message->push_back(message_id);
    message->insert(message->end(), payload.begin(), payload.end());
    enqueue_write(message);
  }

  void Connection::enqueue_write(const std::shared_ptr< std::vector< uint8_t > > &message)
  {
    outgoing_messages_.push_back(message);
    if (!write_in_progress_) {
      write_next_message();
    }
  }

  void Connection::write_next_message()
  {
    if (outgoing_messages_.empty() || !socket_.is_open()) {
      write_in_progress_ = false;
      return;
    }
    write_in_progress_ = true;
    const auto message = outgoing_messages_.front();
    boost::asio::async_write(socket_, boost::asio::buffer(*message),
                             [self = shared_from_this(), message](const boost::system::error_code &ec, size_t) {
                               if (!self->outgoing_messages_.empty() && self->outgoing_messages_.front() == message) {
                                 self->outgoing_messages_.pop_front();
                               }
                               self->write_in_progress_ = false;
                               if (ec) {
                                 log::Logger::error("Peer message write failed: " + ec.message());
                                 self->close_socket();
                                 if (self->on_disconnect_) {
                                   self->on_disconnect_();
                                 }
                                 return;
                               }
                               self->write_next_message();
                             });
  }

  Connection::Connection(boost::asio::io_context &io_context, const tracker::Peer &peer, const std::string &info_hash,
                         int numeric_peer_id, const std::string &peer_id, int total_pieces):
    io_context_(io_context),
    peer_id_(peer_id),
    info_hash_(info_hash),
    total_pieces_(total_pieces),
    socket_(io_context),
    state_(State::Disconnected),
    choked_(true),
    interested_(false),
    peer_choked_(true),
    peer_interested_(false),
    numeric_peer_id_(numeric_peer_id)
  {
    if (info_hash_.size() != 20 || peer_id_.size() != 20) {
      throw std::invalid_argument("Info hash and peer ID must contain exactly 20 bytes");
    }
    boost::system::error_code ec;
    auto address = boost::asio::ip::make_address(peer.ip, ec);
    if (ec) {
      throw std::runtime_error("Invalid IP address: " + peer.ip);
    }
    endpoint_ = boost::asio::ip::tcp::endpoint(address, peer.port);
    log::Logger::debug("Connection created for " + peer.ip + ":" + std::to_string(peer.port));
  }

  void Connection::start()
  {
    if (state_ != State::Disconnected) {
      log::Logger::error("start() called in wrong state");
      return;
    }
    state_ = State::Connecting;
    log::Logger::info("Starting connection to " + endpoint_.address().to_string() + ":"
                      + std::to_string(endpoint_.port()));
    socket_.async_connect(endpoint_, [self = shared_from_this()](const boost::system::error_code &ec) {
      if (!ec) {
        log::Logger::info("Connected to peer");
        self->state_ = State::Connected;
        self->send_handshake();
      } else {
        log::Logger::error("Connection failed: " + ec.message());
        self->close_socket();
        if (self->on_disconnect_) {
          self->on_disconnect_();
        }
      }
    });
  }

  void Connection::stop()
  {
    log::Logger::info("Stopping connection");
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

  void Connection::send_interested()
  {
    if (state_ != State::Ready) {
      log::Logger::error("Wrong state for interested");
      return;
    }
    interested_ = true;
    send_message(2, std::vector< uint8_t >{});
  }

  void Connection::send_not_interested()
  {
    if (state_ != State::Ready) {
      log::Logger::error("Wrong state for interested");
      return;
    }
    interested_ = false;
    send_message(3, std::vector< uint8_t >{});
  }

  void Connection::request_block(int piece_index, int offset, int length)
  {
    if (state_ != State::Ready) {
      log::Logger::error("Wrong state for interested");
      return;
    }
    if (choked_) {
      log::Logger::error("Cannot request block while chocked");
      return;
    }
    std::vector< uint8_t > payload(12);
    uint32_t idx = htonl(static_cast< uint32_t >(piece_index));
    std::memcpy(payload.data(), &idx, 4);

    uint32_t off = htonl(static_cast< uint32_t >(offset));
    std::memcpy(payload.data() + 4, &off, 4);

    uint32_t len = htonl(static_cast< uint32_t >(length));
    std::memcpy(payload.data() + 8, &len, 4);
    send_message(6, payload);
    log::Logger::info("Requested piece " + std::to_string(piece_index) + " offset " + std::to_string(offset)
                      + " length " + std::to_string(length));
  }

  void Connection::cancel_request(int piece_index, int offset, int length)
  {
    if (state_ != State::Ready) {
      log::Logger::error("Wrong state for cancel");
      return;
    }
    std::vector< uint8_t > payload(12);
    uint32_t idx = htonl(static_cast< uint32_t >(piece_index));
    std::memcpy(payload.data(), &idx, 4);

    uint32_t off = htonl(static_cast< uint32_t >(offset));
    std::memcpy(payload.data() + 4, &off, 4);

    uint32_t len = htonl(static_cast< uint32_t >(length));
    std::memcpy(payload.data() + 8, &len, 4);
    send_message(8, payload);
    log::Logger::info("Cancel request piece " + std::to_string(piece_index) + " offset " + std::to_string(offset));
  }

  void Connection::send_keepalive()
  {
    if (state_ != State::Ready) {
      return;
    }
    auto zero = std::make_shared< std::vector< uint8_t > >(4, 0);
    enqueue_write(zero);
  }

  bool Connection::is_peer_interested() const
  {
    return peer_interested_;
  }

  bool Connection::is_choked() const
  {
    return choked_;
  }

  bool Connection::has_piece(int piece_index) const
  {
    return piece_index >= 0 && piece_index < static_cast< int >(bitfield_.size()) && bitfield_[piece_index];
  }

  std::vector< bool > Connection::get_bitfield() const
  {
    return bitfield_;
  }

  std::string Connection::get_remote_peer_id() const
  {
    return remote_peer_id_;
  }

  void Connection::set_on_bitfield(std::function< void(const std::vector< bool > &) > callback)
  {
    on_bitfield_ = std::move(callback);
  }

  void Connection::set_on_have(std::function< void(int) > callback)
  {
    on_have_ = std::move(callback);
  }

  void Connection::set_on_unchoke(std::function< void() > callback)
  {
    on_unchoke_ = std::move(callback);
  }

  void Connection::set_on_choke(std::function< void() > callback)
  {
    on_choke_ = std::move(callback);
  }

  void Connection::set_on_piece(std::function< void(int, int, const std::vector< uint8_t > &) > callback)
  {
    on_piece_ = std::move(callback);
  }

  void Connection::set_on_ready(std::function< void() > callback)
  {
    on_ready_ = std::move(callback);
  }

  void Connection::set_on_disconnect(std::function< void() > callback)
  {
    on_disconnect_ = std::move(callback);
  }

  void Connection::set_on_error(std::function< void(int, const std::string &) > callback)
  {
    on_error_ = std::move(callback);
  }

  Connection::~Connection()
  {
    close_socket();
  }
}
