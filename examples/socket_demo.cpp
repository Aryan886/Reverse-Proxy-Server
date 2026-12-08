// Small demo that uses only the Socket class.
// Server: ./socket_demo server 7000
// Client: ./socket_demo client 7000 "hello"
#include "socket.h"
#include <exception>
#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::cout << "Usage: socket_demo server <port>\n"
                  << "       socket_demo client <port> <message>\n";
        return 1;
    }
    std::string mode = argv[1];
    int port = std::stoi(argv[2]);

    try {
        if (mode == "server") {
            Socket listener = Socket::listenOn(port);
            std::cout << "Listening on 127.0.0.1:" << port << " ...\n";
            Socket client = listener.acceptClient();
            std::string message = client.receive();
            std::cout << "Received: " << message << "\n";
            client.sendAll("Echo: " + message);
            std::cout << "Sent reply, closing.\n";
        } else if (mode == "client") {
            std::string text = argc > 3 ? argv[3] : "hello";
            Socket connection = Socket::connectTo("127.0.0.1", port);
            connection.sendAll(text);
            std::cout << "Server replied: " << connection.receive() << "\n";
        } else {
            std::cout << "Mode must be server or client\n";
            return 1;
        }
    } catch (const std::exception& error) {
        std::cout << "Error: " << error.what() << "\n";
        return 1;
    }
    return 0;
}
