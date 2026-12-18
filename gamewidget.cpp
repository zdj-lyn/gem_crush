// =============================================================================
// gamewidget.cpp —— 棋盘控件的全部逻辑：画、点、消、落、回退
//
// 整个游戏的状态只有一张二维表：
//
//     int m_board[N][N];      // 0~4 是宝石颜色编号，-1 表示空格
//
// 界面上看到的一切都是这张表的"投影"：
//
//     改表  →  update()  →  Qt 安排重画  →  paintEvent() 按表画一遍
//
// 所以本文件里每个函数都在做两件事之一：
//     · 读表来画        （paintEvent / drawGem）
//     · 改表来推进游戏  （mousePressEvent / newBoard / dropGems / refillTop / ...）
//
// 函数一览：
//     paintEvent()      把整张表画出来
//     drawGem()         画一颗宝石（被 paintEvent 调用）
//     boardRect()       算出棋盘那块正方形在控件里的位置
//     scan()            找三连（核心判定算法）
//     hasPossibleMove() 判断还有没有能消除的走法
//     newBoard()        铺一局新的
//     clearMarked()     把标记的格子清成 -1
//     dropGems()        往下压实（返回移动了几格）
//     refillTop()       顶部补新宝石（返回补了几颗）
//     resolve()         消除→下落→补充→连锁 的主循环
//     mousePressEvent() 处理点击：选中、交换
//     restart()/undo()  重开一局 / 回退一步
//
// 对外发的信号：
//     scoreChanged(n)          分数变了
//     cascadeStep(lv,step,n)   动画钩子：每层连锁的每一小步
//     boardReshuffled()        死局了，已自动重排（外壳可以弹提示）
// =============================================================================

#include "gamewidget.h"

#include <QColor>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QRandomGenerator>
#include <QTimer>

#include <algorithm>    // std::min / std::swap / std::abs
#include <cstdlib>      // std::abs（整型版本）
#include <cstring>      // std::memset / std::memcpy
#include <queue>        // BFS 用的队列

namespace {

// 宝石颜色表。m_board 里存的就是这张表的下标 0~5，
// 画的时候拿 kind 来查颜色。想换配色只改这里。
const QColor kGemColors[6] = {
    QColor(0xE7, 0x4C, 0x3C),   // 0 红
    QColor(0x34, 0x98, 0xDB),   // 1 蓝
    QColor(0x2E, 0xCC, 0x71),   // 2 绿
    QColor(0xF1, 0xC4, 0x0F),   // 3 黄
    QColor(0x9B, 0x59, 0xB6),   // 4 紫
    QColor(0x1A, 0xBC, 0x9C),   // 5 青（kKinds=5 时用不到，留着备用）
};

const QColor kBoardBg(0x18, 0x1B, 0x22);   // 棋盘四周的底色（近黑）
const QColor kSlotBg(0x26, 0x2B, 0x36);    // 每个格子的凹槽底色（深灰）

// ---- 缓动函数：输入 0..1，输出 0..1，让动画“先快后慢”而不是匀速 ----
// 先快后慢（下落、补入用）：开头冲出去，落地前越来越慢
double easeOutCubic(double t) {
    const double u = 1.0 - t;
    return 1.0 - u * u * u;
}
// 落地时轻微回弹（补入的新宝石用）：略微冲过终点再弹回来
double easeOutBack(double t) {
    const double c1 = 1.70158;
    const double c3 = c1 + 1.0;
    const double u = t - 1.0;
    return 1.0 + c3 * u * u * u + c1 * u * u;
}

} // namespace

// -----------------------------------------------------------------------------
// 构造函数：初始化成员变量、设好控件属性，然后铺一局新棋
// -----------------------------------------------------------------------------
GameWidget::GameWidget(QWidget *parent)
    : QWidget(parent)
{
    // memset 按字节填充：0xFF 填满一个 int 刚好就是 -1（二进制补码）
    // 也就是"整张棋盘全是空格"，下一步 newBoard() 会填满它
    std::memset(m_board, -1, sizeof(m_board));

    setMinimumSize(N * 40, N * 40);     // 最小 6×40 = 240 见方，再小就不画了
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);  // 允许布局拉大它
    setCursor(Qt::PointingHandCursor);  // 鼠标移进来变成小手，暗示"能点"

    // 动画辅助表先清干净：m_flash 全 0（没有格子闪烁），
    // m_fromRow 设成"每颗宝石都来自自己那一行"（也就是没有位移）
    std::memset(m_flash, 0, sizeof(m_flash));
    for (int r = 0; r < N; ++r) {
        for (int c = 0; c < N; ++c) {
            m_fromRow[r][c] = r;
            m_delay[r][c] = 0;
        }
    }

    // 动画节拍器：每 16 毫秒走一帧，由 tickAnimation() 推进状态机
    m_animTimer = new QTimer(this);
    m_animTimer->setInterval(kTickMs);
    connect(m_animTimer, &QTimer::timeout, this, &GameWidget::tickAnimation);

    newBoard();                         // 铺一局（保证开局无三连、且有解）
}

// 布局问"你想要多大"，这里回答 6×64。实际大小由布局决定，这个只是参考值。
QSize GameWidget::sizeHint() const
{
    return QSize(N * 64, N * 64);
}

// ---------------------------------------------------------------- 布局计算

// 算出棋盘那块正方形在控件里的位置。
// 控件不一定正好是正方形（窗口拉宽拉高时），所以取宽高里较小的那个，
// 再向下取整到 N 的倍数 —— 保证每个格子都是整数像素，不会出现半像素的模糊边。
QRect GameWidget::boardRect() const
{
    const int side = std::min(width(), height());   // 能用的边长
    const int cell = side / N;                      // 单格边长（整数）
    const int boardSide = cell * N;                 // 棋盘实际边长（略小于 side）
    // 多出来的空间平均分到左右、上下，实现"居中"
    return QRect((width() - boardSide) / 2, (height() - boardSide) / 2, boardSide, boardSide);
}

