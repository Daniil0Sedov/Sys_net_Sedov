#include <network_common.hpp>
#include "game_protocol.hpp"

#include <array>
#include <cstring>
#include <iostream>
#include <string>

namespace
{

bool sameEndpoint(const sockaddr_in& a, const sockaddr_in& b)
{
    return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port;
}

std::string formatEndpoint(const sockaddr_in& addr)
{
    char ipBuf[INET_ADDRSTRLEN]{};
    inet_ntop(AF_INET, &addr.sin_addr, ipBuf, sizeof(ipBuf));
    return std::string(ipBuf) + ":" + std::to_string(ntohs(addr.sin_port));
}

void sendPacket(socket_t sock, const sockaddr_in& dest, const ttt::ServerPacket& pkt)
{
    sendto(
        sock,
        reinterpret_cast<const char*>(&pkt),
        static_cast<netsize_t>(sizeof(pkt)),
        0,
        reinterpret_cast<const sockaddr*>(&dest),
        sizeof(dest));
}

// Returns 0 if no winner yet, 1 if X wins, 2 if O wins
std::uint8_t checkWinner(const char (&board)[9])
{
    static constexpr int kLines[8][3] = {
        {0, 1, 2}, {3, 4, 5}, {6, 7, 8}, // rows
        {0, 3, 6}, {1, 4, 7}, {2, 5, 8}, // cols
        {0, 4, 8}, {2, 4, 6}             // diagonals
    };

    for (const auto& line : kLines)
    {
        char a = board[line[0]];
        if (a != '.' && a == board[line[1]] && a == board[line[2]])
        {
            return (a == 'X') ? 1 : 2;
        }
    }
    return 0;
}

bool isBoardFull(const char (&board)[9])
{
    for (char c : board)
    {
        if (c == '.')
        {
            return false;
        }
    }
    return true;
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

    int opt = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    unsigned short port = 12345;

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = INADDR_ANY;

    int rv = bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(sockaddr_in));
    if (rv == -1)
    {
        std::cerr << "Error binding socket: " << std::strerror(errno) << std::endl;
        close(sock);
        Cleanup();
        return 1;
    }

    std::cout << "UDP Tic-Tac-Toe server listening on 0.0.0.0:" << port << std::endl;

    std::array<sockaddr_in, 2> players{};
    std::array<bool, 2> hasPlayer{false, false};
    char board[9]{'.', '.', '.', '.', '.', '.', '.', '.', '.'};
    std::uint8_t currentTurn = 0; // 0 until both players join

