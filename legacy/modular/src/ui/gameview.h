// GameView：只负责画和收点击，不持有游戏规则。
#pragma once

#include <QPoint>
#include <QVector>
#include <QWidget>

#include <vector>

class QTimer;

class GameView : public QWidget {
    Q_OBJECT

public:
    explicit GameView(QWidget* parent = nullptr);

    // 界面只接收只读快照，绝不反向修改模型
    void setGrid(const std::vector<std::vector<int>>& grid);
    void setSpecials(const std::vector<std::vector<int>>& specials);
    void setSelection(int row, int col);
    void flashCells(const QVector<QPoint>& cells);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void cellClicked(int row, int col);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;

private:
    QRect gridRect() const;
    QRect cellRect(int row, int col) const;

    std::vector<std::vector<int>> grid_;
    std::vector<std::vector<int>> specials_;
    int rows_ = 0;
    int cols_ = 0;
    int selRow_ = -1;
    int selCol_ = -1;
    QVector<QPoint> flash_;
    QTimer* flashTimer_ = nullptr;
};