// ---------------------------------------------------------------- 绘制

void GameWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    // 背景：中心略亮、四周渐暗，比单一纯色更有层次
    QRadialGradient bgGrad(rect().center(), qMax(width(), height()) * 0.78);
    bgGrad.setColorAt(0.0, QColor(0x22, 0x27, 0x33));
    bgGrad.setColorAt(1.0, kBoardBg);
    p.fillRect(rect(), bgGrad);

    const QRect board = boardRect();
    const int cell = board.width() / N;
    if (cell <= 0)
        return;

    // 棋盘面板：圆角底板 + 细描边，让棋盘从背景里“浮”出来
    const QRectF panel = QRectF(board).adjusted(-8, -8, 8, 8);
    p.setPen(QPen(QColor(255, 255, 255, 22), 1));
    p.setBrush(QColor(0x1F, 0x23, 0x2D));
    p.drawRoundedRect(panel, 18, 18);

    // 格子凹槽：上暗下亮的渐变，像内凹的棋盘格
    for (int r = 0; r < N; ++r) {
        for (int c = 0; c < N; ++c) {
            const QRectF slot(board.x() + c * cell + 3, board.y() + r * cell + 3,
                              cell - 6, cell - 6);
            QLinearGradient slotGrad(slot.topLeft(), slot.bottomLeft());
            slotGrad.setColorAt(0.0, kSlotBg.darker(125));
            slotGrad.setColorAt(1.0, kSlotBg.lighter(108));
            p.setPen(Qt::NoPen);
            p.setBrush(slotGrad);
            p.drawRoundedRect(slot, 10, 10);
        }
    }

    // 特殊宝石提示：受影响区域的高亮光晕（画在宝石下面，不挡图案）
    if (!m_hints.isEmpty() && m_hintClock.isValid()) {
        const double life = 900.0;
        const double since = double(m_hintClock.elapsed());
        if (since < life) {
            const double fade = 1.0 - since / life;
            for (const SpecialHint &h : m_hints) {
                QRectF area;
                if (h.shape == ShapeLine4 && h.horizontal) {
                    area = QRectF(board.x(), board.y() + h.row * cell, board.width(), cell);
                } else if (h.shape == ShapeLine4) {
                    area = QRectF(board.x() + h.col * cell, board.y(), cell, board.height());
                } else if (h.shape == ShapeLine5) {
                    area = QRectF(board);
                } else {
                    const int r0 = std::max(0, h.row - 1);
                    const int c0 = std::max(0, h.col - 1);
                    const int r1 = std::min(N - 1, h.row + 1);
                    const int c1 = std::min(N - 1, h.col + 1);
                    area = QRectF(board.x() + c0 * cell, board.y() + r0 * cell,
                                  (c1 - c0 + 1) * cell, (r1 - r0 + 1) * cell);
                }
                p.setPen(QPen(QColor(255, 226, 130, int(190 * fade)), 2));
                p.setBrush(QColor(255, 226, 130, int(55 * fade)));
                p.drawRoundedRect(area.adjusted(3, 3, -3, -3), 12, 12);
            }
        }
    }

    const double flashT = flashProgress();
    for (int r = 0; r < N; ++r) {
        for (int c = 0; c < N; ++c) {
            const int kind = m_board[r][c];
            if (kind < 0)
                continue;

            const double offset = animOffsetRows(r, c);
            QRectF gem(board.x() + c * cell + 5,
                       board.y() + (r + offset) * cell + 5,
                       cell - 10, cell - 10);

            const bool selected = (r == m_selRow && c == m_selCol);
            const bool flashing = (m_animState == AnimFlash && m_flash[r][c]);

            if (flashing) {
                // 缓动：先“鼓”一下再收缩消失（0~0.35 放大到 1.2，0.35~1 缩到 0）
                double s;
                if (flashT < 0.35) {
                    const double u = flashT / 0.35;
                    s = 1.0 + 0.20 * (1.0 - (1.0 - u) * (1.0 - u));   // 先快后慢地放大
                } else {
                    const double u = (flashT - 0.35) / 0.65;
                    s = 1.2 * (1.0 - u * u);                           // 加速缩小到 0
                }
                s = std::max(0.05, s);
                const QPointF ctr = gem.center();
                gem = QRectF(ctr.x() - gem.width() * s / 2, ctr.y() - gem.height() * s / 2,
                             gem.width() * s, gem.height() * s);
            } else if (selected) {
                gem.adjust(-2, -2, 2, 2);
            }

            drawGem(p, gem, kind, selected);

            if (flashing) {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(255, 255, 255, int(210 * flashT)));
                p.drawRoundedRect(gem, 10, 10);
            }
        }
    }

    // 特殊宝石名称横幅：居中显示一小会儿后淡出
    if (!m_hints.isEmpty() && m_hintClock.isValid()) {
        const double life = 950.0;
        const double since = double(m_hintClock.elapsed());
        if (since < life) {
            const double alpha = std::min(1.0, (life - since) / 300.0);
            QString text;
            for (const SpecialHint &h : m_hints) {
                QString one;
                switch (h.shape) {
                case ShapeLine4:
                    one = h.horizontal ? QStringLiteral("整行爆破！") : QStringLiteral("整列爆破！");
                    break;
                case ShapeLine5:
                    one = QStringLiteral("同色全消！");
                    break;
                case ShapeL:
                case ShapeT:
                case ShapeCross:
                    one = QStringLiteral("炸弹 3×3！");
                    break;
                default:
                    break;
                }
                if (!one.isEmpty()) {
                    if (!text.isEmpty()) text += QStringLiteral("  ");
                    text += one;
                }
            }
            if (!text.isEmpty()) {
                QFont f = p.font();
                f.setBold(true);
                f.setPixelSize(std::max(16, cell * 2 / 5));
                p.setFont(f);
                const QFontMetrics fm(f);
                const QSize ts = fm.size(Qt::TextSingleLine, text);
                const QRectF pill(board.center().x() - ts.width() / 2.0 - 16,
                                  board.center().y() - ts.height() / 2.0 - 10,
                                  ts.width() + 32, ts.height() + 20);
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(10, 12, 16, int(170 * alpha)));
                p.drawRoundedRect(pill, pill.height() / 2, pill.height() / 2);
                p.setPen(QColor(255, 226, 130, int(255 * alpha)));
                p.drawText(pill, Qt::AlignCenter, text);
            }
        }
    }

    const int badRows[2] = {m_badR1, m_badR2};
    const int badCols[2] = {m_badC1, m_badC2};
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(0xFF, 0x53, 0x53), 3));
    for (int i = 0; i < 2; ++i) {
        if (badRows[i] < 0 || badCols[i] < 0)
            continue;
        const QRectF bad(board.x() + badCols[i] * cell + 2, board.y() + badRows[i] * cell + 2,
                         cell - 4, cell - 4);
        p.drawRoundedRect(bad, 10, 10);
    }
}

