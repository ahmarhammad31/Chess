#include "AIPlayer.h"
#include <cstdlib>
#include <algorithm>
#include <limits>

namespace {

    int PieceValue(PieceType t) {
        switch (t) {
        case PieceType::Pawn:   return 100;
        case PieceType::Knight: return 320;
        case PieceType::Bishop: return 330;
        case PieceType::Rook:   return 500;
        case PieceType::Queen:  return 900;
        case PieceType::King:   return 20000;
        default: return 0;
        }
    }

    // Simplified piece-square tables, indexed [row][col] from White's perspective
    // (row 0 = rank 1). Values are in centipawns and nudge the AI toward
    // standard-looking development instead of just counting material.
    const int pawnPST[8][8] = {
        {  0,  0,  0,  0,  0,  0,  0,  0 },
        {  5, 10, 10,-20,-20, 10, 10,  5 },
        {  5, -5,-10,  0,  0,-10, -5,  5 },
        {  0,  0,  0, 20, 20,  0,  0,  0 },
        {  5,  5, 10, 25, 25, 10,  5,  5 },
        { 10, 10, 20, 30, 30, 20, 10, 10 },
        { 50, 50, 50, 50, 50, 50, 50, 50 },
        {  0,  0,  0,  0,  0,  0,  0,  0 }
    };
    const int knightPST[8][8] = {
        { -50,-40,-30,-30,-30,-30,-40,-50 },
        { -40,-20,  0,  5,  5,  0,-20,-40 },
        { -30,  5, 10, 15, 15, 10,  5,-30 },
        { -30,  0, 15, 20, 20, 15,  0,-30 },
        { -30,  5, 15, 20, 20, 15,  5,-30 },
        { -30,  0, 10, 15, 15, 10,  0,-30 },
        { -40,-20,  0,  0,  0,  0,-20,-40 },
        { -50,-40,-30,-30,-30,-30,-40,-50 }
    };
    const int bishopPST[8][8] = {
        { -20,-10,-10,-10,-10,-10,-10,-20 },
        { -10,  5,  0,  0,  0,  0,  5,-10 },
        { -10, 10, 10, 10, 10, 10, 10,-10 },
        { -10,  0, 10, 10, 10, 10,  0,-10 },
        { -10,  5,  5, 10, 10,  5,  5,-10 },
        { -10,  0,  5, 10, 10,  5,  0,-10 },
        { -10,  0,  0,  0,  0,  0,  0,-10 },
        { -20,-10,-10,-10,-10,-10,-10,-20 }
    };
    const int rookPST[8][8] = {
        {  0,  0,  0,  5,  5,  0,  0,  0 },
        { -5,  0,  0,  0,  0,  0,  0, -5 },
        { -5,  0,  0,  0,  0,  0,  0, -5 },
        { -5,  0,  0,  0,  0,  0,  0, -5 },
        { -5,  0,  0,  0,  0,  0,  0, -5 },
        { -5,  0,  0,  0,  0,  0,  0, -5 },
        {  5, 10, 10, 10, 10, 10, 10,  5 },
        {  0,  0,  0,  0,  0,  0,  0,  0 }
    };
    const int queenPST[8][8] = {
        { -20,-10,-10, -5, -5,-10,-10,-20 },
        { -10,  0,  5,  0,  0,  0,  0,-10 },
        { -10,  5,  5,  5,  5,  5,  0,-10 },
        {   0,  0,  5,  5,  5,  5,  0, -5 },
        {  -5,  0,  5,  5,  5,  5,  0, -5 },
        { -10,  0,  5,  5,  5,  5,  0,-10 },
        { -10,  0,  0,  0,  0,  0,  0,-10 },
        { -20,-10,-10, -5, -5,-10,-10,-20 }
    };
    const int kingPST[8][8] = {
        {  20, 30, 10,  0,  0, 10, 30, 20 },
        {  20, 20,  0,  0,  0,  0, 20, 20 },
        { -10,-20,-20,-20,-20,-20,-20,-10 },
        { -20,-30,-30,-40,-40,-30,-30,-20 },
        { -30,-40,-40,-50,-50,-40,-40,-30 },
        { -30,-40,-40,-50,-50,-40,-40,-30 },
        { -30,-40,-40,-50,-50,-40,-40,-30 },
        { -30,-40,-40,-50,-50,-40,-40,-30 }
    };

