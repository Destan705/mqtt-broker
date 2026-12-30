// A small MQTT client in C++. It connects to a broker and publishes messages.
#pragma once

#include <string>
#include <vector>

class MqttClient {
public:
    // opens the connection to the broker
    MqttClient(const std::string &host, int port);

    // closes the connection
    ~MqttClient();

    // one object owns the socket, so it must not be copied
    MqttClient(const MqttClient &) = delete;
    MqttClient &operator=(const MqttClient &) = delete;

    // says hello to the broker, and waits for its answer
    void connect(const std::string &client_id);

    // sends one message (QoS 0)
    void publish(const std::string &topic, const std::string &message);

private:
    int fd;     // our socket, -1 = not connected
};