void GameWidget::drawGem(QPainter &p, const QRectF &rect, int kind, bool selected) const
{
    const QColor color = kGemColors[kind % 6];
    const QRectF body = rect.adjusted(1.5, 1.5, -1.5, -1.5);
    const qreal radius = body.width() * 0.26;   // 圆角随格子大小缩放，缩窗口也不违和

    // ① 投影：向右下偏移一点的半透明黑，营造立体感
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 80));
    p.drawRoundedRect(body.translated(0, 3), radius, radius);

    // ② 宝石主体：左上亮、右下暗的线性渐变
    QLinearGradient bodyGrad(body.topLeft(), body.bottomRight());
    bodyGrad.setColorAt(0.0, color.lighter(135));
    bodyGrad.setColorAt(0.55, color);
    bodyGrad.setColorAt(1.0, color.darker(145));
    p.setBrush(bodyGrad);
    p.setPen(QPen(color.darker(175), 2));
    p.drawRoundedRect(body, radius, radius);

    // ③ 顶部高光：一条白色渐隐的“反光”
    const QRectF highlight(body.left() + body.width() * 0.16,
                           body.top() + body.height() * 0.10,
                           body.width() * 0.68,
                           body.height() * 0.36);
    QLinearGradient hlGrad(highlight.topLeft(), highlight.bottomLeft());
    hlGrad.setColorAt(0.0, QColor(255, 255, 255, 150));
    hlGrad.setColorAt(1.0, QColor(255, 255, 255, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(hlGrad);
    p.drawRoundedRect(highlight, highlight.height() * 0.5, highlight.height() * 0.5);

    // ④ 选中：白色描边 + 外圈柔光
    if (selected) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(255, 255, 255, 235), 3));
        p.drawRoundedRect(body.adjusted(1, 1, -1, -1), radius, radius);
        p.setPen(QPen(QColor(255, 255, 255, 80), 6));
        p.drawRoundedRect(body.adjusted(-2, -2, 2, 2), radius, radius);
    }
}

// ---------------------------------------------------------------- 核心逻辑

// 【核心判定】扫描一整张棋盘表，把"三个以上连在一起"的格子标进 marks。
//
// 参数：
//   board : 要扫的表。故意做成参数而不是直接用 m_board，
//           这样 hasPossibleMove() 才能拿"假设交换后的临时表"来调用它。
//   marks : 输出参数，同样是 N×N。1 = 这个格子要消掉，0 = 不用消。
// 返回：  true 表示至少找到一处三连。
//
// 算法：游程（run-length）扫描。横向扫一遍、纵向扫一遍；
// 每一段先数出"有多长"，够 3 个就整段标记。
// 这样 4 连、5 连会被自然处理，不需要为每种长度单独写条件。
bool GameWidget::scan(const int board[N][N], int marks[N][N])
{
    // 先把标记表清空，因为 marks 是调用方传进来的，可能还留着上次的旧值
    for (int r = 0; r < N; ++r)
        for (int c = 0; c < N; ++c)
            marks[r][c] = 0;

    bool any = false;

    // ── 横向：逐行扫 ──
    for (int r = 0; r < N; ++r) {
        // currentPosition = 当前扫到的列位置（也就是这一段的起点），从行首 0 开始
        int currentPosition = 0;
        while (currentPosition < N) {
            // currentColor = 从 currentPosition 开始这一整段"连续同色"的颜色值
            //   0~4：宝石颜色编号（就是 kGemColors 的下标）
            //   -1 ：空格（消除后、下落前会短暂出现）
            const int currentColor = board[r][currentPosition];

            int len = 1;                        // 这一段有多长（至少包含起点自己这一格）
            while (currentPosition + len < N
                   && board[r][currentPosition + len] == currentColor)
                ++len;                          // 往后数，直到颜色变了或出界

            if (currentColor >= 0 && len >= 3) {   // >=0 排除"一串空格"被误判成三连
                for (int k = 0; k < len; ++k)
                    marks[r][currentPosition + k] = 1;   // 整段标记（4 连就标 4 格）
                any = true;                     // 记下"至少找到过一处"
            }

            currentPosition += len;             // 跳到下一段的开头，不重复检查
        }
    }

    // ── 纵向：逐列扫，逻辑同上，只是把"行"和"列"的角色对调 ──
    for (int c = 0; c < N; ++c) {
        // currentPosition = 当前扫到的行位置（这一段的起点），从列首 0 开始
        int currentPosition = 0;
        while (currentPosition < N) {
            // currentColor 同上：这一整段连续同色的颜色值（0~4，-1 是空格）
            const int currentColor = board[currentPosition][c];

            int len = 1;                        // 这一段有多长（至少包含起点自己这一格）
            while (currentPosition + len < N
                   && board[currentPosition + len][c] == currentColor)
                ++len;                          // 往下数，直到颜色变了或出界

            if (currentColor >= 0 && len >= 3) {   // 同样排除空格段
                for (int k = 0; k < len; ++k)
                    marks[currentPosition + k][c] = 1;   // 整段标记（纵向 4 连就标 4 格）
                any = true;
            }

            currentPosition += len;             // 跳到下一段的开头
        }
    }

    return any;
}

