// Многопоточный сервер чата (Часть 1 и Часть 2)
#include <network_common.hpp>

#include <algorithm>
#include <cstring>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace
{

struct ChatState
{
    std::mutex clientsMutex;
    std::mutex ioMutex;
    std::vector<socket_t> clients;
};

void sendAll(socket_t sock, const std::string& data)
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
            break;
        }
        totalSent += static_cast<std::size_t>(sent);
    }
}

void broadcastExcept(ChatState& state, socket_t sender, const std::string& message)
{
    std::vector<socket_t> targets;
    {
        std::lock_guard<std::mutex> lock(state.clientsMutex);
        targets = state.clients;
    }

    for (socket_t client : targets)
    {
        if (client != sender && client != INVALID_SOCKET)
        {
            sendAll(client, message);
        }
    }
}

void handleClient(ChatState* state, socket_t clientSock)
{
    std::string username;
    bool hasUsername = false;
    std::string buffer;
    char chunk[512];

    while (true)
    {
        ssize_t bytes = recv(clientSock, chunk, static_cast<netsize_t>(sizeof(chunk)), 0);
        if (bytes <= 0)
        {
            break;
        }

        buffer.append(chunk, static_cast<std::size_t>(bytes));
        std::size_t pos = 0;
        while ((pos = buffer.find('\n')) != std::string::npos)
        {
            std::string line = buffer.substr(0, pos);
            buffer.erase(0, pos + 1);
            if (!line.empty() && line.back() == '\r')
            {
                line.pop_back();
            }

            if (!hasUsername)
            {
                username = line.empty() ? "Anonymous" : line;
                hasUsername = true;

                std::string joinNotice = "*** " + username + " joined the chat ***";
                {
                    std::lock_guard<std::mutex> lock(state->ioMutex);
                    std::cout << joinNotice << std::endl;
                }
                broadcastExcept(*state, clientSock, joinNotice + "\n");
            }
            else if (!line.empty())
            {
                std::string formatted = "[" + username + "]: " + line;
                {
                    std::lock_guard<std::mutex> lock(state->ioMutex);
                    std::cout << formatted << std::endl;
                }
                broadcastExcept(*state, clientSock, formatted + "\n");
            }
        }
    }

    {
        std::lock_guard<std::mutex> lock(state->clientsMutex);
        state->clients.erase(
            std::remove(state->clients.begin(), state->clients.end(), clientSock),
            state->clients.end());
    }

    if (hasUsername)
    {
        std::string leaveNotice = "*** " + username + " left the chat ***";
        {
            std::lock_guard<std::mutex> lock(state->ioMutex);
            std::cout << leaveNotice << std::endl;
        }
        broadcastExcept(*state, clientSock, leaveNotice + "\n");
    }

    close(clientSock);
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

    int opt = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    std::string address = "127.0.0.1";
    unsigned short port = 12345;

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, address.c_str(), &addr.sin_addr);

    int rv = bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(sockaddr_in));
    if (rv == -1)
    {
        std::cerr << "Error binding socket: " << std::strerror(errno) << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }

    rv = listen(sock, SOMAXCONN);
    if (rv == -1)
    {
        std::cerr << "Error listening socket: " << std::strerror(errno) << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }

    std::cout << "Multithreaded chat server listening on " << address << ":" << port << std::endl;

    ChatState state;

    while (true)
    {
        socket_t client = accept(sock, nullptr, nullptr);
        if (client == INVALID_SOCKET)
        {
            std::cerr << "Error accepting client: " << std::strerror(errno) << std::endl;
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(state.clientsMutex);
            state.clients.push_back(client);
        }

        std::thread(handleClient, &state, client).detach();
    }

    close(sock);
    Cleanup();
    return 0;
}
