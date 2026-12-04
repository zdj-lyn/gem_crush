#include "gamecontroller.h"

#include <QDateTime>
#include <QFile>
#include <QRandomGenerator>
#include <QTextStream>

namespace {

// 从 "key":123 里取出整数，够用且不引入额外 JSON 依赖
int readIntField(const QString& text, const QString& key) {
    const int at = text.indexOf(key);
    if (at < 0) return 0;
    int i = at + key.size();
    while (i < text.size() && text[i] != ':') ++i;
    ++i;
    while (i < text.size() && text[i].isSpace()) ++i;
    bool neg = false;
    if (i < text.size() && text[i] == '-') {
        neg = true;
        ++i;
    }
    int value = 0;
    while (i < text.size() && text[i].isDigit()) {
        value = value * 10 + text[i].digitValue();
        ++i;
    }
    return neg ? -value : value;
}

}  // namespace

GameController::GameController(QObject* parent)
    : QObject(parent),
      board_(8, 8, gc::kGemTypeCount, 1u) {
    newGame(0u);
}

void GameController::newGame(unsigned seed) {
    const unsigned s = seed != 0u ? seed
                                  : static_cast<unsigned>(QDateTime::currentMSecsSinceEpoch());
    board_ = gc::Board::generate(8, 8, gc::kGemTypeCount, s);
    board_.clearUndo();
    history_.clear();

    score_ = 0;
    movesLeft_ = 30;
    targetScore_ = 1500;
    selRow_ = -1;
    selCol_ = -1;
    busy_ = false;
    finished_ = false;

    emit boardChanged();
    emit selectionChanged();
    emit scoreChanged(score_);
    emit movesChanged(movesLeft_);
    emit statusMessage(QStringLiteral("新游戏开始：点击两个相邻宝石交换，凑成 3 个同类即可消除"));
}

void GameController::debugAddSpecial(int special) {
    if (board_.rows() <= 0 || board_.cols() <= 0) return;
    const int r = QRandomGenerator::global()->bounded(board_.rows());
    const int c = QRandomGenerator::global()->bounded(board_.cols());
    board_.setSpecial(gc::Pos(r, c), special);
    emit boardChanged();
    emit statusMessage(QStringLiteral("调试：在 (%1,%2) 放置了特殊宝石（类型 %3），凑三连消掉它即可触发")
                           .arg(r).arg(c).arg(special));
}

void GameController::clearSelection() {
    if (selRow_ < 0) return;
    selRow_ = -1;
    selCol_ = -1;
    emit selectionChanged();
}

void GameController::onCellClicked(int row, int col) {
    if (busy_ || finished_) return;
    if (row < 0 || col < 0 || row >= board_.rows() || col >= board_.cols()) return;

    // 第一次点击：选中
    if (selRow_ < 0) {
        selRow_ = row;
        selCol_ = col;
        emit selectionChanged();
        return;
    }

    const gc::Pos a(selRow_, selCol_);
    const gc::Pos b(row, col);

    if (a == b) {  // 再点一次取消选中
        clearSelection();
        return;
    }

    if (!board_.areAdjacent(a, b)) {  // 不相邻：改为选中新格子
        selRow_ = row;
        selCol_ = col;
        emit selectionChanged();
        emit statusMessage(QStringLiteral("只能交换上下或左右相邻的两个宝石"));
        return;
    }

    clearSelection();
    trySwap(a, b);
}