// 对"当前棋盘"做一次判定，就是个薄封装。传 marks 进去、拿结果出来。
bool GameWidget::findMatches(int marks[N][N]) const
{
    return scan(m_board, marks);
}

// 判断棋盘上还有没有"能凑成三连"的一步棋。
//
// 做法：把棋盘复制一份 b，对每个格子和它右边/下边的邻居交换一下，
// 看交换后的 b 有没有三连。有就说明这一步能走。
// 关键点是必须复制（memcpy）—— 不能直接改 m_board 去试，
// 否则试完就把真实棋盘搅乱了。
//
// 6×6 最多试 2×36 次，每次扫一遍 36 格，开销极小，随便调。
bool GameWidget::hasPossibleMove() const
{
    int b[N][N];
    int marks[N][N];

    for (int r = 0; r < N; ++r) {
        for (int c = 0; c < N; ++c) {
            if (c + 1 < N) {                     // 试：和右边的格子换
                std::memcpy(b, m_board, sizeof(b));   // 复制一份当前局面
                std::swap(b[r][c], b[r][c + 1]);
                if (scan(b, marks))
                    return true;                 // 能消，立刻返回
            }
            if (r + 1 < N) {                     // 试：和下面的格子换
                std::memcpy(b, m_board, sizeof(b));
                std::swap(b[r][c], b[r + 1][c]);
                if (scan(b, marks))
                    return true;
            }
        }
    }
    return false;                                // 全试完了，一步都走不通
}

// 铺一局新棋（开局调用，也用于"无解时重排"）。
//
// 有两层 do-while，各解决一个坑：
//   内层：随机出一个颜色后，检查它是否会和左边两格 / 上边两格凑成三连，
//         会的话重新抽 —— 这样铺完不会出现"开局就自带三连、一进来就自动消"。
//   外层：如果铺完发现整盘一步都走不了（死局），就整盘重铺。
//         guard 是计数器，最多重铺 50 次，防止极端情况下死循环。
void GameWidget::newBoard()
{
    m_hints.clear();
    int guard = 0;
    do {
        for (int r = 0; r < N; ++r) {
            for (int c = 0; c < N; ++c) {
                // newColor = 这一格"准备填进去"的新颜色，随机抽一个 0~4
                int newColor = 0;
                do {
                    newColor = QRandomGenerator::global()->bounded(kKinds);
                    // 如果它会和左边两格、或上边两格同色（凑成三连），就丢掉重抽
                } while ((c >= 2 && m_board[r][c - 1] == newColor && m_board[r][c - 2] == newColor)
                         || (r >= 2 && m_board[r - 1][c] == newColor && m_board[r - 2][c] == newColor));
                m_board[r][c] = newColor;
            }
        }
    } while (!hasPossibleMove() && ++guard < 50);

    m_selRow = m_selCol = -1;                    // 新棋局，清掉选中状态
}

// 把 marks 里标了 1 的格子清成 -1（空格），返回一共清掉几颗。
// 返回值用来算分：颗数 × kScorePerGem。
int GameWidget::clearMarked(const int marks[N][N])
{
    // 「待消除集合」用队列组织：先把要消的坐标全部入队，再逐个出队清除。
    // 用队列（先进先出）而不是直接双层循环，好处是：
    //   1) 语义上就是课件说的"队列：处理待消除集合"；
    //   2) 以后要加"炸弹扩散/连锁触发"时，可以在出队过程中继续 push 新坐标，
    //      队列动态增长，不会漏格。
    std::queue<QPoint> toClear;
    for (int r = 0; r < N; ++r)
        for (int c = 0; c < N; ++c)
            if (marks[r][c])
                toClear.push(QPoint(c, r));    // QPoint 是 (x=列, y=行)

    int n = 0;
    while (!toClear.empty()) {
        const QPoint p = toClear.front();      // 先进先出
        toClear.pop();
        m_board[p.y()][p.x()] = -1;            // -1 = 空，下一步 dropGems 挪下来、refillTop 补新
        ++n;
    }
    return n;
}

// 重力第一步：每列把宝石往下压实，返回一共移动了多少格。
//
// 双指针实现：write 是写指针（从最底下开始），r 是读指针（从下往上扫）。
//   例子：一列从上到下是 [空, 2, 空, 5, 空, 3]
//   扫完 → [空, 空, 空, 2, 5, 3]，此时 write = 2
//
// 和"塌陷+补充一起做"的老写法相比，拆开的两个好处：
//   1) 返回 moved，动画可以据此判断"这一帧有没有东西在掉"；
//   2) 塌陷和补新宝石分成两个阶段，可以做"先看到掉下来、再看到新宝石出现"。
int GameWidget::dropGems()
{
    int moved = 0;
    for (int c = 0; c < N; ++c) {
        int write = N - 1;                       // 写指针，从最底下开始
        for (int r = N - 1; r >= 0; --r) {       // 读指针从下往上扫
            if (m_board[r][c] < 0)               // 空格跳过
                continue;
            if (write != r) {                    // 需要往下搬
                m_board[write][c] = m_board[r][c];
                m_board[r][c] = -1;              // 原位置清空，不留副本
                ++moved;
            }
            --write;
        }
    }
    return moved;
}

// 重力第二步：把顶部的空格补上新宝石，返回补了几颗。
// 这是"自动填充"—— 唯一凭空产生新宝石的地方。
// 故意不检查三连：补出来的连锁是好事，交给 resolve() 的循环继续处理。
int GameWidget::refillTop()
{
    int added = 0;
    for (int c = 0; c < N; ++c) {
        for (int r = 0; r < N; ++r) {
            if (m_board[r][c] < 0) {
                m_board[r][c] = QRandomGenerator::global()->bounded(kKinds);
                ++added;
            }
        }
    }
    return added;
}

