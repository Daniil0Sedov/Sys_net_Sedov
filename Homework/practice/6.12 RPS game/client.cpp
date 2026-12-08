#include <network_common.hpp>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <exception>
#include <iostream>
#include <string>

namespace
{

char parseGesture(const std::string& input)
{
    std::string lower;
    lower.reserve(input.size());
    for (unsigned char ch : input)
    {
        if (!std::isspace(ch))
        {
            lower.push_back(static_cast<char>(std::tolower(ch)));
        }
    }

    if (lower == "1" || lower == "r" || lower == "rock")
    {
        return 'R';
    }
    if (lower == "2" || lower == "s" || lower == "scissors")
    {
        return 'S';
    }
    if (lower == "3" || lower == "p" || lower == "paper")
    {
        return 'P';
    }
    return '\0';
}

} // namespace

int main()
{
    Startup();

    socket_t sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock == INVALID_SOCKET)
    {
        std::cerr << "Error creating socket: " << std::strerror(errno) << std::endl;
        Cleanup();
        return 1;
    }

    std::cout << "Enter IP-address to connect to [xxx.xxx.xxx.xxx:ppppp]:" << std::endl;

    std::string line;
    std::getline(std::cin, line);

    std::string address;
    unsigned short port = 0;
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
        port = static_cast<unsigned short>(parsedPort);
    }
    catch (const std::exception&)
    {
        std::cerr << "Error occured: wrong IP address format" << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, address.c_str(), &addr.sin_addr) != 1)
    {
        std::cerr << "Error occured: invalid IPv4 address" << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }

    int rv = connect(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(sockaddr_in));
    if (rv == -1)
    {
        std::cerr << "Error connecting to server: " << std::strerror(errno) << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }

    std::cout << "Connected to Rock-Paper-Scissors server!" << std::endl;

    char gesture = '\0';
    while (gesture == '\0')
    {
        std::cout << "Choose your gesture (1/R/Rock, 2/S/Scissors, 3/P/Paper): ";
        if (!std::getline(std::cin, line))
        {
            close(sock);
            Cleanup();
            return 0;
        }

        gesture = parseGesture(line);
        if (gesture == '\0')
        {
            std::cout << "Invalid choice. Please try again." << std::endl;
        }
    }

    ssize_t sent = send(sock, &gesture, static_cast<netsize_t>(1), 0);
    if (sent <= 0)
    {
        std::cerr << "Error sending gesture to server." << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }

    std::cout << "Waiting for opponent and result..." << std::endl;

    char buffer[256]{};
    ssize_t bytes = recv(sock, buffer, static_cast<netsize_t>(sizeof(buffer) - 1), 0);
    if (bytes > 0)
    {
        buffer[bytes] = '\0';
        std::cout << "Server result: " << buffer << std::endl;
    }
    else
    {
        std::cerr << "Connection closed before receiving result." << std::endl;
    }

    close(sock);
    Cleanup();
    return 0;
}
