// A pretend temperature sensor. It sends one reading every second.
//   ./sensor 5     sends 5 readings, then stops

#include "mqtt_client.h"

#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>
#include <unistd.h>

int main(int argc, char **argv) {
    int readings = argc > 1 ? std::atoi(argv[1]) : 10;

    try {
        MqttClient client("127.0.0.1", 1883);
        client.connect("sensor1");

        for (int i = 0; i < readings; i++) {
            std::string temperature = "2" + std::to_string(i % 10) + ".5";
            client.publish("okul/sinif1/sicaklik", temperature);
            std::cout << "sent " << temperature << std::endl;
            sleep(1);
        }
    } catch (const std::exception &e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}