    while (true)
    {
        sockaddr_in clientAddr{};
        socklen_t clientAddrLen = sizeof(clientAddr);
        ttt::ClientPacket req{};

        ssize_t bytes = recvfrom(
            sock,
            reinterpret_cast<char*>(&req),
            static_cast<netsize_t>(sizeof(req)),
            0,
            reinterpret_cast<sockaddr*>(&clientAddr),
            &clientAddrLen);

        if (bytes < static_cast<ssize_t>(sizeof(req)))
        {
            continue;
        }

        // Определяем, от какого игрока пришел пакет (по запомненному адресу)
        std::uint8_t senderPlayer = 0;
        if (hasPlayer[0] && sameEndpoint(clientAddr, players[0]))
        {
            senderPlayer = 1;
        }
        else if (hasPlayer[1] && sameEndpoint(clientAddr, players[1]))
        {
            senderPlayer = 2;
        }

        // Если адрес незнакомый — регистрируем как свободного игрока или отклоняем
        if (senderPlayer == 0)
        {
            if (!hasPlayer[0])
            {
                players[0] = clientAddr;
                hasPlayer[0] = true;
                senderPlayer = 1;

                std::cout << "Player 1 (X) joined from " << formatEndpoint(clientAddr) << std::endl;

                ttt::ServerPacket resp{};
                resp.type = static_cast<std::uint8_t>(ttt::ServerMsgType::Assigned);
                resp.playerNum = 1;
                resp.currentTurn = 0; // Ожидаем второго игрока
                std::memcpy(resp.board, board, sizeof(board));
                sendPacket(sock, players[0], resp);
                continue;
            }
            else if (!hasPlayer[1])
            {
                players[1] = clientAddr;
                hasPlayer[1] = true;
                senderPlayer = 2;
                currentTurn = 1; // Первым ходит Игрок 1 (X)

                std::cout << "Player 2 (O) joined from " << formatEndpoint(clientAddr) << std::endl;
                std::cout << "Both players connected! Game started." << std::endl;

                ttt::ServerPacket assignP2{};
                assignP2.type = static_cast<std::uint8_t>(ttt::ServerMsgType::Assigned);
                assignP2.playerNum = 2;
                assignP2.currentTurn = currentTurn;
                std::memcpy(assignP2.board, board, sizeof(board));
                sendPacket(sock, players[1], assignP2);

                // Уведомляем обоих игроков о начале игры и ходе Игрока 1
                ttt::ServerPacket startState{};
                startState.type = static_cast<std::uint8_t>(ttt::ServerMsgType::State);
                startState.currentTurn = currentTurn;
                std::memcpy(startState.board, board, sizeof(board));

                startState.playerNum = 1;
                sendPacket(sock, players[0], startState);
                startState.playerNum = 2;
                sendPacket(sock, players[1], startState);
                continue;
            }
            else
            {
                std::cout << "Rejected packet from unknown address: "
                          << formatEndpoint(clientAddr) << std::endl;
                ttt::ServerPacket rej{};
                rej.type = static_cast<std::uint8_t>(ttt::ServerMsgType::Rejected);
                sendPacket(sock, clientAddr, rej);
                continue;
            }
        }

        // Обработка повторного Join от уже подключенного игрока
        if (req.type == static_cast<std::uint8_t>(ttt::ClientMsgType::Join))
        {
            ttt::ServerPacket resp{};
            resp.type = static_cast<std::uint8_t>(ttt::ServerMsgType::Assigned);
            resp.playerNum = senderPlayer;
            resp.currentTurn = currentTurn;
            std::memcpy(resp.board, board, sizeof(board));
            sendPacket(sock, clientAddr, resp);
            continue;
        }

        // Обработка хода
        if (req.type == static_cast<std::uint8_t>(ttt::ClientMsgType::Move))
        {
            auto sendInvalid = [&](ttt::InvalidReason reason) {
                ttt::ServerPacket inv{};
                inv.type = static_cast<std::uint8_t>(ttt::ServerMsgType::InvalidMove);
                inv.playerNum = senderPlayer;
                inv.currentTurn = currentTurn;
                inv.reasonOrWinner = static_cast<std::uint8_t>(reason);
                std::memcpy(inv.board, board, sizeof(board));
                sendPacket(sock, clientAddr, inv);
            };

            if (!hasPlayer[0] || !hasPlayer[1])
            {
                sendInvalid(ttt::InvalidReason::WaitingForOpponent);
                continue;
            }
            if (req.playerNum != senderPlayer)
            {
                sendInvalid(ttt::InvalidReason::WrongPlayerNumber);
                continue;
            }
            if (senderPlayer != currentTurn)
            {
                sendInvalid(ttt::InvalidReason::NotYourTurn);
                continue;
            }
            if (req.position < 1 || req.position > 9)
            {
                std::cout << "Player " << static_cast<int>(senderPlayer)
                          << " attempted out-of-bounds move: " << static_cast<int>(req.position) << std::endl;
                sendInvalid(ttt::InvalidReason::OutOfBounds);
                continue;
            }

            std::size_t idx = static_cast<std::size_t>(req.position - 1);
            if (board[idx] != '.')
            {
                std::cout << "Player " << static_cast<int>(senderPlayer)
                          << " attempted move on occupied cell: " << static_cast<int>(req.position) << std::endl;
                sendInvalid(ttt::InvalidReason::CellOccupied);
                continue;
            }

            board[idx] = ttt::symbolForPlayer(senderPlayer);
            std::cout << "Player " << static_cast<int>(senderPlayer)
                      << " (" << ttt::symbolForPlayer(senderPlayer)
                      << ") placed at cell " << static_cast<int>(req.position) << std::endl;
            ttt::printBoard(board);

            std::uint8_t winner = checkWinner(board);
            bool draw = (winner == 0 && isBoardFull(board));

            if (winner != 0 || draw)
            {
                ttt::ServerPacket over{};
                over.type = static_cast<std::uint8_t>(ttt::ServerMsgType::GameOver);
                over.currentTurn = 0;
                over.reasonOrWinner = winner; // 0 = Draw, 1 = P1, 2 = P2
                std::memcpy(over.board, board, sizeof(board));

                std::string info = (winner != 0)
                                       ? formatEndpoint(players[winner - 1])
                                       : "DRAW";
                std::strncpy(over.winnerAddr, info.c_str(), sizeof(over.winnerAddr) - 1);

                over.playerNum = 1;
                sendPacket(sock, players[0], over);
                over.playerNum = 2;
                sendPacket(sock, players[1], over);

                if (winner != 0)
                {
                    std::cout << "Game Over! Winner: Player " << static_cast<int>(winner)
                              << " (" << ttt::symbolForPlayer(winner) << ") [" << info << "]" << std::endl;
                }
                else
                {
                    std::cout << "Game Over! Result: Draw." << std::endl;
                }
                break;
            }

            currentTurn = (currentTurn == 1) ? 2 : 1;

            ttt::ServerPacket state{};
            state.type = static_cast<std::uint8_t>(ttt::ServerMsgType::State);
            state.currentTurn = currentTurn;
            std::memcpy(state.board, board, sizeof(board));

            state.playerNum = 1;
            sendPacket(sock, players[0], state);
            state.playerNum = 2;
            sendPacket(sock, players[1], state);
        }
    }

    close(sock);
    Cleanup();
    return 0;
}
