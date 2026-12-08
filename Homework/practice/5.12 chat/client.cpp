#include <network_common.hpp>

#include <atomic>
#include <cstring>
#include <exception>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>

namespace
{

bool sendAll(socket_t sock, const std::string& data)
{
    std::size_t totalSent = 0;
    while (totalSent < data.size())
    {
        ssize_t sent = send(
            sock,
            data.data() + totalSent,
            static_cast<netsize_t>(data.size() - totalSent),
            0);
        if (sent <= 0)
        {
            return false;
        }
        totalSent += static_cast<std::size_t>(sent);
    }
    return true;
}

void shutdownSocket(socket_t sock)
{
#if defined(_WIN32) || defined(WIN32)
    shutdown(sock, SD_BOTH);
#else
    shutdown(sock, SHUT_RDWR);
#endif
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

    std::string username;
    while (username.empty())
    {
        std::cout << "Enter your username: ";
        if (!std::getline(std::cin, username))
        {
            close(sock);
            Cleanup();
            return 0;
        }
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

    if (!sendAll(sock, username + "\n"))
    {
        std::cerr << "Error sending username to server." << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }

    std::cout << "Connected as '" << username << "'. Start writing messages (type '.exit' to quit)!" << std::endl;

    std::atomic<bool> running{true};
    std::mutex ioMutex;

    std::thread receiver([&]() {
        char buffer[512];
        std::string incoming;
        while (running.load())
        {
            ssize_t bytes = recv(sock, buffer, static_cast<netsize_t>(sizeof(buffer)), 0);
            if (bytes <= 0)
            {
                if (running.exchange(false))
                {
                    std::lock_guard<std::mutex> lock(ioMutex);
                    std::cout << "\nDisconnected from server." << std::endl;
                }
                break;
            }

            incoming.append(buffer, static_cast<std::size_t>(bytes));
            std::size_t pos = 0;
            while ((pos = incoming.find('\n')) != std::string::npos)
            {
                std::string msg = incoming.substr(0, pos);
                incoming.erase(0, pos + 1);
                if (!msg.empty() && msg.back() == '\r')
                {
                    msg.pop_back();
                }
                std::lock_guard<std::mutex> lock(ioMutex);
                std::cout << msg << std::endl;
            }
        }
    });

    while (running.load())
    {
        if (!std::getline(std::cin, line) || line == ".exit")
        {
            break;
        }
        if (line.empty())
        {
            continue;
        }

        if (!sendAll(sock, line + "\n"))
        {
            std::lock_guard<std::mutex> lock(ioMutex);
            std::cerr << "Failed to send message." << std::endl;
            break;
        }
    }

    running.store(false);
    shutdownSocket(sock);
    close(sock);

    if (receiver.joinable())
    {
        receiver.join();
    }

    Cleanup();
    return 0;
}
