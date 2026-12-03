#include "server.hpp"

int Server::run(std::uint16_t port) {
    bool running = 1;


    listening_socket = this->initialize_server(port);

    listening_pfd.events = POLLIN;
    listening_pfd.fd = listening_socket;
    pollfds.push_back(listening_pfd);

    while (running) {
        poll_recv_events();
        update_states();
        broadcast_game_state();
    }
    return 0;
    std::cout << server_loop << std::endl;
}

int Server::update_states() {
    for (auto& client : clients) {

        auto it = std::find_if(player_states.begin(), player_states.end(), [&](const playerState& player_state) {
            return player_state.id == client.cl_id;
            });

        if (it != player_states.end()) {
            position& prev_char_pos = it->get_player_position();
            std::cout << "player id " << client.cl_id << " player pos x: " << prev_char_pos.x << " y: " << prev_char_pos.y << std::endl;
            //std::cout << "receiving bytes successfull, received bytes: " << bytes_processed << " received movement flag: " << std::bitset<8>(playerinput_flag_list.at(p_state.id).data().at(5)) << std::endl;

            std::cout << "player input flag list size = " << playerinput_flag_list.size() << std::endl;
            //for all inputs

            std::cout << "pending input flags = " << client.pending_input_flags.size() << std::endl;
            for (auto& pending_input_flag : client.pending_input_flags) {
                handle_playerstate(pending_input_flag, *it);
            }
            client.pending_input_flags.clear();

        }

    }

    return 1;
}

int Server::broadcast_game_state() {

    for (const auto& client : clients) {
        sent_res = send_playersnapshot_to_client(client.skt_fd, player_states);
    }

    if (sent_res > 0) {
        std::cout << "sending playerstate is successfull, sent bytes: " << sent_res << std::endl;
    }

    return 1;
}

int Server::poll_recv_events() {

    int ret = poll(pollfds.data(), pollfds.size(), -1);

    if (ret < 0)
        return -1;

    //new client making a connection
    if (pollfds[0].revents & POLLIN) {
        sockaddr_storage their_addr;
        socklen_t their_size = sizeof(their_addr);
        int new_fd = accept(listening_socket, reinterpret_cast<sockaddr*>(&their_addr), &their_size);

        if (new_fd >= 0) {
            int flags = fcntl(new_fd, F_GETFL, 0);
            if (flags != -1) {
                fcntl(new_fd, F_SETFL, flags | O_NONBLOCK);
            }

            clientConnection cc{
           .skt_fd = new_fd,
           .cl_id = next_client_id++,
           .pfd_index = 0,
           .pending_input_flags = {},
           .temp_buffer = {},
           .read_pos = 0
            };

            cc.temp_buffer.resize(512);

            float x = rand() % 100;
            float y = rand() % 100;

            playerState t_pstate({ cc.cl_id, x,y });
            player_states.push_back(t_pstate);

            pollfd cl_pfd{};
            cl_pfd.events = POLLIN;
            cl_pfd.fd = new_fd;
            cc.pfd_index = pollfds.size();

            pollfds.push_back(cl_pfd);
            clients.push_back(cc);

            //sending snapshots to new connection client.
            send_playeridtoclient(new_fd, cc.cl_id);
            send_playersnapshot_to_client(new_fd, player_states);

            // sending new client's snapshots to existing clients.
            for (size_t i = 0; i < clients.size() - 1; i++) {
                send_playeridtoclient(clients[i].skt_fd, cc.cl_id);
            }

            std::cout << "client #" << cc.cl_id << " has joined the game!\n";
        }
    }

    for (size_t i = 0; i < clients.size();) {
        auto& client = clients[i];

        std::cout << "client pfd indx = " << client.pfd_index << std::endl;
        std::cout << "polfds size = " << pollfds.size() << std::endl;
        if (pollfds.at(client.pfd_index).revents & (POLLIN | POLLERR | POLLHUP)) {

            receive_buffer = recv_all(client.skt_fd, client.temp_buffer, client.read_pos, 0);

            if (connection_status == ConnectionStatus::OK) {

                auto msgs = crbs_to_msg(receive_buffer);

                client.pending_input_flags.insert(client.pending_input_flags.end(),
                    std::make_move_iterator(msgs.begin()),
                    std::make_move_iterator(msgs.end()));

                std::cout << "input from fd=" << client.skt_fd
                    << " player_id=" << client.cl_id
                    << '\n';

            }

            else if (connection_status == ConnectionStatus::Left) {
                std::cout << "client #" << client.cl_id << " has left the game!" << std::endl;
                remove_client(i);
                continue;
            }

            else if (connection_status == ConnectionStatus::Disconnected) {
                std::cout << "client #" << client.cl_id << " has been disconnected from the game!" << std::endl;
                remove_client(i);
                continue;
            }

            else if (connection_status == ConnectionStatus::ClosedPacketTooLarge) {
                std::cout << "client #" << client.cl_id << " connection has been closed!" << std::endl;
                remove_client(i);
                continue;
            }
        }
        i++;
    }

    return 1;
}


