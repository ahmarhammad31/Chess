#include "ChessBoard.h"
#include <cstdlib>

static PieceColor Opposite(PieceColor c) {
    return c == PieceColor::White ? PieceColor::Black : PieceColor::White;
}

ChessBoard::ChessBoard() {
    Reset();
}

void ChessBoard::Reset() {
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 8; c++)
            board[r][c] = Piece();

    PieceType backRank[8] = {
        PieceType::Rook, PieceType::Knight, PieceType::Bishop, PieceType::Queen,
        PieceType::King, PieceType::Bishop, PieceType::Knight, PieceType::Rook
    };

    for (int c = 0; c < 8; c++) {
        board[0][c] = { backRank[c], PieceColor::White };
        board[1][c] = { PieceType::Pawn, PieceColor::White };
        board[6][c] = { PieceType::Pawn, PieceColor::Black };
        board[7][c] = { backRank[c], PieceColor::Black };
    }

    turn = PieceColor::White;
    whiteKingMoved = blackKingMoved = false;
    whiteRookKingsideMoved = whiteRookQueensideMoved = false;
    blackRookKingsideMoved = blackRookQueensideMoved = false;
    enPassantTarget = { -1, -1 };
    lastMoveFrom = { -1, -1 };
    lastMoveTo = { -1, -1 };
    halfmoveClock = 0;
}

Piece ChessBoard::GetPiece(int row, int col) const { return board[row][col]; }
Piece ChessBoard::GetPiece(Position pos) const { return board[pos.row][pos.col]; }
bool ChessBoard::InBounds(int row, int col) const { return row >= 0 && row < 8 && col >= 0 && col < 8; }

// ---------------- Move generation ----------------

void ChessBoard::GeneratePawnMoves(Position from, std::vector<Move>& moves) {
    Piece pawn = GetPiece(from);
    int dir = (pawn.color == PieceColor::White) ? 1 : -1;
    int startRow = (pawn.color == PieceColor::White) ? 1 : 6;
    int promoRow = (pawn.color == PieceColor::White) ? 7 : 0;

    int oneRow = from.row + dir;
    if (InBounds(oneRow, from.col) && board[oneRow][from.col].type == PieceType::None) {
        if (oneRow == promoRow) {
            Move m; m.from = from; m.to = { oneRow, from.col }; m.isPromotion = true;
            moves.push_back(m);
        }
        else {
            moves.push_back({ from, { oneRow, from.col } });
        }
        int twoRow = from.row + 2 * dir;
        if (from.row == startRow && board[twoRow][from.col].type == PieceType::None) {
            moves.push_back({ from, { twoRow, from.col } });
        }
    }

    for (int dc : { -1, 1 }) {
        int nc = from.col + dc;
        if (!InBounds(oneRow, nc)) continue;
        Piece target = board[oneRow][nc];
        if (target.type != PieceType::None && target.color != pawn.color) {
            if (oneRow == promoRow) {
                Move m; m.from = from; m.to = { oneRow, nc }; m.isPromotion = true;
                moves.push_back(m);
            }
            else {
                moves.push_back({ from, { oneRow, nc } });
            }
        }
        else if (enPassantTarget.row == oneRow && enPassantTarget.col == nc) {
            Move m; m.from = from; m.to = { oneRow, nc }; m.isEnPassant = true;
            moves.push_back(m);
        }
    }
}

void ChessBoard::GenerateKnightMoves(Position from, std::vector<Move>& moves) {
    Piece knight = GetPiece(from);
    int dr[8] = { -2,-2,-1,-1,1,1,2,2 };
    int dc[8] = { -1,1,-2,2,-2,2,-1,1 };
    for (int i = 0; i < 8; i++) {
        int nr = from.row + dr[i], nc = from.col + dc[i];
        if (!InBounds(nr, nc)) continue;
        Piece target = board[nr][nc];
        if (target.type == PieceType::None || target.color != knight.color)
            moves.push_back({ from, { nr, nc } });
    }
}

void ChessBoard::GenerateSlidingMoves(Position from, std::vector<Move>& moves, const std::vector<std::pair<int, int>>& directions) {
    Piece p = GetPiece(from);
    for (auto& d : directions) {
        int nr = from.row + d.first, nc = from.col + d.second;
        while (InBounds(nr, nc)) {
            Piece target = board[nr][nc];
            if (target.type == PieceType::None) {
                moves.push_back({ from, { nr, nc } });
            }
            else {
                if (target.color != p.color) moves.push_back({ from, { nr, nc } });
                break;
            }
            nr += d.first; nc += d.second;
        }
    }
}

