#include "raylib.h"
#include "ChessBoard.h"
#include "PieceRenderer.h"
#include "AIPlayer.h"
#include "MoveNotation.h"
#include "SoundManager.h"
#include <string>
#include <vector>
#include <cstdio>
#include <algorithm>

// ---------------- Layout ----------------
const int SQUARE_SIZE = 80;
const int BOARD_SIZE = SQUARE_SIZE * 8;          // 640
const int SIDE_PANEL_WIDTH = 300;
const int BOTTOM_PANEL_HEIGHT = 120;
const int SCREEN_WIDTH = BOARD_SIZE + SIDE_PANEL_WIDTH;   // 940
const int SCREEN_HEIGHT = BOARD_SIZE + BOTTOM_PANEL_HEIGHT; // 760

const int SIDE_PANEL_X = BOARD_SIZE;

const int AI_SEARCH_DEPTH = 3;
const float STARTING_TIME_SECONDS = 600.0f; // 10 minutes per side

enum class GameMode { None, HumanVsHuman, HumanVsAI };
enum class AppState { MenuSelect, Playing };

struct MoveRecord {
    std::string san;
    PieceColor mover;
};

struct AnimPiece {
    PieceType type;
    PieceColor color;
    Position from;
    Position to;
};

struct AnimState {
    bool active = false;
    std::vector<AnimPiece> pieces;
    ChessBoard baseBoard;      // position to draw everything else on top of
    bool hasExtraSkip = false; // en-passant: the captured pawn's square
    Position extraSkip{ -1, -1 };
    float elapsed = 0.0f;
    float duration = 0.16f;
};

// ---------------- Small helpers ----------------

static std::string FormatTime(float seconds) {
    if (seconds < 0) seconds = 0;
    int total = (int)seconds;
    int m = total / 60;
    int s = total % 60;
    char buf[16];
    snprintf(buf, sizeof(buf), "%02d:%02d", m, s);
    return std::string(buf);
}

static int SimplePieceValue(PieceType t) {
    switch (t) {
    case PieceType::Pawn: return 1;
    case PieceType::Knight: return 3;
    case PieceType::Bishop: return 3;
    case PieceType::Rook: return 5;
    case PieceType::Queen: return 9;
    default: return 0;
    }
}

static int CountOccurrences(const std::vector<std::string>& keys, const std::string& target) {
    int c = 0;
    for (auto& k : keys) if (k == target) c++;
    return c;
}

static Vector2 SquareCenter(int row, int col) {
    int screenRow = 7 - row;
    return Vector2{
        (float)(col * SQUARE_SIZE + SQUARE_SIZE / 2),
        (float)(screenRow * SQUARE_SIZE + SQUARE_SIZE / 2)
    };
}

