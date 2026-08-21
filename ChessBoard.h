#pragma once
#include "Types.h"
#include <vector>
#include <utility>
#include <string>

class ChessBoard {
public:
    ChessBoard();

    void Reset();
    Piece GetPiece(int row, int col) const;
    Piece GetPiece(Position pos) const;

    PieceColor turn;

    std::vector<Move> GetLegalMoves(Position from);
    std::vector<Move> GetAllLegalMoves(PieceColor color);
    bool MakeMove(const Move& move);

    bool IsInCheck(PieceColor color);
    bool IsCheckmate(PieceColor color);
    bool IsStalemate(PieceColor color);

    Position lastMoveFrom{ -1, -1 };
    Position lastMoveTo{ -1, -1 };

    // Counts half-moves (plies) since the last pawn move or capture.
    // Reaching 100 (50 full moves each) means the fifty-move rule applies.
    int halfmoveClock = 0;
    bool IsFiftyMoveRule() const { return halfmoveClock >= 100; }

    // A string that uniquely identifies this position (piece placement, side to
    // move, castling rights, en-passant target) for threefold-repetition checks.
    std::string GetPositionKey() const;

private:
    Piece board[8][8];

    bool whiteKingMoved, blackKingMoved;
    bool whiteRookKingsideMoved, whiteRookQueensideMoved;
    bool blackRookKingsideMoved, blackRookQueensideMoved;

    Position enPassantTarget{ -1, -1 };

    std::vector<Move> GetPseudoLegalMoves(Position from);
    void GeneratePawnMoves(Position from, std::vector<Move>& moves);
    void GenerateKnightMoves(Position from, std::vector<Move>& moves);
    void GenerateSlidingMoves(Position from, std::vector<Move>& moves, const std::vector<std::pair<int, int>>& directions);
    void GenerateKingMoves(Position from, std::vector<Move>& moves);

    bool IsSquareAttacked(Position pos, PieceColor byColor);
    Position FindKing(PieceColor color);
    bool InBounds(int row, int col) const;

    void ExecuteMove(const Move& move);
};