// =============================================================================
//                        形状识别 + 形状效果
//
// 三连   → 只消这 3 个
// 四连   → 那条线整行（横四）或整列（竖四）全消
// 五连   → 全场同色全消
// L/T/十字 → 以交叉点为中心炸 3x3（最多 9 格）
//
// 做法：先把所有"长度 >= 3 的同色线段"找出来（collectRuns），
// 再把线段建成图、用 BFS 合并成组（analyzeGroups），最后按组的形状扩展 marks。
// =============================================================================

// 扫出所有长度 >= 3 的同色线段，写进 runs[]
int GameWidget::collectRuns(const int board[N][N], Run runs[], int maxRuns)
{
    int count = 0;

    // 横向
    for (int r = 0; r < N; ++r) {
        int c = 0;
        while (c < N) {
            const int color = board[r][c];
            int len = 1;
            while (c + len < N && board[r][c + len] == color)
                ++len;
            if (color >= 0 && len >= 3 && count < maxRuns)
                runs[count++] = Run{true, r, c, len};
            c += len;
        }
    }

    // 纵向
    for (int c = 0; c < N; ++c) {
        int r = 0;
        while (r < N) {
            const int color = board[r][c];
            int len = 1;
            while (r + len < N && board[r + len][c] == color)
                ++len;
            if (color >= 0 && len >= 3 && count < maxRuns)
                runs[count++] = Run{false, c, r, len};
            r += len;
        }
    }

    return count;
}

// 把相交的线段合并成"组"，并判定每组是直线几连 / L / T / 十字
//
// 用图来做：线段 = 顶点，"两条线段共享某个格子" = 边；
// 求连通分量就是一次 BFS（广度优先搜索），待处理集合用队列。
int GameWidget::analyzeGroups(MatchGroup groups[], int maxGroups) const
{
    Run runs[32];
    const int runCount = collectRuns(m_board, runs, 32);
    if (runCount == 0)
        return 0;

    // 线段内部第 k 格 → 压平下标
    auto idxOf = [](const Run &run, int k) {
        return run.horizontal ? run.line * N + run.start + k
                              : (run.start + k) * N + run.line;
    };

    // ---- ① 建图：格子 → 占用它的线段（倒排表，天然知道谁和谁相交）----
    QList<int> cellRuns[N * N];
    for (int i = 0; i < runCount; ++i)
        for (int k = 0; k < runs[i].len; ++k)
            cellRuns[idxOf(runs[i], k)].append(i);

    QList<int> adj[32];                  // 线段邻接表
    for (int id = 0; id < N * N; ++id) {
        const QList<int> &owners = cellRuns[id];
        for (int a = 0; a < owners.size(); ++a)
            for (int b = a + 1; b < owners.size(); ++b) {
                adj[owners[a]].append(owners[b]);   // 共享格子 → 连边
                adj[owners[b]].append(owners[a]);
            }
    }

    // ---- ② BFS 求连通分量 ----
    bool visited[32] = {};
    int out = 0;
    for (int start = 0; start < runCount && out < maxGroups; ++start) {
        if (visited[start])
            continue;

        std::queue<int> pending;         // ★ 队列：待访问的线段（先进先出 = 一圈圈扩）
        pending.push(start);
        visited[start] = true;

        int members[32];
        int memberCount = 0;
        while (!pending.empty()) {
            const int u = pending.front();
            pending.pop();
            members[memberCount++] = u;

            for (int v : adj[u]) {
                if (!visited[v]) {
                    visited[v] = true;
                    pending.push(v);
                }
            }
        }

        // 收集这一组的格子（去重），并统计每格被几条线段覆盖
        int hit[N * N] = {};
        int cover[N * N] = {};
        MatchGroup group;
        for (int m = 0; m < memberCount; ++m) {
            const Run &run = runs[members[m]];
            for (int k = 0; k < run.len; ++k) {
                const int id = idxOf(run, k);
                hit[id] = 1;
                ++cover[id];
            }
        }
        for (int id = 0; id < N * N; ++id)
            if (hit[id])
                group.cells[group.cellCount++] = id;

        // 交叉点 = 被最多线段覆盖的格子
        int best = 0;
        int anchorId = group.cells[0];
        for (int i = 0; i < group.cellCount; ++i) {
            const int id = group.cells[i];
            if (cover[id] > best) {
                best = cover[id];
                anchorId = id;
            }
        }

        // ---- 判形状 ----
        if (memberCount == 1) {
            const Run &run = runs[members[0]];
            group.horizontal = run.horizontal;
            group.shape = (run.len >= 5) ? ShapeLine5
                        : (run.len == 4) ? ShapeLine4
                                         : ShapeLine3;
            anchorId = idxOf(run, run.len / 2);     // 直线组取中点
        } else {
            const Run *h = nullptr;
            const Run *v = nullptr;
            for (int m = 0; m < memberCount; ++m) {
                const Run &run = runs[members[m]];
                if (run.horizontal && !h) h = &run;
                if (!run.horizontal && !v) v = &run;
            }
            if (h && v) {
                // 交点在横线端点？在竖线端点？两个端点都在 → L，只在一个 → T，都在中部 → 十字
                const int ar = anchorId / N;
                const int ac = anchorId % N;
                const bool hEnd = (ac == h->start) || (ac == h->start + h->len - 1);
                const bool vEnd = (ar == v->start) || (ar == v->start + v->len - 1);
                group.shape = (hEnd && vEnd) ? ShapeL
                            : (hEnd || vEnd) ? ShapeT
                                             : ShapeCross;
                group.horizontal = h->horizontal;
            } else {
                group.shape = ShapeCross;       // 多条同向线段（兜底）
            }
        }

        group.anchorRow = anchorId / N;
        group.anchorCol = anchorId % N;
        groups[out++] = group;
    }

    return out;
}