bool GameController::trySwap(const gc::Pos& a, const gc::Pos& b) {
    board_.pushUndo();
    board_.swapGems(a, b);

    if (engine_.findMatches(board_).empty()) {
        // 非法交换：把棋盘恢复原状，并撤掉刚才压入的快照
        board_.swapGems(a, b);
        board_.popUndo();
        emit boardChanged();
        emit statusMessage(QStringLiteral("无效交换：没有凑成三连，棋盘已恢复原状"));
        return false;
    }

    history_.push_back(std::make_pair(score_, movesLeft_));
    busy_ = true;

    const int gained = engine_.resolveCascade(
        board_, gc::MatchEngine::kDefaultMaxLevel,
        [this](const gc::CascadeEvent& ev) {
            if (ev.phase == gc::CascadeEvent::kClear) {
                QVector<QPoint> cells;
                cells.reserve(static_cast<int>(ev.cells.size()));
                for (const gc::Pos& p : ev.cells) cells.append(QPoint(p.col, p.row));
                emit clearFlash(cells);
                emit statusMessage(QStringLiteral("第 %1 层级联：消除 %2 格，+%3 分")
                                       .arg(ev.level)
                                       .arg(cells.size())
                                       .arg(ev.gained));
            } else if (ev.phase == gc::CascadeEvent::kFall) {
                QVector<QPoint> from;
                QVector<QPoint> to;
                from.reserve(static_cast<int>(ev.moves.size()));
                to.reserve(static_cast<int>(ev.moves.size()));
                for (const gc::FallMove& m : ev.moves) {
                    from.append(QPoint(m.from.col, m.from.row));
                    to.append(QPoint(m.to.col, m.to.row));
                }
                emit fallMoves(from, to);
            }
        });

    busy_ = false;
    score_ += gained;
    if (movesLeft_ > 0) --movesLeft_;

    // 死局检测：一步都走不动就整盘重排（来源：组员B 的 resolve() 末尾逻辑）
    if (!board_.hasLegalMove()) {
        board_.reshuffle();
        emit statusMessage(QStringLiteral("没有可消除的走法，棋盘已自动重排"));
    }

    emit boardChanged();
    emit scoreChanged(score_);
    emit movesChanged(movesLeft_);
    checkGameOver();
    return true;
}

void GameController::undoMove() {
    if (busy_) return;
    if (!board_.canUndo()) {
        emit statusMessage(QStringLiteral("没有可撤销的操作"));
        return;
    }
    board_.undo();
    if (!history_.empty()) {
        score_ = history_.back().first;
        movesLeft_ = history_.back().second;
        history_.pop_back();
    }
    finished_ = false;
    clearSelection();
    emit boardChanged();
    emit scoreChanged(score_);
    emit movesChanged(movesLeft_);
    emit statusMessage(QStringLiteral("已撤销上一步"));
}

void GameController::checkGameOver() {
    if (score_ >= targetScore_) {
        finished_ = true;
        emit gameOver(true);
    } else if (movesLeft_ <= 0) {
        finished_ = true;
        emit gameOver(false);
    }
}

bool GameController::saveGame(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        emit statusMessage(QStringLiteral("存档失败：无法写入 %1").arg(path));
        return false;
    }
    QTextStream out(&file);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    out.setCodec("UTF-8");
#endif
    out << "{\"score\":" << score_ << ",\"moves\":" << movesLeft_
        << ",\"target\":" << targetScore_
        << ",\"board\":" << QString::fromStdString(board_.toJson()) << "}";
    file.close();
    emit statusMessage(QStringLiteral("已存档：%1").arg(path));
    return true;
}

bool GameController::loadGame(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        emit statusMessage(QStringLiteral("读档失败：找不到 %1").arg(path));
        return false;
    }
    const QString text = QString::fromUtf8(file.readAll());
    file.close();

    const int at = text.indexOf(QStringLiteral("\"board\""));
    if (at < 0) {
        emit statusMessage(QStringLiteral("读档失败：文件格式不正确"));
        return false;
    }

    gc::Board loaded(1, 1, gc::kGemTypeCount, 1u);
    if (!loaded.fromJson(text.mid(at).toStdString())) {
        emit statusMessage(QStringLiteral("读档失败：棋盘数据损坏"));
        return false;
    }

    board_ = loaded;
    board_.clearUndo();
    history_.clear();
    score_ = readIntField(text, QStringLiteral("\"score\""));
    movesLeft_ = readIntField(text, QStringLiteral("\"moves\""));
    targetScore_ = readIntField(text, QStringLiteral("\"target\""));
    if (targetScore_ <= 0) targetScore_ = 1500;
    selRow_ = selCol_ = -1;
    finished_ = false;
    busy_ = false;

    emit boardChanged();
    emit selectionChanged();
    emit scoreChanged(score_);
    emit movesChanged(movesLeft_);
    emit statusMessage(QStringLiteral("已读档：%1").arg(path));
    return true;
}
