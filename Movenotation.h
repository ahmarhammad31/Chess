#pragma once
#include "ChessBoard.h"
#include <string>

std::string MoveToSAN(ChessBoard& before, ChessBoard& after, const Move& move, PieceColor mover);