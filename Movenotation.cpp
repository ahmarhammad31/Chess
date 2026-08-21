#include "MoveNotation.h"

namespace {

    char FileChar(int col) { return char('a' + col); }
    char RankChar(int row) { return char('1' + row); }

    std::string SquareName(Position p) {
        std::string s;
        s += FileChar(p.col);
        s += RankChar(p.row);
        return s;
    }

    char PieceLetter(PieceType t) {
        switch (t) {
        case PieceType::Knight: return 'N';
        case PieceType::Bishop: return 'B';
        case PieceType::Rook:   return 'R';
        case PieceType::Queen:  return 'Q';
        case PieceType::King:   return 'K';
        default: return 0;
        }
    }

} // namespace

std::string MoveToSAN(ChessBoard& before, ChessBoard& after, const Move& move, PieceColor mover) {
    PieceColor opp = (mover == PieceColor::White) ? PieceColor::Black : PieceColor::White;

    if (move.isCastling) {
        std::string san = (move.to.col == 6) ? "O-O" : "O-O-O";
        if (after.IsCheckmate(opp)) san += "#";
        else if (after.IsInCheck(opp)) san += "+";
        return san;
    }

    Piece movingPiece = before.GetPiece(move.from);
    bool isCapture = before.GetPiece(move.to).type != PieceType::None || move.isEnPassant;

    std::string san;

    if (movingPiece.type == PieceType::Pawn) {
        if (isCapture) {
            san += FileChar(move.from.col);
            san += 'x';
        }
        san += SquareName(move.to);
        if (move.isPromotion) {
            san += '=';
            san += PieceLetter(move.promotionType);
        }
    }
    else {
        san += PieceLetter(movingPiece.type);

        // Disambiguate from other same-type pieces that could also reach the
        // destination square (e.g. "Nbd7" when two knights can go to d7).
        std::vector<Move> siblings = before.GetAllLegalMoves(mover);
        bool sameFile = false, sameRank = false, ambiguous = false;
        for (auto& other : siblings) {
            bool sameDest = other.to.row == move.to.row && other.to.col == move.to.col;
            bool sameOrigin = other.from.row == move.from.row && other.from.col == move.from.col;
            if (!sameDest || sameOrigin) continue;

            Piece otherPiece = before.GetPiece(other.from);
            if (otherPiece.type == movingPiece.type) {
                ambiguous = true;
                if (other.from.col == move.from.col) sameFile = true;
                if (other.from.row == move.from.row) sameRank = true;
            }
        }
        if (ambiguous) {
            if (!sameFile) san += FileChar(move.from.col);
            else if (!sameRank) san += RankChar(move.from.row);
            else { san += FileChar(move.from.col); san += RankChar(move.from.row); }
        }

        if (isCapture) san += 'x';
        san += SquareName(move.to);
    }

    if (after.IsCheckmate(opp)) san += "#";
    else if (after.IsInCheck(opp)) san += "+";

    return san;
}