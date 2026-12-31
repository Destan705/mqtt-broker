#include "mqtt_client.h"

#include <arpa/inet.h>
#include <stdexcept>
#include <sys/socket.h>
#include <unistd.h>

// ---- Small helpers ----

// Connects to the broker. Returns the socket, or -1 if it didn't work.
int open_socket(const std::string &host, int port) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == -1) {
        return -1;
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);

    if (inet_pton(AF_INET, host.c_str(), &address.sin_addr) != 1 ||
        connect(s, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == -1) {
        close(s);
        return -1;
    }
    return s;
}

// Sends every byte of the packet.
void send_all(int fd, const std::vector<unsigned char> &packet) {
    size_t sent = 0;
    while (sent < packet.size()) {
        // MSG_NOSIGNAL: a broker that is gone gives an error, it doesn't kill us
        ssize_t n = send(fd, packet.data() + sent, packet.size() - sent, MSG_NOSIGNAL);
        if (n <= 0) {
            throw std::runtime_error("Lost the connection to the broker");
        }
        sent += n;
    }
}

// Reads exactly count bytes. Returns false if the broker hung up first.
bool read_all(int fd, unsigned char *out, size_t count) {
    size_t got = 0;
    while (got < count) {
        ssize_t n = read(fd, out + got, count - got);
        if (n <= 0) {
            return false;
        }
        got += n;
    }
    return true;
}

// ---- The class ----

MqttClient::MqttClient(const std::string &host, int port) : fd(-1) {
    fd = open_socket(host, port);

    // it didn't work
    if (fd == -1) {
        throw std::runtime_error("Could not reach the broker");
    }
}

MqttClient::~MqttClient() {
    close(fd);
}

void MqttClient::connect(const std::string &client_id) {
    // our length is only 1 byte, so keep the name short
    if (client_id.size() > 100) {
        throw std::invalid_argument("The client's name is too long");
    }

    std::vector<unsigned char> packet = {
        0x10,                     // CONNECT
        0,                        // the length, we fill it in later
        0, 4, 'M', 'Q', 'T', 'T', // protocol name
        4,                        // MQTT 3.1.1
        0x02,                     // clean session
        0, 60                     // keep alive: 60 seconds
    };

    // the client's name: 2 bytes for its length, then the letters
    packet.push_back(client_id.size() / 256);
    packet.push_back(client_id.size() % 256);
    packet.insert(packet.end(), client_id.begin(), client_id.end());

    // the length doesn't count the 2 header bytes
    packet[1] = packet.size() - 2;

    send_all(fd, packet);

    // the broker's answer: 20 02 00 00, the last byte is 0 if we may come in
    unsigned char answer[4];
    if (!read_all(fd, answer, 4) || answer[0] != 0x20 || answer[3] != 0) {
        throw std::runtime_error("The broker refused the connection");
    }
}

void MqttClient::publish(const std::string &topic, const std::string &message) {
    // our length is only 1 byte, and that works up to 127
    if (2 + topic.size() + message.size() > 127) {
        throw std::invalid_argument("The message is too long");
    }

    std::vector<unsigned char> packet = {
        0x30,         // PUBLISH, QoS 0
        0             // the length, we fill it in later
    };

    // the topic: 2 bytes for its length, then the letters
    packet.push_back(topic.size() / 256);
    packet.push_back(topic.size() % 256);
    packet.insert(packet.end(), topic.begin(), topic.end());

    // the message: only the letters
    packet.insert(packet.end(), message.begin(), message.end());

    // the length doesn't count the 2 header bytes
    packet[1] = packet.size() - 2;

    send_all(fd, packet);
}