std::vector<std::vector<uint8_t>> Server::recv_all(int& scket, std::vector<uint8_t>& temp_buffer, std::size_t& read_pos, int timeout) {
    std::vector<std::vector<uint8_t>> frames;
    std::vector<uint8_t> frame;
    PacketReader pr(temp_buffer);

    while (true) {

        int received = recv(scket, temp_buffer.data() + read_pos, 512 - read_pos, timeout);

        //in order not to overwrite the 0.5 frame in 1.5 frame and etc.
        if (received > 0)
            read_pos += received;


        //what if i takes bytes in range 0-3. program will be looped forever.
        while (read_pos >= 4) {
            //payload + sizeof(length) + sizeof(type) + sizeof(count) it should be.
            size_t frame_length = (pr.read_uint32_at(0) + 4 + 1);

            if (frame_length > ServerConstrains::MAX_FRAME_SIZE) {
                connection_status = ConnectionStatus::ClosedPacketTooLarge;
                return frames;
            }

            if (read_pos < frame_length)
                break;

            if (read_pos >= frame_length) {
                frame.insert(frame.begin(), temp_buffer.begin(), temp_buffer.begin() + frame_length);
                temp_buffer.erase(temp_buffer.begin(), temp_buffer.begin() + frame_length);
                temp_buffer.resize(temp_buffer.size() + frame_length);
                read_pos -= frame_length;
            }

            if (frame.size() == frame_length) {
                frames.push_back(frame);
                frame.clear();
            }

        }

        if (received == 0) {
            //std::cout << "frame bitti mk gelmiyo dahaaaa " << std::endl;
            connection_status = ConnectionStatus::Left;
            break;
        }
        else if (received < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                connection_status = ConnectionStatus::OK;
                break;
            }
            if (errno == EINTR)
                continue;

            connection_status = ConnectionStatus::Disconnected;
            break;
        }

        //std::cout << "received bytes = " << total_received_bytes << " remaining bytes = " << bytes_to_receive << std::endl;  

    }

    return frames;
}

ssize_t Server::send_playeridtoclient(const unsigned int& client_socket, const int& client_id) {

    std::vector<uint8_t> id_buffer;
    Message pi_msg(messageType::playerID);

    pi_msg.write(static_cast<uint8_t>(client_id));
    pi_msg.finalize();

    return send_all(client_socket, pi_msg);
}


ssize_t Server::send_all(int socket, const Message& msg) {
    ssize_t bytes_to_send = msg.data().size();

    const std::vector<std::uint8_t>& buffer = msg.data();

    ssize_t total_bytes_sent = 0;

    while (total_bytes_sent < bytes_to_send) {

        ssize_t bytes_sent = send(socket, buffer.data() + total_bytes_sent, bytes_to_send - total_bytes_sent, MSG_NOSIGNAL);

        if (bytes_sent == -1) {
            if (errno == EPIPE) {
                std::cout << "send error" << std::endl;
                close(socket);
                return -1;
            }
            perror("sent");
            return -1;
        }

        total_bytes_sent += bytes_sent;
    }

    return total_bytes_sent;
}

void Server::print_frames(std::vector<std::vector<std::uint8_t>> frames) {
    for (size_t i = 0; i < frames.size(); i++) {
        std::cout << "reading frame #" << i << " was successfull." << std::endl;
        for (size_t j = 0; j < frames[i].size(); j++) {
            std::cout << std::hex << static_cast<int>(frames[i][j]);
            if (i < frames[i].size() - 1)
                std::cout << ", ";
        }

        std::cout << std::endl;
    }
}