void ChessBoard::GenerateKingMoves(Position from, std::vector<Move>& moves) {
    Piece king = GetPiece(from);
    int dr[8] = { -1,-1,-1,0,0,1,1,1 };
    int dc[8] = { -1,0,1,-1,1,-1,0,1 };
    for (int i = 0; i < 8; i++) {
        int nr = from.row + dr[i], nc = from.col + dc[i];
        if (!InBounds(nr, nc)) continue;
        Piece target = board[nr][nc];
        if (target.type == PieceType::None || target.color != king.color)
            moves.push_back({ from, { nr, nc } });
    }

    bool kingMoved = (king.color == PieceColor::White) ? whiteKingMoved : blackKingMoved;
    if (!kingMoved && !IsInCheck(king.color)) {
        int row = from.row;

        bool rMovedK = (king.color == PieceColor::White) ? whiteRookKingsideMoved : blackRookKingsideMoved;
        Piece rookK = board[row][7];
        if (!rMovedK && rookK.type == PieceType::Rook && rookK.color == king.color &&
            board[row][5].type == PieceType::None && board[row][6].type == PieceType::None &&
            !IsSquareAttacked({ row, 5 }, Opposite(king.color)) &&
            !IsSquareAttacked({ row, 6 }, Opposite(king.color))) {
            Move m; m.from = from; m.to = { row, 6 }; m.isCastling = true;
            moves.push_back(m);
        }

        bool rMovedQ = (king.color == PieceColor::White) ? whiteRookQueensideMoved : blackRookQueensideMoved;
        Piece rookQ = board[row][0];
        if (!rMovedQ && rookQ.type == PieceType::Rook && rookQ.color == king.color &&
            board[row][1].type == PieceType::None && board[row][2].type == PieceType::None && board[row][3].type == PieceType::None &&
            !IsSquareAttacked({ row, 2 }, Opposite(king.color)) &&
            !IsSquareAttacked({ row, 3 }, Opposite(king.color))) {
            Move m; m.from = from; m.to = { row, 2 }; m.isCastling = true;
            moves.push_back(m);
        }
    }
}

std::vector<Move> ChessBoard::GetPseudoLegalMoves(Position from) {
    std::vector<Move> moves;
    Piece p = GetPiece(from);
    switch (p.type) {
    case PieceType::Pawn:   GeneratePawnMoves(from, moves); break;
    case PieceType::Knight: GenerateKnightMoves(from, moves); break;
    case PieceType::Bishop: GenerateSlidingMoves(from, moves, { {1,1},{1,-1},{-1,1},{-1,-1} }); break;
    case PieceType::Rook:   GenerateSlidingMoves(from, moves, { {1,0},{-1,0},{0,1},{0,-1} }); break;
    case PieceType::Queen:  GenerateSlidingMoves(from, moves, { {1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1} }); break;
    case PieceType::King:   GenerateKingMoves(from, moves); break;
    default: break;
    }
    return moves;
}

std::vector<Move> ChessBoard::GetLegalMoves(Position from) {
    std::vector<Move> legal;
    Piece p = GetPiece(from);
    if (p.type == PieceType::None) return legal;

    std::vector<Move> pseudo = GetPseudoLegalMoves(from);
    for (auto& m : pseudo) {
        ChessBoard temp = *this;
        temp.ExecuteMove(m);
        if (!temp.IsInCheck(p.color)) legal.push_back(m);
    }
    return legal;
}

std::vector<Move> ChessBoard::GetAllLegalMoves(PieceColor color) {
    std::vector<Move> all;
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 8; c++)
            if (board[r][c].color == color) {
                auto m = GetLegalMoves({ r, c });
                all.insert(all.end(), m.begin(), m.end());
            }
    return all;
}

// ---------------- Check / checkmate ----------------

bool ChessBoard::IsSquareAttacked(Position pos, PieceColor byColor) {
    int dir = (byColor == PieceColor::White) ? 1 : -1;
    int pr = pos.row - dir;
    for (int dc : { -1, 1 }) {
        int pc = pos.col + dc;
        if (InBounds(pr, pc)) {
            Piece p = board[pr][pc];
            if (p.type == PieceType::Pawn && p.color == byColor) return true;
        }
    }

    int dr[8] = { -2,-2,-1,-1,1,1,2,2 };
    int dcArr[8] = { -1,1,-2,2,-2,2,-1,1 };
    for (int i = 0; i < 8; i++) {
        int nr = pos.row + dr[i], nc = pos.col + dcArr[i];
        if (InBounds(nr, nc)) {
            Piece p = board[nr][nc];
            if (p.type == PieceType::Knight && p.color == byColor) return true;
        }
    }

    for (int r = -1; r <= 1; r++)
        for (int c = -1; c <= 1; c++) {
            if (r == 0 && c == 0) continue;
            int nr = pos.row + r, nc = pos.col + c;
            if (InBounds(nr, nc)) {
                Piece p = board[nr][nc];
                if (p.type == PieceType::King && p.color == byColor) return true;
            }
        }

    std::vector<std::pair<int, int>> rookDirs = { {1,0},{-1,0},{0,1},{0,-1} };
    for (auto& d : rookDirs) {
        int nr = pos.row + d.first, nc = pos.col + d.second;
        while (InBounds(nr, nc)) {
            Piece p = board[nr][nc];
            if (p.type != PieceType::None) {
                if (p.color == byColor && (p.type == PieceType::Rook || p.type == PieceType::Queen)) return true;
                break;
            }
            nr += d.first; nc += d.second;
        }
    }

    std::vector<std::pair<int, int>> bishopDirs = { {1,1},{1,-1},{-1,1},{-1,-1} };
    for (auto& d : bishopDirs) {
        int nr = pos.row + d.first, nc = pos.col + d.second;
        while (InBounds(nr, nc)) {
            Piece p = board[nr][nc];
            if (p.type != PieceType::None) {
                if (p.color == byColor && (p.type == PieceType::Bishop || p.type == PieceType::Queen)) return true;
                break;
            }
            nr += d.first; nc += d.second;
        }
    }

    return false;
}