// 按形状把额外要消的格子标进 marks
void GameWidget::expandByShape(const MatchGroup &group, int marks[N][N]) const
{
    switch (group.shape) {
    case ShapeLine4:
        // 四连：横四删整行，竖四删整列
        if (group.horizontal) {
            for (int c = 0; c < N; ++c)
                marks[group.anchorRow][c] = 1;
        } else {
            for (int r = 0; r < N; ++r)
                marks[r][group.anchorCol] = 1;
        }
        break;

    case ShapeLine5: {
        // 五连：场上所有同色全删
        const int color = m_board[group.anchorRow][group.anchorCol];
        for (int r = 0; r < N; ++r)
            for (int c = 0; c < N; ++c)
                if (m_board[r][c] == color)
                    marks[r][c] = 1;
        break;
    }

    case ShapeL:
    case ShapeT:
    case ShapeCross:
        // L / T / 十字：以交叉点为中心炸 3x3（最多 9 格）
        for (int r = group.anchorRow - 1; r <= group.anchorRow + 1; ++r)
            for (int c = group.anchorCol - 1; c <= group.anchorCol + 1; ++c)
                if (isInside(r, c))
                    marks[r][c] = 1;
        break;

    case ShapeLine3:
    default:
        break;      // 普通三连：不扩展
    }
}

// 找本层的匹配，并按形状扩展 marks（返回 false 表示这层没得消）
bool GameWidget::prepareLayer(int marks[N][N])
{
    if (!findMatches(marks)) {
        m_hints.clear();
        return false;
    }

    MatchGroup groups[8];
    const int count = analyzeGroups(groups, 8);
    m_hints.clear();
    for (int i = 0; i < count; ++i) {
        expandByShape(groups[i], marks);
        if (groups[i].shape != ShapeLine3) {
            SpecialHint h;
            h.shape = groups[i].shape;
            h.horizontal = groups[i].horizontal;
            h.row = groups[i].anchorRow;
            h.col = groups[i].anchorCol;
            m_hints.append(h);
        }
    }
    if (!m_hints.isEmpty())
        m_hintClock.restart();     // 从这一刻开始计时，绘制时按剩余时间淡出
    return true;
}

// =============================================================================
//                        动画状态机（连锁的三个阶段）
//
//   resolve()            找到匹配 → 进入「闪烁」
//   AnimFlash  (150ms)   要消的宝石先放大再缩小泛白；结束后真正清空、算分
//   AnimFall   (240ms+)  宝石一颗一颗往下掉（先快后慢，同列相邻的每颗隔 45ms 起跑）
//   AnimDropIn (220ms+)  顶部新宝石从棋盘上方一颗一颗落入
//   然后回到「闪烁」看有没有新匹配；没有就 finishCascade()
//
// 每一帧由 QTimer 触发 tickAnimation()，paintEvent 按 m_animElapsed 画中间状态。
// 这样中间过程才画得出来 —— 老版本是一口气算完只 update() 一次，所以看不到动画。
// =============================================================================

// 入口：交换成功（或发现还有匹配）时调用
void GameWidget::resolve()
{
    m_level = 0;

    int marks[N][N];
    if (!prepareLayer(marks)) {   // 找匹配 + 按形状扩展（四连整行 / 五连同色 / L·T·十字炸 3x3）
        finishCascade();          // 没得消，直接收尾
        return;
    }
    beginFlash(marks);
}

// 阶段 1：把要消的格子标进 m_flash，让它们闪 150ms
void GameWidget::beginFlash(const int marks[N][N])
{
    ++m_level;
    std::memcpy(m_flash, marks, sizeof(m_flash));

    m_animState = AnimFlash;
    m_animElapsed = 0;
    m_animTimer->start(kTickMs);
    update();
}

// 闪烁进度：0 → 1
double GameWidget::flashProgress() const
{
    if (m_animState != AnimFlash)
        return 0.0;
    return std::min(1.0, double(m_animElapsed) / kFlashMs);
}

// 阶段 2：真正清空 + 计算每颗宝石从哪一行落下来
void GameWidget::beginFall()
{
    // ① 先按"还没塌陷"的局面，算出每个目标格的宝石来自第几行、什么时候起跑。
    //    同一列里，越靠下的宝石越早起跑，于是看起来是"一颗一颗"掉下来的。
    int movedGems = 0;
    for (int c = 0; c < N; ++c) {
        int write = N - 1;          // 目标位置（从最底下开始）
        int order = 0;              // 这一列里第几个要动的
        for (int r = N - 1; r >= 0; --r) {
            if (m_board[r][c] < 0)
                continue;           // 空格跳过
            m_fromRow[write][c] = r;
            if (r == write) {
                m_delay[write][c] = 0;               // 本来就在原位，不用动
            } else {
                m_delay[write][c] = order * kStaggerMs;
                ++order;
                ++movedGems;
            }
            --write;
        }
        for (int r = write; r >= 0; --r) {           // 顶部空出来的格，先把来源设成自己
            m_fromRow[r][c] = r;
            m_delay[r][c] = 0;
        }
    }

    // ② 数据真正塌陷
    dropGems();
    emit cascadeStep(m_level, StepFall, movedGems);

    m_animState = AnimFall;
    m_animElapsed = 0;
    m_animTimer->start(kTickMs);
    update();
}

// 阶段 3：补顶部新宝石，让它们从棋盘上方落入
void GameWidget::beginDropIn()
{
    int added = 0;
    for (int c = 0; c < N; ++c) {
        // ① 先把这一列"已经落好的宝石"归位：来源 = 自己、延迟 = 0。
        //    不这么做的话，它们身上还记着上一阶段（下落）的起始行，
        //    会被 animOffsetRows 判成"还在半路上"，于是又掉一遍（重复下落）。
        for (int r = 0; r < N; ++r) {
            if (m_board[r][c] >= 0) {
                m_fromRow[r][c] = r;
                m_delay[r][c] = 0;
            }
        }

        // ② 空格一定集中在顶部：从最下面那个空格开始，依次给一个"上方第几行"的来源
        int holes = 0;
        for (int r = 0; r < N; ++r)
            if (m_board[r][c] < 0)
                ++holes;

        int idx = 0;
        for (int r = N - 1; r >= 0; --r) {           // 从下往上找空格
            if (m_board[r][c] >= 0)
                continue;
            m_fromRow[r][c] = -(holes - idx);        // 负数 = 从棋盘上方落进来
            m_delay[r][c] = idx * kStaggerMs;
            ++idx;
            ++added;
        }
    }

    // ③ 数据真正补满
    refillTop();
    emit cascadeStep(m_level, StepRefill, added);

    m_animState = AnimDropIn;
    m_animElapsed = 0;
    m_animTimer->start(kTickMs);
    update();
}