void Server::handle_playerstate(Message& msg, playerState& p_state) {

    std::uint8_t movementflag = msg.readpi().inputflag;

    //std::cout << "readed movementflag at calculate_char_pos: " << std::bitset<8>(movementflag) << std::endl;


    for (int i = 0; i < 5; i++) {
        // 00011111 shiftwasd 
        std::uint8_t bit_i = movementflag & (1 << i);
        //std::cout << "movementflag in for: " << std::bitset<8>(movementflag) << std::endl;
        //std::cout << "bit_i = " << std::bitset<8>(bit_i) << std::endl;
        //std::cout << "i = " << i << std::endl;
        //fkn compiler says == has high precedence than & okay i already want to do == first fkn keeps giving warning
        if ((i == 4) << i & bit_i)
            speed = 10;
        if ((i == 0) << i & bit_i) {
            //std::cout << " d is working " << std::endl;
            p_state.playerpos.x += speed;
        }
        if ((i == 1) << i & bit_i) {
            //std::cout << "s is working " << std::endl;
            p_state.playerpos.y += speed;
            //std::cout << "pos : " << pos.y << std::endl;
        }
        if ((i == 2) << i & bit_i)
            p_state.playerpos.x -= speed;
        if ((i == 3) << i & bit_i)
            p_state.playerpos.y -= speed;
    }

    // ahahah what a fking bug was mate. i was checking the indexes to determine what to do for each bit
    // and check if the bit_i was 1 so the flag was sent AND i equal to index in order to do correct calculation
    // but the ampersand actually compares all the bits of lvalue and right value.
    // i mean when i = 2 and if i check i == 2 this returns 1 in integer terms its only 1 but in bits
    // it is 00000001 but the issue occurs here. because i spread the bits on the flag and each bit represents
    // different state when i get bit_i i get all the std::uint8_t object itself i mean if the flag is 00000010
    // this mean s is pressed and sent from the client to server and i need to calculate the new pos of y.
    // but in the if block i compare them like (i == 1)(to decide what to do) & bit_i(to check if bit is 1 or not)
    // and here is the issue. 1 = 00000001 and bit_i = 00000010 if i compare them with and(&) this returns 0.
    // because bit_i = 2 in integer terms not 1. so 1 and 2 is not true.
    // so what did i do was i shifted the i == index state to left by i times in order to get the correct mask of
    // bit_i is holding. with this they have become equal and i finally check them correctly.

    std::cout << "calculated pos x: " << p_state.playerpos.x << " y: " << p_state.playerpos.y << std::endl;
    speed = 6;
}

