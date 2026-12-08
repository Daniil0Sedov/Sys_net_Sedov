#include <network_common.hpp>

#include <cctype>
#include <cstring>
#include <iostream>
#include <string>

namespace
{

const char* gestureName(char gesture)
{
    switch (gesture)
    {
    case 'R':
        return "Rock";
    case 'S':
        return "Scissors";
    case 'P':
        return "Paper";
    default:
        return "Unknown";
    }
}

bool isValidGesture(char gesture)
{
    return gesture == 'R' || gesture == 'S' || gesture == 'P';
}

// Returns: 0 = draw, 1 = player 1 wins, 2 = player 2 wins
int determineWinner(char p1, char p2)
{
    if (p1 == p2)
    {
        return 0;
    }
    if ((p1 == 'R' && p2 == 'S') ||
        (p1 == 'S' && p2 == 'P') ||
        (p1 == 'P' && p2 == 'R'))
    {
        return 1;
    }
    return 2;
}

bool receiveGesture(socket_t client, char& outGesture)
{
    char buffer[32]{};
    ssize_t bytes = recv(client, buffer, static_cast<netsize_t>(sizeof(buffer)), 0);
    if (bytes <= 0)
    {
        return false;
    }

    char ch = static_cast<char>(std::toupper(static_cast<unsigned char>(buffer[0])));
    if (!isValidGesture(ch))
    {
        return false;
    }
    outGesture = ch;
    return true;
}

void sendResult(socket_t client, const std::string& message)
{
    send(client, message.c_str(), static_cast<netsize_t>(message.size()), 0);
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

    rv = listen(sock, 2);
    if (rv == -1)
    {
        std::cerr << "Error listening socket: " << std::strerror(errno) << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }

    std::cout << "Rock-Paper-Scissors server listening on " << address << ":" << port << std::endl;
    std::cout << "Waiting for Player 1..." << std::endl;

    socket_t player1 = accept(sock, nullptr, nullptr);
    if (player1 == INVALID_SOCKET)
    {
        std::cerr << "Error accepting Player 1: " << std::strerror(errno) << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }
    std::cout << "Player 1 connected. Waiting for Player 2..." << std::endl;

    socket_t player2 = accept(sock, nullptr, nullptr);
    if (player2 == INVALID_SOCKET)
    {
        std::cerr << "Error accepting Player 2: " << std::strerror(errno) << std::endl;
        close(player1);
        close(sock);
        Cleanup();
        return 1;
    }
    std::cout << "Player 2 connected. Waiting for moves..." << std::endl;

    char gesture1 = '\0';
    char gesture2 = '\0';

    bool ok1 = receiveGesture(player1, gesture1);
    bool ok2 = receiveGesture(player2, gesture2);

    if (!ok1 || !ok2)
    {
        std::cerr << "Failed to receive valid gestures from both players." << std::endl;
        const std::string errMsg = "Game aborted: invalid move or opponent disconnected.";
        if (ok1)
        {
            sendResult(player1, errMsg);
        }
        if (ok2)
        {
            sendResult(player2, errMsg);
        }
    }
    else
    {
        std::cout << "Player 1 chose " << gestureName(gesture1)
                  << ", Player 2 chose " << gestureName(gesture2) << std::endl;

        int winner = determineWinner(gesture1, gesture2);
        std::string msg1;
        std::string msg2;

        if (winner == 0)
        {
            msg1 = std::string("DRAW! Both chose ") + gestureName(gesture1) + ".";
            msg2 = std::string("DRAW! Both chose ") + gestureName(gesture2) + ".";
            std::cout << "Result: Draw" << std::endl;
        }
        else if (winner == 1)
        {
            msg1 = std::string("WIN! Your ") + gestureName(gesture1) + " beats " + gestureName(gesture2) + ".";
            msg2 = std::string("LOSE! Opponent's ") + gestureName(gesture1) + " beats " + gestureName(gesture2) + ".";
            std::cout << "Result: Player 1 wins" << std::endl;
        }
        else
        {
            msg1 = std::string("LOSE! Opponent's ") + gestureName(gesture2) + " beats " + gestureName(gesture1) + ".";
            msg2 = std::string("WIN! Your ") + gestureName(gesture2) + " beats " + gestureName(gesture1) + ".";
            std::cout << "Result: Player 2 wins" << std::endl;
        }

        sendResult(player1, msg1);
        sendResult(player2, msg2);
    }

    close(player1);
    close(player2);
    close(sock);

    Cleanup();
    return 0;
}
