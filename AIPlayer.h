#pragma once
#include "ChessBoard.h"

bool GetRandomAIMove(ChessBoard& board, PieceColor aiColor, Move& outMove);

bool GetBestAIMove(ChessBoard& board, PieceColor aiColor, int depth, Move& outMove);