#include "PieceRenderer.h"

static void GetPieceColors(PieceColor color, Color& fill, Color& outline, Color& text) {
    if (color == PieceColor::White) {
        fill = Color{ 240, 240, 235, 255 };
        outline = Color{ 60, 60, 60, 255 };
        text = Color{ 30, 30, 30, 255 };
    }
    else {
        fill = Color{ 45, 45, 48, 255 };
        outline = Color{ 220, 220, 220, 255 };
        text = Color{ 235, 235, 235, 255 };
    }
}

static const char* PieceLetter(PieceType type) {
    switch (type) {
    case PieceType::King:   return "K";
    case PieceType::Queen:  return "Q";
    case PieceType::Rook:   return "R";
    case PieceType::Bishop: return "B";
    case PieceType::Knight: return "N";
    case PieceType::Pawn:   return "P";
    default: return "";
    }
}

void DrawPiece(PieceType type, PieceColor color, int centerX, int centerY, int squareSize) {
    if (type == PieceType::None || color == PieceColor::None) return;

    Color fill, outline, textColor;
    GetPieceColors(color, fill, outline, textColor);

    float radius = squareSize * 0.38f;

    DrawCircle(centerX, centerY, radius + 2, outline);
    DrawCircle(centerX, centerY, radius, fill);

    const char* letter = PieceLetter(type);
    int fontSize = (int)(squareSize * 0.42f);
    int textWidth = MeasureText(letter, fontSize);
    DrawText(letter, centerX - textWidth / 2, centerY - fontSize / 2, fontSize, textColor);

    if (type == PieceType::King) {
        int cx = centerX;
        int topY = centerY - (int)radius - 10;
        DrawRectangle(cx - 2, topY - 8, 4, 16, outline);
        DrawRectangle(cx - 8, topY - 2, 16, 4, outline);
    }
    else if (type == PieceType::Queen) {
        int topY = centerY - (int)radius - 8;
        for (int i = -1; i <= 1; i++)
            DrawCircle(centerX + i * (int)(radius * 0.5f), topY, 3, outline);
    }
    else if (type == PieceType::Rook) {
        int topY = centerY - (int)radius;
        DrawRectangle(centerX - (int)(radius * 0.6f), topY - 2, 4, 6, outline);
        DrawRectangle(centerX + (int)(radius * 0.6f) - 4, topY - 2, 4, 6, outline);
    }
}