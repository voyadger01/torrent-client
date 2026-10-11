#ifndef PEER_CONNECTION_HPP
#define PEER_CONNECTION_HPP

#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>
#include <boost/asio.hpp>
#include "tracker/peer.hpp"
#include "tracker/peer_utils.hpp"

namespace torrent_client::peer
{

  class Connection: public std::enable_shared_from_this< Connection >
  {
  private:
    boost::asio::io_context &io_context_;
    std::string peer_id_;
    std::string remote_peer_id_;
    std::string info_hash_;
    int total_pieces_;

    boost::asio::ip::tcp::socket socket_;
    boost::asio::ip::tcp::endpoint endpoint_;

    enum class State { Disconnected, Connecting, Connected, Handshaking, Ready, Error };
    static constexpr uint32_t MAX_MESSAGE_LENGTH = 16 * 1024 * 1024;
    State state_;

    bool choked_;
    bool interested_;
    bool peer_choked_;
    bool peer_interested_;

    std::vector< uint8_t > buffer_;
    uint32_t message_length_;
    uint8_t message_id_;
    int numeric_peer_id_;
    std::shared_ptr< boost::asio::steady_timer > keepalive_timer_;
    std::deque< std::shared_ptr< std::vector< uint8_t > > > outgoing_messages_;
    bool write_in_progress_ = false;
    std::vector< bool > bitfield_;

    std::function< void(const std::vector< bool > &) > on_bitfield_;
    std::function< void(int) > on_have_;
    std::function< void() > on_unchoke_;
    std::function< void() > on_choke_;
    std::function< void(int, int, const std::vector< uint8_t > &) > on_piece_;
    std::function< void() > on_ready_;
    std::function< void() > on_disconnect_;
    std::function< void(int, const std::string &) > on_error_;

    void close_socket();

    void send_handshake();
    std::vector< uint8_t > make_handshake();
    void read_handshake_response();
    bool validate_handshake(const std::vector< uint8_t > &buf, size_t bytes);
    void start_keepalive_timer();
    void read_loop();
    void process_message(uint8_t message_id_, const std::vector< uint8_t > &payload);

    void handle_choke();
    void handle_unchoke();
    void handle_interested();
    void handle_not_interested();
    void handle_have(const std::vector< uint8_t > &);
    void handle_bitfield(const std::vector< uint8_t > &);
    void handle_request(const std::vector< uint8_t > &);
    void handle_piece(const std::vector< uint8_t > &);
    void handle_cancel(const std::vector< uint8_t > &);

    void read_length();
    void on_length_received();
    void read_message_id();
    void read_payload();
    void handle_message();

    void send_message(uint8_t message_id, const std::vector< uint8_t > &payload);
    void enqueue_write(const std::shared_ptr< std::vector< uint8_t > > &message);
    void write_next_message();

  public:
    Connection(boost::asio::io_context &io_context, const tracker::Peer &peer, const std::string &info_hash,
               int numeric_peer_id, const std::string &peer_id = tracker::utils::generate_peer_id(),
               int total_pieces = -1);
    void start();
    void stop();

    void send_interested();
    void send_not_interested();
    void request_block(int piece_index, int offset, int length);
    void cancel_request(int piece_index, int offset, int length);
    void send_keepalive();

    bool is_peer_interested() const;
    bool is_choked() const;
    bool has_piece(int piece_index) const;
    std::vector< bool > get_bitfield() const;
    std::string get_remote_peer_id() const;

    void set_on_bitfield(std::function< void(const std::vector< bool > &) > callback);
    void set_on_have(std::function< void(int piece_index) > callback);
    void set_on_unchoke(std::function< void() > callback);
    void set_on_choke(std::function< void() > callback);
    void set_on_piece(std::function< void(int piece_index, int offset, const std::vector< uint8_t > &data) > callback);
    void set_on_ready(std::function< void() > callback);
    void set_on_disconnect(std::function< void() > callback);
    void set_on_error(std::function< void(int, const std::string &) >);
    ~Connection();
  };

}
#endif