    int PieceSquareValue(PieceType type, PieceColor color, int row, int col) {
        int r = (color == PieceColor::White) ? row : (7 - row);
        switch (type) {
        case PieceType::Pawn:   return pawnPST[r][col];
        case PieceType::Knight: return knightPST[r][col];
        case PieceType::Bishop: return bishopPST[r][col];
        case PieceType::Rook:   return rookPST[r][col];
        case PieceType::Queen:  return queenPST[r][col];
        case PieceType::King:   return kingPST[r][col];
        default: return 0;
        }
    }

    // Positive = good for White, negative = good for Black.
    int Evaluate(ChessBoard& board) {
        int score = 0;
        for (int r = 0; r < 8; r++) {
            for (int c = 0; c < 8; c++) {
                Piece p = board.GetPiece(r, c);
                if (p.type == PieceType::None) continue;
                int val = PieceValue(p.type) + PieceSquareValue(p.type, p.color, r, c);
                score += (p.color == PieceColor::White) ? val : -val;
            }
        }
        return score;
    }

    PieceColor Opposite(PieceColor c) {
        return c == PieceColor::White ? PieceColor::Black : PieceColor::White;
    }

    bool IsCaptureMove(ChessBoard& board, const Move& m) {
        return board.GetPiece(m.to).type != PieceType::None || m.isEnPassant;
    }

    void OrderMoves(ChessBoard& board, std::vector<Move>& moves) {
        // Cheap move ordering (captures first) so alpha-beta prunes more branches.
        std::stable_sort(moves.begin(), moves.end(), [&board](const Move& a, const Move& b) {
            return IsCaptureMove(board, a) && !IsCaptureMove(board, b);
            });
    }

    // Negamax with alpha-beta pruning. Returns a score relative to `color`
    // (positive = good for `color`, regardless of which side that is).
    int Negamax(ChessBoard& board, int depth, int alpha, int beta, PieceColor color) {
        std::vector<Move> moves = board.GetAllLegalMoves(color);

        if (moves.empty()) {
            if (board.IsInCheck(color)) return -100000 - depth; // being checkmated: worse the sooner it happens
            return 0; // stalemate
        }

        if (depth == 0) {
            int eval = Evaluate(board);
            return (color == PieceColor::White) ? eval : -eval;
        }

        OrderMoves(board, moves);

        int best = std::numeric_limits<int>::min() + 1;
        for (auto& m : moves) {
            ChessBoard next = board;
            next.MakeMove(m);
            int score = -Negamax(next, depth - 1, -beta, -alpha, Opposite(color));
            if (score > best) best = score;
            if (best > alpha) alpha = best;
            if (alpha >= beta) break; // beta cutoff
        }
        return best;
    }

} // namespace

bool GetRandomAIMove(ChessBoard& board, PieceColor aiColor, Move& outMove) {
    std::vector<Move> allMoves = board.GetAllLegalMoves(aiColor);
    if (allMoves.empty()) return false;
    int idx = rand() % allMoves.size();
    outMove = allMoves[idx];
    return true;
}

bool GetBestAIMove(ChessBoard& board, PieceColor aiColor, int depth, Move& outMove) {
    std::vector<Move> moves = board.GetAllLegalMoves(aiColor);
    if (moves.empty()) return false;
    if (depth < 1) depth = 1;

    OrderMoves(board, moves);

    int alpha = std::numeric_limits<int>::min() + 1;
    int beta = std::numeric_limits<int>::max() - 1;
    int bestScore = std::numeric_limits<int>::min() + 1;
    Move bestMove = moves[0];

    for (auto& m : moves) {
        ChessBoard next = board;
        next.MakeMove(m);
        int score = -Negamax(next, depth - 1, -beta, -alpha, Opposite(aiColor));
        if (score > bestScore) {
            bestScore = score;
            bestMove = m;
        }
        if (bestScore > alpha) alpha = bestScore;
    }

    outMove = bestMove;
    return true;
}