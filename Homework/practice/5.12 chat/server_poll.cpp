// Сервер чата на основе опрашивания (поллинг, Часть 3) без использования потоков
// с моментальным удалением неиспользуемых дескрипторов из массива.
#include <network_common.hpp>

#if !defined(_WIN32) && !defined(WIN32)
#include <poll.h>
#endif

#include <cstring>
#include <iostream>
#include <string>
#include <vector>

namespace
{

#if defined(_WIN32) || defined(WIN32)
using pollfd_t = WSAPOLLFD;
inline int pollSockets(pollfd_t* fds, std::size_t count, int timeoutMs)
{
    return WSAPoll(fds, static_cast<ULONG>(count), timeoutMs);
}
#else
using pollfd_t = struct pollfd;
inline int pollSockets(pollfd_t* fds, std::size_t count, int timeoutMs)
{
    return poll(fds, static_cast<nfds_t>(count), timeoutMs);
}
#endif

struct ClientSession
{
    socket_t sock{INVALID_SOCKET};
    std::string username;
    bool hasUsername{false};
    std::string buffer;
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

void broadcastExcept(const std::vector<ClientSession>& sessions, socket_t sender, const std::string& message)
{
    for (const auto& session : sessions)
    {
        if (session.sock != sender && session.sock != INVALID_SOCKET)
        {
            sendAll(session.sock, message);
        }
    }
}

void removeInvalidDescriptors(std::vector<pollfd_t>& pollFds, std::vector<ClientSession>& sessions)
{
    // pollFds[0] — слушающий сокет; клиентские сокеты начинаются с индекса 1 (sessions[i - 1])
    std::size_t writeIdx = 1;
    for (std::size_t readIdx = 1; readIdx < pollFds.size(); ++readIdx)
    {
        if (pollFds[readIdx].fd != INVALID_SOCKET)
        {
            if (writeIdx != readIdx)
            {
                pollFds[writeIdx] = pollFds[readIdx];
                sessions[writeIdx - 1] = std::move(sessions[readIdx - 1]);
            }
            ++writeIdx;
        }
    }
    pollFds.resize(writeIdx);
    sessions.resize(writeIdx - 1);
}

} // namespace

int main()
{
    Startup();

    socket_t listenSock = socket(AF_INET, SOCK_STREAM, 0);
    if (listenSock == INVALID_SOCKET)
    {
        std::cerr << "Error creating socket: " << std::strerror(errno) << std::endl;
        Cleanup();
        return 1;
    }

    int opt = 1;
    setsockopt(listenSock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    std::string address = "127.0.0.1";
    unsigned short port = 12345;

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, address.c_str(), &addr.sin_addr);

    int rv = bind(listenSock, reinterpret_cast<sockaddr*>(&addr), sizeof(sockaddr_in));
    if (rv == -1)
    {
        std::cerr << "Error binding socket: " << std::strerror(errno) << std::endl;
        close(listenSock);
        Cleanup();
        return 1;
    }

    rv = listen(listenSock, SOMAXCONN);
    if (rv == -1)
    {
        std::cerr << "Error listening socket: " << std::strerror(errno) << std::endl;
        close(listenSock);
        Cleanup();
        return 1;
    }

    std::cout << "Polling chat server listening on " << address << ":" << port << std::endl;

    std::vector<pollfd_t> pollFds;
    std::vector<ClientSession> sessions;

    pollfd_t listenPfd{};
    listenPfd.fd = listenSock;
    listenPfd.events = POLLIN;
    pollFds.push_back(listenPfd);

    char chunk[512];

    while (true)
    {
        int ready = pollSockets(pollFds.data(), pollFds.size(), -1);
        if (ready < 0)
        {
            std::cerr << "Poll error." << std::endl;
            break;
        }
        if (ready == 0)
        {
            continue;
        }

        // Проверяем новые подключения на слушающем сокете
        if (pollFds[0].revents & POLLIN)
        {
            socket_t clientSock = accept(listenSock, nullptr, nullptr);
            if (clientSock != INVALID_SOCKET)
            {
                pollfd_t clientPfd{};
                clientPfd.fd = clientSock;
                clientPfd.events = POLLIN;
                pollFds.push_back(clientPfd);

                ClientSession session;
                session.sock = clientSock;
                sessions.push_back(std::move(session));
            }
        }

        bool needsCleanup = false;

        // Опрашиваем клиентские сокеты
        for (std::size_t i = 1; i < pollFds.size(); ++i)
        {
            short revents = pollFds[i].revents;
            if (revents == 0)
            {
                continue;
            }

            ClientSession& session = sessions[i - 1];
            bool disconnect = false;

            if (revents & (POLLERR | POLLHUP | POLLNVAL))
            {
                disconnect = true;
            }

            if (!disconnect && (revents & POLLIN))
            {
                ssize_t bytes = recv(session.sock, chunk, static_cast<netsize_t>(sizeof(chunk)), 0);
                if (bytes <= 0)
                {
                    disconnect = true;
                }
                else
                {
                    session.buffer.append(chunk, static_cast<std::size_t>(bytes));
                    std::size_t pos = 0;
                    while ((pos = session.buffer.find('\n')) != std::string::npos)
                    {
                        std::string line = session.buffer.substr(0, pos);
                        session.buffer.erase(0, pos + 1);
                        if (!line.empty() && line.back() == '\r')
                        {
                            line.pop_back();
                        }

                        if (!session.hasUsername)
                        {
                            session.username = line.empty() ? "Anonymous" : line;
                            session.hasUsername = true;

                            std::string joinNotice = "*** " + session.username + " joined the chat ***";
                            std::cout << joinNotice << std::endl;
                            broadcastExcept(sessions, session.sock, joinNotice + "\n");
                        }
                        else if (!line.empty())
                        {
                            std::string formatted = "[" + session.username + "]: " + line;
                            std::cout << formatted << std::endl;
                            broadcastExcept(sessions, session.sock, formatted + "\n");
                        }
                    }
                }
            }

            if (disconnect)
            {
                socket_t deadSock = session.sock;
                std::string departedName = session.hasUsername ? session.username : "";

                close(deadSock);
                session.sock = INVALID_SOCKET;
                pollFds[i].fd = INVALID_SOCKET;
                needsCleanup = true;

                if (!departedName.empty())
                {
                    std::string leaveNotice = "*** " + departedName + " left the chat ***";
                    std::cout << leaveNotice << std::endl;
                    broadcastExcept(sessions, deadSock, leaveNotice + "\n");
                }
            }
        }

        // Моментальное удаление неиспользуемых дескрипторов (INVALID_SOCKET / -1)
        if (needsCleanup)
        {
            removeInvalidDescriptors(pollFds, sessions);
        }
    }

    for (auto& session : sessions)
    {
        if (session.sock != INVALID_SOCKET)
        {
            close(session.sock);
        }
    }
    close(listenSock);
    Cleanup();
    return 0;
}
