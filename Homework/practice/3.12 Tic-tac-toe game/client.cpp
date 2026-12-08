#include <network_common.hpp>
#include "game_protocol.hpp"

#include <cstring>
#include <exception>
#include <iostream>
#include <string>

namespace
{

void sendClientPacket(socket_t sock, const sockaddr_in& serverAddr, const ttt::ClientPacket& pkt)
{
    sendto(
        sock,
        reinterpret_cast<const char*>(&pkt),
        static_cast<netsize_t>(sizeof(pkt)),
        0,
        reinterpret_cast<const sockaddr*>(&serverAddr),
        sizeof(serverAddr));
}

void promptAndSendMove(socket_t sock, const sockaddr_in& serverAddr, std::uint8_t myPlayerNum)
{
    std::string input;
    while (true)
    {
        std::cout << "Your turn (" << ttt::symbolForPlayer(myPlayerNum)
                  << "). Enter cell number (1-9): ";
        if (!std::getline(std::cin, input))
        {
            return;
        }
        try
        {
            std::size_t pos = 0;
            int val = std::stoi(input, &pos);
            if (pos != input.size())
            {
                throw std::invalid_argument("Trailing characters");
            }

            ttt::ClientPacket movePkt{};
            movePkt.type = static_cast<std::uint8_t>(ttt::ClientMsgType::Move);
            movePkt.playerNum = myPlayerNum;
            // Разрешаем отправить число в пределах uint8_t, чтобы сервер проверил границы (1..9)
            movePkt.position = (val < 0 || val > 255) ? 0 : static_cast<std::uint8_t>(val);
            sendClientPacket(sock, serverAddr, movePkt);
            return;
        }
        catch (const std::exception&)
        {
            std::cout << "Please enter a valid integer." << std::endl;
        }
    }
}

} // namespace

int main()
{
    Startup();

    socket_t sock = socket(AF_INET, SOCK_DGRAM, 0);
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

    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(port);
    if (inet_pton(AF_INET, address.c_str(), &serverAddr.sin_addr) != 1)
    {
        std::cerr << "Error occured: invalid IPv4 address" << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }

    // Отправляем запрос на подключение к игре
    ttt::ClientPacket joinPkt{};
    joinPkt.type = static_cast<std::uint8_t>(ttt::ClientMsgType::Join);
    sendClientPacket(sock, serverAddr, joinPkt);

    std::uint8_t myPlayerNum = 0;

    while (true)
    {
        sockaddr_in fromAddr{};
        socklen_t fromLen = sizeof(fromAddr);
        ttt::ServerPacket resp{};

        ssize_t bytes = recvfrom(
            sock,
            reinterpret_cast<char*>(&resp),
            static_cast<netsize_t>(sizeof(resp)),
            0,
            reinterpret_cast<sockaddr*>(&fromAddr),
            &fromLen);

        if (bytes < static_cast<ssize_t>(sizeof(resp)))
        {
            continue;
        }

        auto msgType = static_cast<ttt::ServerMsgType>(resp.type);

        if (msgType == ttt::ServerMsgType::Rejected)
        {
            std::cout << "Connection rejected: the game already has 2 players." << std::endl;
            break;
        }
        else if (msgType == ttt::ServerMsgType::Assigned)
        {
            myPlayerNum = resp.playerNum;
            std::cout << "Joined as Player " << static_cast<int>(myPlayerNum)
                      << " (" << ttt::symbolForPlayer(myPlayerNum) << ")." << std::endl;
            if (resp.currentTurn == 0)
            {
                std::cout << "Waiting for the second player..." << std::endl;
            }
        }
        else if (msgType == ttt::ServerMsgType::State)
        {
            if (myPlayerNum == 0)
            {
                myPlayerNum = resp.playerNum;
            }
            ttt::printBoard(resp.board);

            if (resp.currentTurn == myPlayerNum)
            {
                promptAndSendMove(sock, serverAddr, myPlayerNum);
                if (std::cin.eof())
                {
                    break;
                }
            }
            else
            {
                std::cout << "Waiting for Player " << static_cast<int>(resp.currentTurn)
                          << " (" << ttt::symbolForPlayer(resp.currentTurn) << ") to move..." << std::endl;
            }
        }
        else if (msgType == ttt::ServerMsgType::InvalidMove)
        {
            std::cout << "Invalid move: " << ttt::invalidReasonText(resp.reasonOrWinner) << std::endl;
            if (resp.currentTurn == myPlayerNum)
            {
                promptAndSendMove(sock, serverAddr, myPlayerNum);
                if (std::cin.eof())
                {
                    break;
                }
            }
        }
        else if (msgType == ttt::ServerMsgType::GameOver)
        {
            ttt::printBoard(resp.board);
            std::uint8_t winner = resp.reasonOrWinner;
            if (winner == 0)
            {
                std::cout << "Game Over! It's a DRAW!" << std::endl;
            }
            else
            {
                std::cout << "Game Over! Winner: Player " << static_cast<int>(winner)
                          << " (" << ttt::symbolForPlayer(winner) << "), address: "
                          << resp.winnerAddr << std::endl;
                if (winner == myPlayerNum)
                {
                    std::cout << "Congratulations, you WON!" << std::endl;
                }
                else
                {
                    std::cout << "You LOST." << std::endl;
                }
            }
            break;
        }
    }

    close(sock);
    Cleanup();
    return 0;
}