// Applies `move` to the current (latest) position, records it in history /
// move list / capture list, kicks off a slide animation, and plays the
// appropriate sound. This is the single path every move (human, AI, or a
// finished promotion choice) goes through, so the history and side panels
// always stay consistent.
static void MakeAndRecordMove(
    std::vector<ChessBoard>& history,
    std::vector<std::string>& positionKeys,
    std::vector<MoveRecord>& moveRecords,
    std::vector<Piece>& capturedAtPly,
    int& viewIndex,
    const Move& move,
    SoundManager& sfx,
    AnimState& anim)
{
    ChessBoard before = history.back();
    PieceColor mover = before.turn;
    Piece movingPieceInfo = before.GetPiece(move.from);

    Piece captured;
    if (move.isEnPassant) captured = before.GetPiece({ move.from.row, move.to.col });
    else captured = before.GetPiece(move.to);

    ChessBoard after = before;
    after.MakeMove(move);

    std::string san = MoveToSAN(before, after, move, mover);

    history.push_back(after);
    positionKeys.push_back(after.GetPositionKey());
    moveRecords.push_back({ san, mover });
    capturedAtPly.push_back(captured);
    viewIndex = (int)history.size() - 1;

    // Set up the slide animation using the pre-move position as the "at rest" layer.
    anim.active = true;
    anim.elapsed = 0.0f;
    anim.baseBoard = before;
    anim.pieces.clear();
    anim.hasExtraSkip = false;

    if (move.isCastling) {
        int row = move.from.row;
        anim.pieces.push_back({ PieceType::King, mover, move.from, move.to });
        if (move.to.col == 6) anim.pieces.push_back({ PieceType::Rook, mover, { row, 7 }, { row, 5 } });
        else                  anim.pieces.push_back({ PieceType::Rook, mover, { row, 0 }, { row, 3 } });
    }
    else {
        anim.pieces.push_back({ movingPieceInfo.type, mover, move.from, move.to });
        if (move.isEnPassant) {
            anim.hasExtraSkip = true;
            anim.extraSkip = { move.from.row, move.to.col };
        }
    }

    PieceColor opp = (mover == PieceColor::White) ? PieceColor::Black : PieceColor::White;
    bool isCheckmateNow = after.IsCheckmate(opp);
    bool isCheckNow = after.IsInCheck(opp);
    bool isCapture = captured.type != PieceType::None || move.isEnPassant;

    if (isCheckmateNow) sfx.Play(SfxType::Checkmate);
    else if (isCheckNow) sfx.Play(SfxType::Check);
    else if (isCapture) sfx.Play(SfxType::Capture);
    else sfx.Play(SfxType::Move);
}

