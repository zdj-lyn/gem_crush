#include "gameview.h"

#include <QMouseEvent>
#include <QPainter>
#include <QTimer>

#include "core/types.h"

namespace {

QColor gemColor(int gem) {
    switch (gem) {
        case gc::kRed:    return QColor(0xE4, 0x57, 0x2E);
        case gc::kGreen:  return QColor(0x3F, 0xA3, 0x4D);
        case gc::kYellow: return QColor(0xF3, 0xC6, 0x3F);
        case gc::kBlue:   return QColor(0x3D, 0x7B, 0xD6);
        case gc::kPurple: return QColor(0x8E, 0x5B, 0xC9);
        default:          return QColor(0x33, 0x38, 0x42);
    }
}

}  // namespace

GameView::GameView(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setMouseTracking(false);
    flashTimer_ = new QTimer(this);
    flashTimer_->setSingleShot(true);
    flashTimer_->setInterval(140);
    connect(flashTimer_, &QTimer::timeout, this, [this]() {
        flash_.clear();
        update();
    });
}

void GameView::setGrid(const std::vector<std::vector<int>>& grid) {
    grid_ = grid;
    rows_ = static_cast<int>(grid_.size());
    cols_ = rows_ > 0 ? static_cast<int>(grid_[0].size()) : 0;
    update();
}

void GameView::setSpecials(const std::vector<std::vector<int>>& specials) {
    specials_ = specials;
    update();
}

void GameView::setSelection(int row, int col) {
    selRow_ = row;
    selCol_ = col;
    update();
}

void GameView::flashCells(const QVector<QPoint>& cells) {
    flash_ = cells;
    flashTimer_->start();
    update();
}

QSize GameView::sizeHint() const { return QSize(560, 560); }
QSize GameView::minimumSizeHint() const { return QSize(320, 320); }

QRect GameView::gridRect() const {
    if (rows_ <= 0 || cols_ <= 0) return rect();
    const int side = qMin(width(), height());
    const int w = side - 24;
    const int h = w;
    return QRect((width() - w) / 2, (height() - h) / 2, w, h);
}

QRect GameView::cellRect(int row, int col) const {
    const QRect area = gridRect();
    if (rows_ <= 0 || cols_ <= 0) return area;
    const double cw = static_cast<double>(area.width()) / cols_;
    const double ch = static_cast<double>(area.height()) / rows_;
    return QRect(static_cast<int>(area.left() + col * cw),
                 static_cast<int>(area.top() + row * ch),
                 static_cast<int>(cw),
                 static_cast<int>(ch));
}

void GameView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), QColor(0x1B, 0x1F, 0x27));

    const QRect area = gridRect();
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x24, 0x2A, 0x36));
    p.drawRoundedRect(area.adjusted(-8, -8, 8, 8), 14, 14);

    for (int r = 0; r < rows_; ++r) {
        for (int c = 0; c < cols_; ++c) {
            const int gem = grid_[r][c];
            if (gem == gc::kEmpty) continue;
            QRect cell = cellRect(r, c).adjusted(4, 4, -4, -4);
            p.setPen(Qt::NoPen);
            p.setBrush(gemColor(gem));
            p.drawRoundedRect(cell, cell.width() * 0.22, cell.height() * 0.22);

            // 高光，纯装饰
            p.setBrush(QColor(255, 255, 255, 46));
            p.drawEllipse(cell.adjusted(cell.width() * 0.22, cell.height() * 0.16,
                                        -cell.width() * 0.46, -cell.height() * 0.62));
        }
    }

    // 特殊宝石的标记：火箭画一条线，炸弹画一个圈
    for (int r = 0; r < static_cast<int>(specials_.size()); ++r) {
        for (int c = 0; c < static_cast<int>(specials_[r].size()); ++c) {
            const int special = specials_[r][c];
            if (special == gc::kSpecialNone) continue;
            const QRect cell = cellRect(r, c).adjusted(6, 6, -6, -6);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(255, 255, 255, 210), 2));
            if (special == gc::kSpecialRowBlast) {
                p.drawLine(cell.left(), cell.center().y(), cell.right(), cell.center().y());
            } else if (special == gc::kSpecialColBlast) {
                p.drawLine(cell.center().x(), cell.top(), cell.center().x(), cell.bottom());
            } else if (special == gc::kSpecialBomb) {
                p.drawEllipse(cell);
            } else if (special == gc::kSpecialRainbow) {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(255, 255, 255, 170));
                p.drawEllipse(QPointF(cell.center()), cell.width() * 0.22, cell.height() * 0.22);
            }
        }
    }

    if (selRow_ >= 0 && selCol_ >= 0) {
        QRect cell = cellRect(selRow_, selCol_).adjusted(2, 2, -2, -2);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(255, 255, 255), 3));
        p.drawRoundedRect(cell, 8, 8);
    }

    if (!flash_.isEmpty()) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 150));
        for (const QPoint& pt : flash_)
            p.drawRoundedRect(cellRect(pt.y(), pt.x()).adjusted(4, 4, -4, -4), 10, 10);
    }
}

void GameView::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    const QRect area = gridRect();
    if (!area.contains(event->pos())) return;

    const double cw = static_cast<double>(area.width()) / cols_;
    const double ch = static_cast<double>(area.height()) / rows_;
    const int col = static_cast<int>((event->pos().x() - area.left()) / cw);
    const int row = static_cast<int>((event->pos().y() - area.top()) / ch);
    if (row < 0 || col < 0 || row >= rows_ || col >= cols_) return;

    emit cellClicked(row, col);
}
