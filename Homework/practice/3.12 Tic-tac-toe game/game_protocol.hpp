#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>

namespace ttt
{

enum class ClientMsgType : std::uint8_t
{
    Join = 1,
    Move = 2
};

enum class ServerMsgType : std::uint8_t
{
    Assigned = 1,
    State = 2,
    InvalidMove = 3,
    GameOver = 4,
    Rejected = 5
};

enum class InvalidReason : std::uint8_t
{
    None = 0,
    WaitingForOpponent = 1,
    NotYourTurn = 2,
    OutOfBounds = 3,
    CellOccupied = 4,
    WrongPlayerNumber = 5
};

#pragma pack(push, 1)
struct ClientPacket
{
    std::uint8_t type{0};
    std::uint8_t playerNum{0}; // 1 or 2
    std::uint8_t position{0};  // 1..9 (1-based cell index on 3x3 board)
};

struct ServerPacket
{
    std::uint8_t type{0};
    std::uint8_t playerNum{0};     // Assigned player number (1 or 2)
    std::uint8_t currentTurn{0};   // 0 = waiting/finished, 1 = P1, 2 = P2
    std::uint8_t reasonOrWinner{0}; // InvalidReason for InvalidMove; 0=Draw, 1=P1, 2=P2 for GameOver
    char board[9]{'.', '.', '.', '.', '.', '.', '.', '.', '.'};
    char winnerAddr[32]{};         // Winner's "ip:port" or "DRAW"
};
#pragma pack(pop)

inline char symbolForPlayer(std::uint8_t playerNum)
{
    return (playerNum == 1) ? 'X' : 'O';
}

inline void printBoard(const char (&board)[9])
{
    std::cout << "\n";
    for (int row = 0; row < 3; ++row)
    {
        std::cout << " ";
        for (int col = 0; col < 3; ++col)
        {
            int idx = row * 3 + col;
            char cell = board[idx];
            if (cell == '.')
            {
                std::cout << (idx + 1);
            }
            else
            {
                std::cout << cell;
            }
            if (col < 2)
            {
                std::cout << " | ";
            }
        }
        std::cout << "\n";
        if (row < 2)
        {
            std::cout << "---+---+---\n";
        }
    }
    std::cout << std::endl;
}

inline const char* invalidReasonText(std::uint8_t reason)
{
    switch (static_cast<InvalidReason>(reason))
    {
    case InvalidReason::WaitingForOpponent:
        return "Waiting for the second player to join.";
    case InvalidReason::NotYourTurn:
        return "It is not your turn.";
    case InvalidReason::OutOfBounds:
        return "Position is out of bounds (choose 1..9).";
    case InvalidReason::CellOccupied:
        return "That cell is already occupied.";
    case InvalidReason::WrongPlayerNumber:
        return "Invalid player number.";
    default:
        return "Invalid move.";
    }
}

} // namespace ttt