// 每 16ms 走一帧：推进时间，到点了就切下一个阶段
void GameWidget::tickAnimation()
{
    if (m_animState == AnimIdle) {
        m_animTimer->stop();
        return;
    }

    m_animElapsed += kTickMs;

    if (m_animState == AnimFlash) {
        // 闪烁结束 → 真正消除并开始下落
        if (m_animElapsed < kFlashMs)
            return update();

        const int cleared = clearMarked(m_flash);
        std::memset(m_flash, 0, sizeof(m_flash));
        if (cleared > 0) {
            m_score += cleared * kScorePerGem;       // 每颗 10 分：消 3 颗 = 30 分
            emit scoreChanged(m_score);
            emit cascadeStep(m_level, StepClear, cleared);
            checkTarget();                           // 目标分模式下到分就结束
        }
        beginFall();
        return;
    }

    if (m_animState == AnimFall) {
        // 等最后一颗（延迟最大那颗）也落完
        if (m_animElapsed >= kFallMs + N * kStaggerMs)
            beginDropIn();
        else
            update();
        return;
    }

    if (m_animState == AnimDropIn) {
        if (m_animElapsed < kDropInMs + N * kStaggerMs)
            return update();

        // 这一层结束：还有匹配就再来一层，否则收尾
        int marks[N][N];
        if (prepareLayer(marks))
            beginFlash(marks);
        else
            finishCascade();
        return;
    }
}

// 收尾：停掉定时器、清干净动画数据，然后检查死局
void GameWidget::finishCascade()
{
    m_animState = AnimIdle;
    m_animTimer->stop();
    m_animElapsed = 0;
    m_level = 0;

    for (int r = 0; r < N; ++r) {
        for (int c = 0; c < N; ++c) {
            m_fromRow[r][c] = r;
            m_delay[r][c] = 0;
        }
    }

    // 连锁全部结算完：把这一步写进两张"同步"的线性表
    //   ① m_moveLog  第 i 条 = 操作 "[起始行,起始列]->[目标行,目标列]"
    //   ② m_scoreLog 第 i 条 = 这一步之后的累计得分
    // 两张表长度永远相同，下标 i 指向同一步操作。
    if (m_pendingR1 >= 0) {
        const QString move = QStringLiteral("[%1,%2]->[%3,%4]")
                                 .arg(m_pendingR1).arg(m_pendingC1)
                                 .arg(m_pendingR2).arg(m_pendingC2);
        m_moveLog.append(move);
        m_scoreLog.append(m_score);
        emit moveLogged(move, m_score);

        m_pendingR1 = m_pendingC1 = m_pendingR2 = m_pendingC2 = -1;
    }

    // 一步都走不动（死局）→ 整盘重排，并通知外壳弹提示
    if (!hasPossibleMove()) {
        newBoard();
        emit boardReshuffled();
        emit scoreChanged(m_score);
    }

    update();
}

// 这颗宝石当前偏离自己格子多少"格"：0 = 正好在位；负值 = 还在上方
//   AnimFall   : 从 m_fromRow[r][c] 那一行滑下来（m_fromRow < r）
//   AnimDropIn : 从棋盘上方的负数行滑进来
double GameWidget::animOffsetRows(int row, int col) const
{
    if (m_animState != AnimFall && m_animState != AnimDropIn)
        return 0.0;

    const int from = m_fromRow[row][col];
    if (from == row)
        return 0.0;                       // 本来就在原位

    const int dur = (m_animState == AnimFall) ? kFallMs : kDropInMs;
    const int passed = m_animElapsed - m_delay[row][col];
    if (passed <= 0)
        return from - row;                // 还没起跑，停在起点

    const double t = std::min(1.0, double(passed) / dur);
    // 下落：先快后慢（easeOutCubic）；顶部补入：落地时轻微回弹（easeOutBack）
    const double eased = (m_animState == AnimFall) ? easeOutCubic(t) : easeOutBack(t);
    return (from - row) * (1.0 - eased);  // 收敛到 0
}

// 非法交换的提示：把两个格子记下来（paintEvent 会给它们画红框），
// 240 毫秒后自动清掉。
//
// QTimer::singleShot(毫秒, 上下文对象, lambda) 的第二个参数很重要：
// 它保证"如果 GameWidget 在这 240ms 内被销毁了，lambda 不会执行"，
// 否则 lambda 里的 this 就成了野指针。
void GameWidget::flashInvalid(int r1, int c1, int r2, int c2)
{
    m_badR1 = r1;
    m_badC1 = c1;
    m_badR2 = r2;
    m_badC2 = c2;
    update();

    QTimer::singleShot(240, this, [this] {
        m_badR1 = m_badC1 = m_badR2 = m_badC2 = -1;
        update();
    });
}

// ---------------------------------------------------------------- 交互

