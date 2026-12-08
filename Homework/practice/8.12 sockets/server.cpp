#include "tcp_socket.hpp"

#include <cstdint>
#include <exception>
#include <iostream>
#include <string>

int main()
{
    try
    {
        const std::string address = "127.0.0.1";
        const std::uint16_t port = 12345;

        net::TcpServer server;
        server.bind(address, port);
        server.listen(1);

        std::cout << "Started listening connections on " << address << ":" << port << std::endl;

        net::TcpClient client = server.accept();
        std::cout << "Client connected." << std::endl;

        while (true)
        {
            std::string message = client.receive(64);
            if (message.empty())
            {
                break;
            }

            std::cout << message << std::endl;
        }
    }
    catch (const std::exception& ex)
    {
        std::cerr << ex.what() << std::endl;
        return 1;
    }

    return 0;
}
