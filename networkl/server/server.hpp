#pragma once
#include <iostream>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include "networkl/serializationlayer/message.hpp"
#include <poll.h>
#include <unistd.h>
#include "player/playerState.hpp"
#include <random>
#include <algorithm>
#include <fcntl.h>


struct ServerConstrains {
    static constexpr size_t MAX_TEMP_BUFFER_MEM = 512;
    static constexpr size_t MAX_FRAME_SIZE = 512;
};

struct clientConnection {
    int skt_fd;
    unsigned int cl_id;
    unsigned int pfd_index;
    std::vector<Message> pending_input_flags;
    std::vector<std::uint8_t> temp_buffer;
    std::size_t read_pos;
};

enum class ConnectionStatus {
    OK,
    Left,
    Disconnected,
    ClosedPacketTooLarge,
    ClosedSendError
};

class Server {
private:
    int player_id_counter = 0;
    int listening_socket;
    int sent_res = 1;
    int server_loop = 1;
    int bytes_processed;
    ConnectionStatus connection_status = ConnectionStatus::OK;

    int speed = 6;
    unsigned int next_client_id = 1;
    std::vector<int> player_id_list;
    std::unordered_map<unsigned int, std::vector<Message>> playerinput_flag_list;
    std::vector<std::vector<std::uint8_t>> buffer;
    std::vector<std::vector<std::uint8_t>> receive_buffer;
    std::vector<playerState> player_states;

    std::vector<clientConnection> clients;
    std::vector<pollfd> pollfds;
    pollfd listening_pfd;

public:
    int run(std::uint16_t port);
    std::vector<std::vector<uint8_t>> recv_all(int& scket, std::vector<uint8_t>& temp_buffer, std::size_t& read_pos, int timeout);
    ssize_t send_all(int socket, const Message& msg);
    int poll_recv_events();
    int update_states();
    int broadcast_game_state();
    void print_frames(std::vector<std::vector<std::uint8_t>> frames);

    //returns connected file descriptor not listening socket.
    int initialize_server(std::uint16_t port);
    void close_sockets(int listening_socket, int connected_socket);
    void handle_playerstate(Message& msg, playerState& p_state);
    int send_playerstate_to_client(const unsigned int& client_socket, playerState pstate);
    int send_playersnapshot_to_client(const unsigned int& client_socket, std::vector<playerState>& pstates);
    void serialize_playerinput_to_playerstate();
    ssize_t send_playeridtoclient(const unsigned int& client_socket, const int& client_id);
    //converts received bytes from the tcp stream to message object.
    std::vector<Message> crbs_to_msg(const std::vector<std::vector<uint8_t>>& frames_buffer);
    void remove_client(uint32_t cl_index);
};

