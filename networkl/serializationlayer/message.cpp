#include "message.hpp"

/*
    [length][type][payload] is the framing structure.
        length = the length of the message in payload not the size.
        type = the type of the payload
        payload = the message itself

        size is seperately defined as class member but not placed in frame.

    consider framing as [type][length][payload] idk just sounds more logical to me.
*/

/*
    max_frame_size = 512b; // for now
    max_payload_size = max_frame_size - 4[length] - 1[type] = 507b;

    payload schemas:
    general schema = [[length][type][payload]]
    playerJoin = [[timeStamp][playerID][playerName][joinMessage]];
    playerInput = [[playerID][playerState][inputFlags]];
    playerState = [[playeriD][player:position:x][player:position:y]];

*/

// implement a write_playerstate message to frame its payload and send it from server to client and read.

Message::Message(messageType type) {
    // backpatching
    PacketWriter(buffer).write_uint32(length);

    this->_type = type;
    PacketWriter(buffer).write_uint8(static_cast<uint8_t>(type));
    //std::cout << "type at constructor is = " << reinterpret_cast<const uint8_t*>(typeid(type).name()) << std::endl;

}
//uint8_t overload
void Message::write(std::uint8_t message) {

    PacketWriter(buffer).write_uint8(message);
}

//uint32_t overload
void Message::write(std::uint32_t message) {

    PacketWriter(buffer).write_uint32(message);
}

// string overload
void Message::write(std::string message) {

    // maybe later i can map this message length with the message itself but i need to check tradeoffs
    str_lens.push_back(message.length());
    // enum class has been defined as a uint8_t aswell idk why i had to need cast it to again.
    PacketWriter(buffer).write_string(message);
}


//float overload
void Message::write(float message) {

    //std::uint32_t bits_to_write = std::__bit_cast<std::uint32_t>(message);
    //writer.write_uint32(bits_to_write);

    PacketWriter(buffer).write_float(message);
}

uint8_t Message::readpid() const {
    PacketReader pr(buffer);

    //headers
    pr.read_uint32();
    pr.read_uint8();

    uint8_t id = pr.read_uint8();

    return id;
}

playerState Message::readps() {

    playerState playerstate;
    PacketReader pr(buffer);

    //headers
    pr.read_uint32();
    pr.read_uint8();

    playerstate.id = pr.read_uint8();
    playerstate.playerpos.x = pr.read_float();
    playerstate.playerpos.y = pr.read_float();

    return playerstate;
}

payloads::playerSnapshot Message::readpsst() {
    payloads::playerSnapshot p_snapshot;
    PacketReader pr(buffer);

    //headers
    pr.read_uint32();
    pr.read_uint8();
    p_snapshot.count = pr.read_uint8();

    std::cout << "count in readpsst = " << static_cast<int>(p_snapshot.count) << std::endl;

    for (size_t i = 0; i < p_snapshot.count; i++) {

        uint8_t id = pr.read_uint8();
        float pos_x = pr.read_float();
        float pos_y = pr.read_float();

        playerState npst(id, pos_x, pos_y);

        p_snapshot.p_states.emplace_back(npst);
    }

    return p_snapshot;
}

payloads::playerInput Message::readpi() {

    payloads::playerInput playerinput;
    PacketReader pr(buffer);

    //headers
    pr.read_uint32();
    pr.read_uint8();

    playerinput.inputflag = pr.read_uint8();

    return playerinput;
}

payloads::playerJoin Message::readpj() {

    payloads::playerJoin playerjoin;
    PacketReader pr(buffer);

    //headers
    pr.read_uint32(); //length
    pr.read_uint8(); //type

    playerjoin.id = pr.read_uint8();
    playerjoin.x = pr.read_float();
    playerjoin.y = pr.read_float();
    //playerjoin.timestamp = pr.read_uint32();

    //int string_msg_length = length - 1 - 4; // payloadlength - id - timestamp

    //playerjoin.joinMessage = pr.read_string(string_msg_length);

    return playerjoin;
}


Message Message::read() {

    Message msg(messageType::playerState);

    return msg;
}

void Message::print() {

    PacketReader reader(buffer);
    switch (_type) {

    case messageType::test_mix:
        break;
    case messageType::playerID:
        std::cout << "not done yet in message cpp" << std::endl;
        break;

    case messageType::playerInput:
        std::cout
            << "[length: " << reader.read_uint32() << "]"
            << "[type: " << static_cast<int>(reader.read_uint8()) << "]"
            << "[payload: " << std::bitset<8>(reader.read_uint8()) << "]" << std::endl;

        break;

    case messageType::playerState:
        std::cout
            << "[length: " << reader.read_uint32() << "]"
            << "[type: " << static_cast<int>(reader.read_uint8()) << "]"
            << "[payload: " << "id: "
            << reader.read_uint8() << "pos-x: "
            << reader.read_float() << "pos-y: "
            << reader.read_float() << std::endl;
        break;

    case messageType::playerJoin:
        std::cout << "not done yet in message cpp" << std::endl;
        break;
    case messageType::playerChat:
        std::cout << "not done yet in message cpp" << std::endl;
        break;
    case messageType::playerSnapshot:
        std::cout << "not done yet in message cpp" << std::endl;
        break;
    }

}

void Message::finalize() {

    //maybe i can include the type to a length in the future but now i dont want it to.
    length = buffer.size() - sizeof(_type) - sizeof(length);

    PacketWriter(buffer).write_uint32_at(0, length);

    size = buffer.size() * sizeof(uint8_t);

    // message size 4byte + 1byte + how many bytes is the message are.
    // but the packet will be serialized as length(of message) + type + message
}


const std::vector<std::uint8_t>& Message::data() const {
    return buffer;
}

const messageType& Message::type() const {
    return _type;
}