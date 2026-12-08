#include "tcp_socket.hpp"

#include <cstdint>
#include <exception>
#include <iostream>
#include <string>

int main()
{
    try
    {
        std::cout << "Enter IP-address to connect to [xxx.xxx.xxx.xxx:ppppp]:" << std::endl;

        std::string line;
        std::getline(std::cin, line);

        std::string address;
        std::uint16_t port = 0;
        try
        {
            std::size_t colon = line.find(':');
            if (colon == std::string::npos)
            {
                throw std::invalid_argument("Missing colon");
            }
            address = line.substr(0, colon);
            int parsedPort = std::stoi(line.substr(colon + 1));
            if (parsedPort <= 0 || parsedPort > 65535)
            {
                throw std::out_of_range("Port out of range");
            }
            port = static_cast<std::uint16_t>(parsedPort);
        }
        catch (const std::exception&)
        {
            std::cerr << "Error occured: wrong IP address format" << std::endl;
            return 1;
        }

        net::TcpClient client;
        client.connect(address, port);

        std::cout << "Connected, start writing messages!" << std::endl;

        while (true)
        {
            std::getline(std::cin, line);
            if (line == ".exit" || std::cin.eof())
            {
                break;
            }
            if (line.empty())
            {
                continue;
            }

            client.send(line);
        }
    }
    catch (const std::exception& ex)
    {
        std::cerr << ex.what() << std::endl;
        return 1;
    }

    return 0;
}