// 处理鼠标按下：把"屏幕坐标"翻译成"第几行第几列"，再决定是选中还是交换。
//
//   坐标换算：列 = (鼠标x - 棋盘左边) / 单格边长
//             行 = (鼠标y - 棋盘上边) / 单格边长
//
// 五个分支：
//   1) 不是左键          → 交给基类，什么也不做
//   2) 点在棋盘外面      → 忽略
//   3) 还没有选中任何格子 → 选中这一格
//   4) 点的就是已选中的格子 → 取消选中
//   5) 点的是不相邻的格子 → 改选新的；相邻 → 交换并判定
void GameWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }

    if (isAnimating())
        return;                    // 动画播放中不接受点击，否则会和位移/消除打架

    if (m_finished)
        return;                    // 目标分模式下已通关，不再接受操作

    const QRect board = boardRect();
    const int cell = board.width() / N;
    if (cell <= 0)
        return;

    const QPoint pos = event->position().toPoint();   // Qt6：position() 返回 QPointF
    if (!board.contains(pos))
        return;                                       // 点在棋盘外面（四周留白处）

    const int col = (pos.x() - board.x()) / cell;
    const int row = (pos.y() - board.y()) / cell;
    if (!isInside(row, col))
        return;                                       // 理论上有 contains 就够了，这里是双保险

    // 情况 3：第一次点，选中
    if (m_selRow < 0) {
        m_selRow = row;
        m_selCol = col;
        update();                                     // 重画，让白框显示出来
        return;
    }

    // 情况 4：点自己，取消选中
    if (m_selRow == row && m_selCol == col) {
        m_selRow = m_selCol = -1;
        update();
        return;
    }

    const int r1 = m_selRow;
    const int c1 = m_selCol;

    // 情况 5a：不相邻（斜着、隔着好几格都算），改选新的这一格
    // 曼哈顿距离 = |行差| + |列差|，等于 1 才是上下左右相邻
    if (std::abs(r1 - row) + std::abs(c1 - col) != 1) {
        m_selRow = row;
        m_selCol = col;
        update();
        return;
    }

    // 情况 5b：相邻 → 先交换试试
    pushSnapshot();                                  // 存一份局面，供"回退"用
    std::swap(m_board[r1][c1], m_board[row][col]);

    int marks[N][N];
    if (findMatches(marks)) {
        // 换出了三连：正式生效，进入消除流程
        m_selRow = m_selCol = -1;

        // 先记下这次交换的两个格子；等连锁全部结算完（finishCascade）
        // 再连同得分一起写进两张线性表 —— 这样日志里"一步 = 一条"，不含中间过程。
        m_pendingR1 = r1;
        m_pendingC1 = c1;
        m_pendingR2 = row;
        m_pendingC2 = col;

        update();
        resolve();
    } else {
        // 换不出三连：把数据换回去（画面看着就像没动），闪个红框提示
        std::swap(m_board[r1][c1], m_board[row][col]);
        m_undoStack.removeLast();                    // 这一手不算数，别留在回退栈里
        m_selRow = m_selCol = -1;
        flashInvalid(r1, c1, row, col);
        update();
    }
}

// 切换模式：会重开一局（分数、日志、回退栈全部清空）
void GameWidget::setMode(Mode mode)
{
    if (m_mode == mode)
        return;
    m_mode = mode;
    emit modeChanged(int(mode));
    restart();
}

// 目标分模式下检查是否达标；达标就标记结束并通知外壳
void GameWidget::checkTarget()
{
    if (m_finished || m_mode != ModeTarget)
        return;                       // 已通关 / 无尽模式 → 不用检查
    if (m_score < kTargetScore)
        return;                       // 还没到

    m_finished = true;
    emit targetReached(kTargetScore);
}

// 「重新开始」按钮调这个：分数清零、清掉各种临时状态、重铺棋盘。
void GameWidget::restart()
{
    // 先把动画停掉，否则重开后定时器还在按旧数据推进
    m_animTimer->stop();
    m_animState = AnimIdle;
    m_animElapsed = 0;
    m_level = 0;
    m_finished = false;                              // 重开就不再是"已通关"
    std::memset(m_flash, 0, sizeof(m_flash));
    for (int r = 0; r < N; ++r) {
        for (int c = 0; c < N; ++c) {
            m_fromRow[r][c] = r;
            m_delay[r][c] = 0;
        }
    }

    m_score = 0;
    m_selRow = m_selCol = -1;
    m_badR1 = m_badC1 = m_badR2 = m_badC2 = -1;
    m_undoStack.clear();                             // 新的一局，回退历史也清空
    m_moveLog.clear();                               // 两张线性表一起清空（保持同步）
    m_scoreLog.clear();
    m_pendingR1 = m_pendingC1 = m_pendingR2 = m_pendingC2 = -1;
    m_hints.clear();
    newBoard();
    emit scoreChanged(m_score);                      // 让分支标签显示成 0
    update();
}

// ---------------------------------------------------------------- 回退

// 把当前局面"拍张照"存进回退栈。
// 因为棋盘只是一张 144 字节的 int 数组，拍照非常便宜（memcpy 一下就行），
// 所以可以放心地每走一步存一张。
void GameWidget::pushSnapshot()
{
    Snapshot s;
    std::memcpy(s.board, m_board, sizeof(s.board));   // 复制整张棋盘
    s.score = m_score;                                // 连分数一起记，回退时才能一起还原

    m_undoStack.append(s);
    if (m_undoStack.size() > 50)                      // 最多留 50 步，别越玩越占内存
        m_undoStack.removeFirst();
}

// 回退一步：取出最近一张照片，把棋盘和分数贴回去。
// 因为"界面 = 表的投影"，所以只要改完表 emit + update()，画面自己就对了。
void GameWidget::undo()
{
    if (isAnimating())
        return;                                       // 动画播放中不许回退
    if (m_finished)
        return;                                       // 已通关，不允许再撤销
    if (m_undoStack.isEmpty())
        return;                                       // 没有可回退的步骤，静默返回

    const Snapshot s = m_undoStack.takeLast();        // 取出并移除栈顶
    std::memcpy(m_board, s.board, sizeof(m_board));   // 还原棋盘
    m_score = s.score;                                // 还原分数
    m_selRow = m_selCol = -1;
    m_badR1 = m_badC1 = m_badR2 = m_badC2 = -1;
    m_hints.clear();

    // 撤销一步：两张线性表也要同步退掉最后一条，否则日志和棋盘状态对不上
    if (!m_moveLog.isEmpty())
        m_moveLog.removeLast();
    if (!m_scoreLog.isEmpty())
        m_scoreLog.removeLast();

    emit scoreChanged(m_score);                       // 分数标签跟着变回去
    update();
}
