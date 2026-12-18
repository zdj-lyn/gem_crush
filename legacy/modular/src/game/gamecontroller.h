// GameController：回合状态机。串联 BoardModel、MatchEngine 与 GameView。
#pragma once

#include <QObject>
#include <QPoint>
#include <QString>
#include <QVector>

#include <utility>
#include <vector>

#include "core/board.h"
#include "core/matchengine.h"

class GameController : public QObject {
    Q_OBJECT

public:
    explicit GameController(QObject* parent = nullptr);

    const gc::Board& board() const { return board_; }
    int score() const { return score_; }
    int movesLeft() const { return movesLeft_; }
    int targetScore() const { return targetScore_; }
    bool isBusy() const { return busy_; }
    bool isFinished() const { return finished_; }

    int selectedRow() const { return selRow_; }
    int selectedCol() const { return selCol_; }

    void newGame(unsigned seed = 0u);
    // 调试/演示用：在随机位置放一颗特殊宝石（0 清除，1 横火箭，2 竖火箭，3 炸弹，4 彩虹）
    void debugAddSpecial(int special);

public slots:
    void onCellClicked(int row, int col);
    void undoMove();
    bool saveGame(const QString& path);
    bool loadGame(const QString& path);

signals:
    void boardChanged();
    void selectionChanged();
    void scoreChanged(int score);
    void movesChanged(int moves);
    void clearFlash(const QVector<QPoint>& cells);
    // 下落动画数据：from 与 to 一一对应，坐标是 (col, row)
    void fallMoves(const QVector<QPoint>& from, const QVector<QPoint>& to);
    void statusMessage(const QString& text);
    void gameOver(bool win);

private:
    bool trySwap(const gc::Pos& a, const gc::Pos& b);
    void clearSelection();
    void checkGameOver();

    gc::Board board_;
    gc::MatchEngine engine_;

    int score_ = 0;
    int movesLeft_ = 0;
    int targetScore_ = 0;
    int selRow_ = -1;
    int selCol_ = -1;
    bool busy_ = false;
    bool finished_ = false;

    // 撤销栈：与棋盘快照一一对应的 (得分, 剩余步数)
    std::vector<std::pair<int, int>> history_;
};