int Server::initialize_server(std::uint16_t port) {
    std::cout << "calisiyom lan ben " << std::endl;
    //hints for the use of telling what kind of connection we want to build
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;

    // a pointer points to a addrinfo struct object to give getaddrinfo() function to fill it with created object based on the informations that we give with hint{} struct.
    addrinfo* server_info{};

    // getting informations to create a socket.
    int res = getaddrinfo(nullptr, std::to_string(port).c_str(), &hints, &server_info);
    if (res != 0) {
        std::cerr << gai_strerror(res) << std::endl;
        return -1;
    }

    // creating a socket which is a kernel communication object to manage communications at endpoint,
    // and we create it with the hint informations which we gave them above to determine what kind of connection we want.
    int sckt = socket(server_info->ai_family, server_info->ai_socktype, server_info->ai_protocol);

    if (sckt == -1) {
        perror("socket");
        freeaddrinfo(server_info);
        return -1;
    }

    int reuse = 1;
    if (setsockopt(sckt, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
        perror("setsockopt(SO_REUSEADDR) failed");
        std::cout << "soreuseaddr = " << reuse << std::endl;
        close(sckt);
        freeaddrinfo(server_info);
        return -1;
    }

    // binding endpoint with the kernel
    int bnd = bind(sckt, server_info->ai_addr, server_info->ai_addrlen);

    if (bnd == -1) {
        perror("bind");
        close(sckt);
        freeaddrinfo(server_info);
        return -1;
    }

    freeaddrinfo(server_info);
    int lsn = listen(sckt, SOMAXCONN);

    if (lsn == -1) {
        perror("listen");
        close(sckt);
        return -1;
    }


    return sckt;
}

void Server::close_sockets(int listening_socket, int connected_socket) {
    close(listening_socket);
    close(connected_socket);
}

int Server::send_playerstate_to_client(const unsigned int& client_socket, playerState pstate) {

    Message pstate_msg(messageType::playerState);

    pstate_msg.write(pstate.id);
    pstate_msg.write(pstate.playerpos.x);
    pstate_msg.write(pstate.playerpos.y);

    pstate_msg.finalize();

    //int res = send(client_socket, pstate_msg.data().data(), pstate_msg.data().size(), 0);
    int res = send_all(client_socket, pstate_msg);


    return res;
}

int Server::send_playersnapshot_to_client(const unsigned int& client_socket, std::vector<playerState>& pstates) {

    Message p_snapshot(messageType::playerSnapshot);

    uint8_t count = static_cast<uint8_t>(pstates.size());
    p_snapshot.write(count);

    for (size_t i = 0; i < pstates.size(); i++) {
        p_snapshot.write(pstates[i].id);
        p_snapshot.write(pstates[i].playerpos.x);
        p_snapshot.write(pstates[i].playerpos.y);
    }

    p_snapshot.finalize();

    int res = send_all(client_socket, p_snapshot);

    return res;
}

std::vector<Message> Server::crbs_to_msg(const std::vector<std::vector<uint8_t>>& frames_buffer) {

    std::vector<Message> msg_vector;
    for (size_t i = 0; i < frames_buffer.size(); i++) {

        PacketReader pr(frames_buffer[i]);
        messageType msg_type = static_cast<messageType>(pr.read_uint8_at(4));
        Message msg(msg_type);

        switch (msg_type) {

        case messageType::test_mix: {
            break;
        }

        case messageType::playerJoin: {
            pr.read_uint32(); //length
            pr.read_uint8();  //type
            uint8_t id = pr.read_uint8();  //id
            uint32_t timestamp = pr.read_uint32(); //timestamp
            //playername and joinmessage will be decided by client.

            msg.write(id);
            msg.write(timestamp);
            msg.finalize();

            break;
        }

        case messageType::playerInput: {
            pr.read_uint32(); //length
            pr.read_uint8();  //type
            uint8_t inputflags = pr.read_uint8();  //inputflags

            msg.write(inputflags);
            msg.finalize();
            break;

        }

        case messageType::playerChat: {
            //later
            break;
        }

        case messageType::playerState: {
            pr.read_uint32(); //length
            pr.read_uint8();  //type
            uint8_t id = pr.read_uint8();  //id
            float pos_x = pr.read_float();  //position:x
            float pos_y = pr.read_float();  //position:y

            msg.write(id);
            msg.write(pos_x);
            msg.write(pos_y);
            msg.finalize();
            break;
        }

        case messageType::playerSnapshot: {
            pr.read_uint32(); //length
            pr.read_uint8(); //type
            uint8_t count = pr.read_uint8(); //count

            msg.write(count);
            for (int i = 0; i < count; i++) {
                uint8_t id = pr.read_uint8();
                float pos_x = pr.read_float();
                float pos_y = pr.read_float();

                msg.write(id);
                msg.write(pos_x);
                msg.write(pos_y);
            }

            msg.finalize();
            break;
        }

        case messageType::playerID: {
            pr.read_uint32(); //length
            pr.read_uint8();  //type
            uint8_t id = pr.read_uint8();  //id

            msg.write(id);
            msg.finalize();

            break;
        }

        }
        msg_vector.push_back(msg);
    }

    return msg_vector;
}

void Server::remove_client(uint32_t cl_index) {
    close(clients[cl_index].skt_fd);
    uint32_t removal_index = clients[cl_index].cl_id;
    uint32_t pollfd_index = clients[cl_index].pfd_index;
    uint32_t last_pfd_index = pollfds.size() - 1;
    uint32_t last_client_index = clients.size() - 1;

    if (pollfd_index != last_pfd_index) {
        std::swap(pollfds[pollfd_index], pollfds[last_pfd_index]);
        clients[last_client_index].pfd_index = pollfd_index;
    }
    pollfds.pop_back();

    if (cl_index != last_client_index) {
        std::swap(clients[cl_index], clients[last_client_index]);
    }
    clients.pop_back();


    for (auto& state : player_states) {
        if (state.id == removal_index) {
            std::swap(state, player_states.at(player_states.size() - 1));
            player_states.pop_back();
            break;
        }
    }

}