Position ChessBoard::FindKing(PieceColor color) {
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 8; c++)
            if (board[r][c].type == PieceType::King && board[r][c].color == color) return { r, c };
    return { -1, -1 };
}

bool ChessBoard::IsInCheck(PieceColor color) {
    Position kingPos = FindKing(color);
    return IsSquareAttacked(kingPos, Opposite(color));
}

bool ChessBoard::IsCheckmate(PieceColor color) {
    return IsInCheck(color) && GetAllLegalMoves(color).empty();
}

bool ChessBoard::IsStalemate(PieceColor color) {
    return !IsInCheck(color) && GetAllLegalMoves(color).empty();
}

// ---------------- Applying moves ----------------

void ChessBoard::ExecuteMove(const Move& move) {
    Piece moving = board[move.from.row][move.from.col];
    bool isCapture = (board[move.to.row][move.to.col].type != PieceType::None) || move.isEnPassant;

    if (moving.type == PieceType::Pawn || isCapture) halfmoveClock = 0;
    else halfmoveClock++;

    if (move.isEnPassant) {
        int capturedRow = move.from.row;
        board[capturedRow][move.to.col] = Piece();
    }

    board[move.to.row][move.to.col] = moving;
    board[move.from.row][move.from.col] = Piece();

    if (move.isPromotion) {
        board[move.to.row][move.to.col].type = move.promotionType;
    }

    if (move.isCastling) {
        int row = move.from.row;
        if (move.to.col == 6) {
            board[row][5] = board[row][7];
            board[row][7] = Piece();
        }
        else if (move.to.col == 2) {
            board[row][3] = board[row][0];
            board[row][0] = Piece();
        }
    }

    Position newEnPassant{ -1, -1 };
    if (moving.type == PieceType::Pawn && std::abs(move.to.row - move.from.row) == 2) {
        newEnPassant = { (move.from.row + move.to.row) / 2, move.from.col };
    }
    enPassantTarget = newEnPassant;

    if (moving.type == PieceType::King) {
        if (moving.color == PieceColor::White) whiteKingMoved = true; else blackKingMoved = true;
    }
    if (moving.type == PieceType::Rook) {
        if (moving.color == PieceColor::White) {
            if (move.from.row == 0 && move.from.col == 0) whiteRookQueensideMoved = true;
            if (move.from.row == 0 && move.from.col == 7) whiteRookKingsideMoved = true;
        }
        else {
            if (move.from.row == 7 && move.from.col == 0) blackRookQueensideMoved = true;
            if (move.from.row == 7 && move.from.col == 7) blackRookKingsideMoved = true;
        }
    }
    if (move.to.row == 0 && move.to.col == 0) whiteRookQueensideMoved = true;
    if (move.to.row == 0 && move.to.col == 7) whiteRookKingsideMoved = true;
    if (move.to.row == 7 && move.to.col == 0) blackRookQueensideMoved = true;
    if (move.to.row == 7 && move.to.col == 7) blackRookKingsideMoved = true;

    lastMoveFrom = move.from;
    lastMoveTo = move.to;

    turn = Opposite(turn);
}

bool ChessBoard::MakeMove(const Move& move) {
    ExecuteMove(move);
    return true;
}

// ---------------- Position key (for repetition detection) ----------------

std::string ChessBoard::GetPositionKey() const {
    std::string key;
    key.reserve(80);

    static const char whiteChars[7] = { '.', 'P','N','B','R','Q','K' };
    static const char blackChars[7] = { '.', 'p','n','b','r','q','k' };

    for (int r = 0; r < 8; r++) {
        for (int c = 0; c < 8; c++) {
            const Piece& p = board[r][c];
            int idx = (int)p.type;
            key += (p.color == PieceColor::Black) ? blackChars[idx] : whiteChars[idx];
        }
    }

    key += (turn == PieceColor::White) ? 'w' : 'b';
    key += whiteKingMoved ? '0' : '1';
    key += whiteRookKingsideMoved ? '0' : '1';
    key += whiteRookQueensideMoved ? '0' : '1';
    key += blackKingMoved ? '0' : '1';
    key += blackRookKingsideMoved ? '0' : '1';
    key += blackRookQueensideMoved ? '0' : '1';
    key += '|';
    key += std::to_string(enPassantTarget.row);
    key += ',';
    key += std::to_string(enPassantTarget.col);

    return key;
}