int main() {
    InitWindow(SCREEN_WIDTH, SCREEN_HEIGHT, "Chess - Raylib C++");
    SetTargetFPS(60);

    SoundManager sfx;
    sfx.Init();

    AppState appState = AppState::MenuSelect;
    GameMode mode = GameMode::None;
    PieceColor aiColor = PieceColor::Black; // AI always plays Black in HumanVsAI

    std::vector<ChessBoard> history;
    std::vector<std::string> positionKeys;
    std::vector<MoveRecord> moveRecords;
    std::vector<Piece> capturedAtPly;
    int viewIndex = 0;

    Position selected{ -1, -1 };
    bool pieceSelected = false;
    std::vector<Move> legalMovesForSelected;

    bool awaitingPromotion = false;
    Move pendingPromotionMove{};
    PieceColor pendingPromotionColor = PieceColor::White;

    AnimState anim;

    float whiteTime = STARTING_TIME_SECONDS;
    float blackTime = STARTING_TIME_SECONDS;
    bool whiteTimedOut = false;
    bool blackTimedOut = false;

    bool aiThinking = false;
    float moveListScroll = 0.0f;

    auto resetGame = [&]() {
        history.clear();
        history.push_back(ChessBoard());
        positionKeys.clear();
        positionKeys.push_back(history[0].GetPositionKey());
        moveRecords.clear();
        capturedAtPly.clear();
        viewIndex = 0;

        pieceSelected = false;
        legalMovesForSelected.clear();
        selected = { -1,-1 };

        awaitingPromotion = false;
        anim = AnimState{};

        whiteTime = STARTING_TIME_SECONDS;
        blackTime = STARTING_TIME_SECONDS;
        whiteTimedOut = false;
        blackTimedOut = false;

        aiThinking = false;
        moveListScroll = 0.0f;
        };

    resetGame();

    Rectangle btnHvH = { SCREEN_WIDTH / 2.0f - 150, SCREEN_HEIGHT / 2.0f - 60, 300, 50 };
    Rectangle btnHvAI = { SCREEN_WIDTH / 2.0f - 150, SCREEN_HEIGHT / 2.0f + 10, 300, 50 };

    Rectangle btnUndo = { SCREEN_WIDTH - 190.0f, BOARD_SIZE + 70.0f, 85, 30 };
    Rectangle btnRedo = { SCREEN_WIDTH - 100.0f, BOARD_SIZE + 70.0f, 85, 30 };

    const int listX = SIDE_PANEL_X + 10;
    const int listY = 130;
    const int listWidth = SIDE_PANEL_WIDTH - 20;
    const int listHeight = BOARD_SIZE - listY - 10;
    const int rowHeight = 24;
    Rectangle moveListRect = { (float)listX, (float)listY, (float)listWidth, (float)listHeight };

    Rectangle promoButtons[4];
    PieceType promoTypes[4] = { PieceType::Queen, PieceType::Rook, PieceType::Bishop, PieceType::Knight };
    for (int i = 0; i < 4; i++) {
        promoButtons[i] = { BOARD_SIZE / 2.0f - 160 + 10 + i * 75.0f, BOARD_SIZE / 2.0f - 35, 65, 65 };
    }

    while (!WindowShouldClose()) {

        if (appState == AppState::MenuSelect) {
            Vector2 mouse = GetMousePosition();

            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                if (CheckCollisionPointRec(mouse, btnHvH)) {
                    mode = GameMode::HumanVsHuman;
                    resetGame();
                    appState = AppState::Playing;
                }
                else if (CheckCollisionPointRec(mouse, btnHvAI)) {
                    mode = GameMode::HumanVsAI;
                    resetGame();
                    appState = AppState::Playing;
                }
            }

            BeginDrawing();
            ClearBackground(Color{ 30, 30, 30, 255 });

            const char* title = "CHESS";
            int titleSize = 48;
            int titleWidth = MeasureText(title, titleSize);
            DrawText(title, SCREEN_WIDTH / 2 - titleWidth / 2, SCREEN_HEIGHT / 2 - 160, titleSize, RAYWHITE);

            bool hoverHvH = CheckCollisionPointRec(mouse, btnHvH);
            bool hoverHvAI = CheckCollisionPointRec(mouse, btnHvAI);

            DrawRectangleRec(btnHvH, hoverHvH ? Color{ 90, 90, 90, 255 } : Color{ 60, 60, 60, 255 });
            DrawRectangleLinesEx(btnHvH, 2, RAYWHITE);
            const char* t1 = "Human vs Human";
            DrawText(t1, btnHvH.x + btnHvH.width / 2 - MeasureText(t1, 22) / 2, btnHvH.y + 14, 22, RAYWHITE);

            DrawRectangleRec(btnHvAI, hoverHvAI ? Color{ 90, 90, 90, 255 } : Color{ 60, 60, 60, 255 });
            DrawRectangleLinesEx(btnHvAI, 2, RAYWHITE);
            const char* t2 = "Human vs AI";
            DrawText(t2, btnHvAI.x + btnHvAI.width / 2 - MeasureText(t2, 22) / 2, btnHvAI.y + 14, 22, RAYWHITE);

            EndDrawing();
            continue;
        }

        // ---------------- Playing state ----------------

        bool atLatest = (viewIndex == (int)history.size() - 1);
        ChessBoard& liveBoard = history.back(); // authoritative game state

        bool whiteCheckmate = liveBoard.IsCheckmate(PieceColor::White);
        bool blackCheckmate = liveBoard.IsCheckmate(PieceColor::Black);
        bool whiteStalemate = liveBoard.IsStalemate(PieceColor::White);
        bool blackStalemate = liveBoard.IsStalemate(PieceColor::Black);
        bool drawByFifty = liveBoard.IsFiftyMoveRule();
        bool drawByRepetition = CountOccurrences(positionKeys, positionKeys.back()) >= 3;

        bool gameOver = whiteCheckmate || blackCheckmate || whiteStalemate || blackStalemate
            || drawByFifty || drawByRepetition || whiteTimedOut || blackTimedOut;

        bool isAITurn = (mode == GameMode::HumanVsAI && liveBoard.turn == aiColor);

        // ---------------- Timers ----------------
        if (!gameOver && atLatest && !awaitingPromotion) {
            float dt = GetFrameTime();
            if (liveBoard.turn == PieceColor::White) {
                whiteTime -= dt;
                if (whiteTime <= 0.0f) { whiteTime = 0.0f; whiteTimedOut = true; }
            }
            else {
                blackTime -= dt;
                if (blackTime <= 0.0f) { blackTime = 0.0f; blackTimedOut = true; }
            }
        }

        // ---------------- AI turn ----------------
        if (!gameOver && isAITurn && atLatest && !awaitingPromotion && !anim.active) {
            if (!aiThinking) {
                aiThinking = true; // render one "thinking" frame before the blocking search
            }
            else {
                Move aiMove;
                if (GetBestAIMove(liveBoard, aiColor, AI_SEARCH_DEPTH, aiMove)) {
                    MakeAndRecordMove(history, positionKeys, moveRecords, capturedAtPly, viewIndex, aiMove, sfx, anim);
                }
                aiThinking = false;
            }
        }
        else {
            aiThinking = false;
        }

        // ---------------- Board clicks ----------------
        if (!gameOver && !isAITurn && atLatest && !awaitingPromotion && !anim.active && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            Vector2 mouse = GetMousePosition();
            if (mouse.x < BOARD_SIZE && mouse.y < BOARD_SIZE) {
                int col = (int)(mouse.x / SQUARE_SIZE);
                int row = 7 - (int)(mouse.y / SQUARE_SIZE);
                Position clicked{ row, col };

                if (pieceSelected) {
                    bool actionTaken = false;
                    for (auto& m : legalMovesForSelected) {
                        if (m.to.row == clicked.row && m.to.col == clicked.col) {
                            if (m.isPromotion) {
                                pendingPromotionMove = m;
                                pendingPromotionColor = liveBoard.turn;
                                awaitingPromotion = true;
                            }
                            else {
                                MakeAndRecordMove(history, positionKeys, moveRecords, capturedAtPly, viewIndex, m, sfx, anim);
                            }
                            actionTaken = true;
                            break;
                        }
                    }
                    pieceSelected = false;
                    legalMovesForSelected.clear();

                    if (!actionTaken) {
                        Piece p = liveBoard.GetPiece(clicked);
                        if (p.type != PieceType::None && p.color == liveBoard.turn) {
                            selected = clicked;
                            pieceSelected = true;
                            legalMovesForSelected = liveBoard.GetLegalMoves(clicked);
                        }
                    }
                }
                else {
                    Piece p = liveBoard.GetPiece(clicked);
                    if (p.type != PieceType::None && p.color == liveBoard.turn) {
                        selected = clicked;
                        pieceSelected = true;
                        legalMovesForSelected = liveBoard.GetLegalMoves(clicked);
                    }
                }
            }
        }

        // ---------------- Promotion popup ----------------
        if (awaitingPromotion && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            Vector2 mouse = GetMousePosition();
            for (int i = 0; i < 4; i++) {
                if (CheckCollisionPointRec(mouse, promoButtons[i])) {
                    pendingPromotionMove.promotionType = promoTypes[i];
                    MakeAndRecordMove(history, positionKeys, moveRecords, capturedAtPly, viewIndex, pendingPromotionMove, sfx, anim);
                    awaitingPromotion = false;
                    break;
                }
            }
        }

        if (IsKeyPressed(KEY_R)) {
            resetGame();
        }

        if (IsKeyPressed(KEY_M)) {
            appState = AppState::MenuSelect;
            pieceSelected = false;
            legalMovesForSelected.clear();
        }

        // ---------------- Undo / Redo ----------------
        bool canUndo = viewIndex > 0;
        bool canRedo = viewIndex < (int)history.size() - 1;

        bool undoPressed = IsKeyPressed(KEY_LEFT);
        bool redoPressed = IsKeyPressed(KEY_RIGHT);

        Vector2 mouseUR = GetMousePosition();
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !awaitingPromotion) {
            if (CheckCollisionPointRec(mouseUR, btnUndo)) undoPressed = true;
            if (CheckCollisionPointRec(mouseUR, btnRedo)) redoPressed = true;
        }

        if (undoPressed && canUndo && !awaitingPromotion) {
            viewIndex--;
            pieceSelected = false;
            legalMovesForSelected.clear();
            anim.active = false;
        }
        if (redoPressed && canRedo && !awaitingPromotion) {
            viewIndex++;
            pieceSelected = false;
            legalMovesForSelected.clear();
            anim.active = false;
        }

        // ---------------- Move list clicks / scroll ----------------
        if (!awaitingPromotion) {
            Vector2 mouse = GetMousePosition();
            if (CheckCollisionPointRec(mouse, moveListRect)) {
                float wheel = GetMouseWheelMove();
                if (wheel != 0.0f) moveListScroll -= wheel * (rowHeight * 2.0f);
            }
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, moveListRect)) {
                int numRows = ((int)moveRecords.size() + 1) / 2;
                for (int row = 0; row < numRows; row++) {
                    float rowY = listY + row * rowHeight - moveListScroll;
                    if (rowY + rowHeight < listY || rowY > listY + listHeight) continue;

                    Rectangle whiteRect = { (float)(listX + 40), rowY, 110, (float)rowHeight };
                    Rectangle blackRect = { (float)(listX + 150), rowY, 110, (float)rowHeight };

                    int whitePly = row * 2;
                    int blackPly = row * 2 + 1;

                    if (whitePly < (int)moveRecords.size() && CheckCollisionPointRec(mouse, whiteRect)) {
                        viewIndex = whitePly + 1;
                        anim.active = false;
                        pieceSelected = false;
                        legalMovesForSelected.clear();
                    }
                    else if (blackPly < (int)moveRecords.size() && CheckCollisionPointRec(mouse, blackRect)) {
                        viewIndex = blackPly + 1;
                        anim.active = false;
                        pieceSelected = false;
                        legalMovesForSelected.clear();
                    }
                }
            }
        }

        canUndo = viewIndex > 0;
        canRedo = viewIndex < (int)history.size() - 1;
        atLatest = (viewIndex == (int)history.size() - 1);

        int numRows = ((int)moveRecords.size() + 1) / 2;
        float totalListHeight = numRows * (float)rowHeight;
        float maxScroll = std::max(0.0f, totalListHeight - listHeight);
        if (moveListScroll < 0) moveListScroll = 0;
        if (moveListScroll > maxScroll) moveListScroll = maxScroll;

        // Board actually shown on screen (may lag behind `liveBoard` while browsing).
        ChessBoard& board = history[viewIndex];

        // ================= Drawing =================
        BeginDrawing();
        ClearBackground(Color{ 20, 20, 22, 255 });

        for (int r = 0; r < 8; r++) {
            for (int c = 0; c < 8; c++) {
                int screenRow = 7 - r;
                Color squareColor = ((r + c) % 2 == 0) ? Color{ 235, 210, 180, 255 } : Color{ 150, 110, 80, 255 };
                DrawRectangle(c * SQUARE_SIZE, screenRow * SQUARE_SIZE, SQUARE_SIZE, SQUARE_SIZE, squareColor);
            }
        }

        if (board.lastMoveFrom.row != -1) {
            int fr = 7 - board.lastMoveFrom.row, fc = board.lastMoveFrom.col;
            int tr = 7 - board.lastMoveTo.row, tc = board.lastMoveTo.col;
            DrawRectangle(fc * SQUARE_SIZE, fr * SQUARE_SIZE, SQUARE_SIZE, SQUARE_SIZE, Color{ 100,200,255,80 });
            DrawRectangle(tc * SQUARE_SIZE, tr * SQUARE_SIZE, SQUARE_SIZE, SQUARE_SIZE, Color{ 100,200,255,80 });
        }

        if (pieceSelected) {
            int screenRow = 7 - selected.row;
            DrawRectangle(selected.col * SQUARE_SIZE, screenRow * SQUARE_SIZE, SQUARE_SIZE, SQUARE_SIZE, Color{ 255,255,0,100 });

            for (auto& m : legalMovesForSelected) {
                int mr = 7 - m.to.row, mc = m.to.col;
                int cx = mc * SQUARE_SIZE + SQUARE_SIZE / 2;
                int cy = mr * SQUARE_SIZE + SQUARE_SIZE / 2;

                Piece targetPiece = board.GetPiece(m.to);
                bool isCapture = (targetPiece.type != PieceType::None) || m.isEnPassant;

                if (isCapture) {
                    float outerR = SQUARE_SIZE * 0.47f;
                    float innerR = SQUARE_SIZE * 0.39f;
                    DrawRing(Vector2{ (float)cx, (float)cy }, innerR, outerR, 0, 360, 36, Color{ 200, 30, 30, 190 });
                }
                else {
                    DrawCircle(cx, cy, 12, Color{ 0,150,0,150 });
                }
            }
        }

        // Pieces: animated slide if a move just happened, otherwise a plain draw.
        if (anim.active) {
            anim.elapsed += GetFrameTime();
            float t = anim.elapsed / anim.duration;
            if (t >= 1.0f) { t = 1.0f; anim.active = false; }

            for (int r = 0; r < 8; r++) {
                for (int c = 0; c < 8; c++) {
                    Piece p = anim.baseBoard.GetPiece(r, c);
                    if (p.type == PieceType::None) continue;

                    bool skip = false;
                    for (auto& ap : anim.pieces) {
                        if ((ap.from.row == r && ap.from.col == c) || (ap.to.row == r && ap.to.col == c)) { skip = true; break; }
                    }
                    if (!skip && anim.hasExtraSkip && anim.extraSkip.row == r && anim.extraSkip.col == c) skip = true;
                    if (skip) continue;

                    Vector2 center = SquareCenter(r, c);
                    DrawPiece(p.type, p.color, (int)center.x, (int)center.y, SQUARE_SIZE);
                }
            }

            for (auto& ap : anim.pieces) {
                Vector2 from = SquareCenter(ap.from.row, ap.from.col);
                Vector2 to = SquareCenter(ap.to.row, ap.to.col);
                float cx = from.x + (to.x - from.x) * t;
                float cy = from.y + (to.y - from.y) * t;
                DrawPiece(ap.type, ap.color, (int)cx, (int)cy, SQUARE_SIZE);
            }
        }
        else {
            for (int r = 0; r < 8; r++) {
                for (int c = 0; c < 8; c++) {
                    Piece p = board.GetPiece(r, c);
                    if (p.type != PieceType::None) {
                        Vector2 center = SquareCenter(r, c);
                        DrawPiece(p.type, p.color, (int)center.x, (int)center.y, SQUARE_SIZE);
                    }
                }
            }
        }

        // ---------------- Side panel ----------------
        DrawRectangle(SIDE_PANEL_X, 0, SIDE_PANEL_WIDTH, BOARD_SIZE, Color{ 24, 24, 26, 255 });
        DrawLine(SIDE_PANEL_X, 0, SIDE_PANEL_X, BOARD_SIZE, Color{ 60,60,60,255 });

        // Captured-piece trays + material difference.
        {
            int simpleVal[7] = { 0,1,3,3,5,9,0 };
            int valueLostByBlack = 0, valueLostByWhite = 0; // value of pieces captured, by capturing side
            int countsCapturedByWhite[7] = { 0,0,0,0,0,0,0 }; // black pieces captured
            int countsCapturedByBlack[7] = { 0,0,0,0,0,0,0 }; // white pieces captured

            for (int i = 0; i < viewIndex && i < (int)capturedAtPly.size(); i++) {
                const Piece& p = capturedAtPly[i];
                if (p.type == PieceType::None) continue;
                int v = simpleVal[(int)p.type];
                if (p.color == PieceColor::Black) { countsCapturedByWhite[(int)p.type]++; valueLostByBlack += v; }
                else { countsCapturedByBlack[(int)p.type]++; valueLostByWhite += v; }
            }

            PieceType order[5] = { PieceType::Queen, PieceType::Rook, PieceType::Bishop, PieceType::Knight, PieceType::Pawn };

            int rowY = 12;
            DrawText("Captured by White", SIDE_PANEL_X + 10, rowY, 14, GRAY);
            int cx = SIDE_PANEL_X + 10;
            int iy = rowY + 16;
            for (PieceType t : order) {
                for (int k = 0; k < countsCapturedByWhite[(int)t]; k++) {
                    if (cx + 20 > SIDE_PANEL_X + SIDE_PANEL_WIDTH - 10) break;
                    DrawPiece(t, PieceColor::Black, cx + 9, iy + 9, 26);
                    cx += 20;
                }
            }
            int diff = valueLostByBlack - valueLostByWhite;
            if (diff > 0) DrawText(TextFormat("+%d", diff), SIDE_PANEL_X + SIDE_PANEL_WIDTH - 35, iy + 2, 16, Color{ 120,220,120,255 });

            rowY = 58;
            DrawText("Captured by Black", SIDE_PANEL_X + 10, rowY, 14, GRAY);
            cx = SIDE_PANEL_X + 10;
            iy = rowY + 16;
            for (PieceType t : order) {
                for (int k = 0; k < countsCapturedByBlack[(int)t]; k++) {
                    if (cx + 20 > SIDE_PANEL_X + SIDE_PANEL_WIDTH - 10) break;
                    DrawPiece(t, PieceColor::White, cx + 9, iy + 9, 26);
                    cx += 20;
                }
            }
            if (diff < 0) DrawText(TextFormat("+%d", -diff), SIDE_PANEL_X + SIDE_PANEL_WIDTH - 35, iy + 2, 16, Color{ 120,220,120,255 });
        }

        DrawLine(SIDE_PANEL_X + 10, 105, SIDE_PANEL_X + SIDE_PANEL_WIDTH - 10, 105, Color{ 60,60,60,255 });
        DrawText("Moves", SIDE_PANEL_X + 10, 110, 16, RAYWHITE);

        // Scrollable move list.
        BeginScissorMode(listX, listY, listWidth, listHeight);
        for (int row = 0; row < numRows; row++) {
            float rowY = listY + row * rowHeight - moveListScroll;
            if (rowY + rowHeight < listY || rowY > listY + listHeight) continue;

            int whitePly = row * 2;
            int blackPly = row * 2 + 1;

            DrawText(TextFormat("%d.", row + 1), listX, (int)rowY + 3, 15, GRAY);

            if (whitePly < (int)moveRecords.size()) {
                bool isCurrent = (whitePly + 1 == viewIndex);
                Color c = isCurrent ? Color{ 255, 230, 120, 255 } : RAYWHITE;
                if (isCurrent) DrawRectangle(listX + 38, (int)rowY, 108, rowHeight - 2, Color{ 60,60,40,255 });
                DrawText(moveRecords[whitePly].san.c_str(), listX + 42, (int)rowY + 3, 15, c);
            }
            if (blackPly < (int)moveRecords.size()) {
                bool isCurrent = (blackPly + 1 == viewIndex);
                Color c = isCurrent ? Color{ 255, 230, 120, 255 } : RAYWHITE;
                if (isCurrent) DrawRectangle(listX + 148, (int)rowY, 108, rowHeight - 2, Color{ 60,60,40,255 });
                DrawText(moveRecords[blackPly].san.c_str(), listX + 152, (int)rowY + 3, 15, c);
            }
        }
        EndScissorMode();

        // ---------------- Bottom panel ----------------
        DrawRectangle(0, BOARD_SIZE, SCREEN_WIDTH, BOTTOM_PANEL_HEIGHT, Color{ 30,30,30,255 });

        std::string status;
        if (whiteCheckmate) status = "Checkmate! Black wins.";
        else if (blackCheckmate) status = "Checkmate! White wins.";
        else if (whiteTimedOut) status = "White ran out of time - Black wins.";
        else if (blackTimedOut) status = "Black ran out of time - White wins.";
        else if (drawByRepetition) status = "Draw by threefold repetition.";
        else if (drawByFifty) status = "Draw by the fifty-move rule.";
        else if (whiteStalemate || blackStalemate) status = "Stalemate! Draw.";
        else if (awaitingPromotion) status = "Choose a piece to promote to...";
        else if (aiThinking) status = "AI is thinking...";
        else if (!atLatest) status = "Viewing move " + std::to_string(viewIndex) + " / " + std::to_string((int)history.size() - 1) + " - Redo to continue";
        else {
            std::string turnStr = (board.turn == PieceColor::White) ? "White" : "Black";
            bool inCheck = board.IsInCheck(board.turn);
            status = turnStr + " to move" + (inCheck ? "  (CHECK!)" : "");
        }
        if (gameOver && !status.empty()) status += " Press R to restart.";

        DrawText(status.c_str(), 10, BOARD_SIZE + 10, 20, RAYWHITE);

        Color whiteTimeColor = (liveBoard.turn == PieceColor::White && atLatest && !gameOver) ? Color{ 255,255,120,255 } : RAYWHITE;
        Color blackTimeColor = (liveBoard.turn == PieceColor::Black && atLatest && !gameOver) ? Color{ 255,255,120,255 } : RAYWHITE;
        DrawText(TextFormat("White  %s", FormatTime(whiteTime).c_str()), 10, BOARD_SIZE + 38, 18, whiteTimeColor);
        DrawText(TextFormat("Black  %s", FormatTime(blackTime).c_str()), 180, BOARD_SIZE + 38, 18, blackTimeColor);

        DrawText("R: restart   M: menu   Left/Right: undo/redo", 10, BOARD_SIZE + 68, 14, GRAY);

        Color undoBg = canUndo ? Color{ 70,70,70,255 } : Color{ 45,45,45,255 };
        Color redoBg = canRedo ? Color{ 70,70,70,255 } : Color{ 45,45,45,255 };
        Color undoFg = canUndo ? RAYWHITE : GRAY;
        Color redoFg = canRedo ? RAYWHITE : GRAY;

        DrawRectangleRec(btnUndo, undoBg);
        DrawRectangleLinesEx(btnUndo, 1, undoFg);
        DrawText("< Undo", (int)btnUndo.x + 10, (int)btnUndo.y + 7, 16, undoFg);

        DrawRectangleRec(btnRedo, redoBg);
        DrawRectangleLinesEx(btnRedo, 1, redoFg);
        DrawText("Redo >", (int)btnRedo.x + 10, (int)btnRedo.y + 7, 16, redoFg);

        // ---------------- Promotion popup ----------------
        if (awaitingPromotion) {
            DrawRectangle(0, 0, BOARD_SIZE, BOARD_SIZE, Color{ 0,0,0,150 });

            Rectangle panel = { BOARD_SIZE / 2.0f - 160, BOARD_SIZE / 2.0f - 55, 320, 130 };
            DrawRectangleRec(panel, Color{ 245,245,245,255 });
            DrawRectangleLinesEx(panel, 2, Color{ 30,30,30,255 });

            const char* label = "Promote to:";
            DrawText(label, (int)(panel.x + panel.width / 2 - MeasureText(label, 18) / 2), (int)panel.y + 10, 18, Color{ 30,30,30,255 });

            for (int i = 0; i < 4; i++) {
                Vector2 mouse = GetMousePosition();
                bool hover = CheckCollisionPointRec(mouse, promoButtons[i]);
                DrawRectangleRec(promoButtons[i], hover ? Color{ 210,210,255,255 } : Color{ 225,225,225,255 });
                DrawRectangleLinesEx(promoButtons[i], 2, Color{ 60,60,60,255 });
                int bx = (int)(promoButtons[i].x + promoButtons[i].width / 2);
                int by = (int)(promoButtons[i].y + promoButtons[i].height / 2);
                DrawPiece(promoTypes[i], pendingPromotionColor, bx, by, 70);
            }
        }

        EndDrawing();
    }

    sfx.Shutdown();
    CloseWindow();
    return 0;
}