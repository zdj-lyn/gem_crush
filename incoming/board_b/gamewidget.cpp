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
//     · 改表来推进游戏  （mousePressEvent / newBoard / dropAndRefill / ...）
//
// 函数一览：
//     paintEvent()      把整张表画出来
//     drawGem()         画一颗宝石（被 paintEvent 调用）
//     boardRect()       算出棋盘那块正方形在控件里的位置
//     scan()            找三连（核心判定算法）
//     hasPossibleMove() 判断还有没有能消除的走法
//     newBoard()        铺一局新的
//     clearMarked()     把标记的格子清成 -1
//     dropAndRefill()   往下压实 + 顶部补新宝石
//     resolve()         消除→下落→连锁 的主循环
//     mousePressEvent() 处理点击：选中、交换
//     restart()/undo()  重开一局 / 回退一步
// =============================================================================

#include "gamewidget.h"

#include <QColor>
#include <QMouseEvent>
#include <QPainter>
#include <QRandomGenerator>
#include <QTimer>

#include <algorithm>    // std::min / std::swap / std::abs
#include <cstdlib>      // std::abs（整型版本）
#include <cstring>      // std::memset / std::memcpy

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

// 每次窗口需要重画时，Qt 调这个函数（由 update() 触发）。
// 顺序很关键：先铺底色 → 再画格子凹槽 → 再画宝石 → 最后画提示框（盖在最上层）。
void GameWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);   // 抗锯齿，圆角才不毛刺
    p.fillRect(rect(), kBoardBg);                    // 整个控件先刷一层深色底

    const QRect board = boardRect();
    const int cell = board.width() / N;
    if (cell <= 0)
        return;                                      // 控件太小，没法画，直接放弃这一帧

    // ── 第 1 层：每个格子的凹槽 ──
    // 比格子本身小一圈（+3/-6），形成缝隙，看起来像一格一格的棋盘。
    p.setPen(Qt::NoPen);
    p.setBrush(kSlotBg);
    for (int r = 0; r < N; ++r) {
        for (int c = 0; c < N; ++c) {
            const QRectF slot(board.x() + c * cell + 3, board.y() + r * cell + 3,
                              cell - 6, cell - 6);
            p.drawRoundedRect(slot, 8, 8);
        }
    }

    // ── 第 2 层：宝石 ──
    // 比凹槽再小一点（+5/-10），所以宝石和凹槽之间还有一圈底色，层次更清楚。
    for (int r = 0; r < N; ++r) {
        for (int c = 0; c < N; ++c) {
            const int kind = m_board[r][c];          // 表里这一格的颜色编号
            if (kind < 0)
                continue;                            // -1 = 空格，不画

            QRectF gem(board.x() + c * cell + 5, board.y() + r * cell + 5,
                       cell - 10, cell - 10);

            // 被选中的格子：向外扩 2 像素 + 白色描边，看起来像"拿起来了"
            const bool selected = (r == m_selRow && c == m_selCol);
            if (selected)
                gem.adjust(-2, -2, 2, 2);

            drawGem(p, gem, kind, selected);
        }
    }

    // ── 第 3 层：非法交换的红框 ──
    // m_badR1/C1、m_badR2/C2 由 flashInvalid() 设置，240 毫秒后自动清回 -1。
    // 这里把两个格子分别用数组装起来，循环一次就画完，省得写两遍。
    const int badRows[2] = {m_badR1, m_badR2};
    const int badCols[2] = {m_badC1, m_badC2};
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(0xFF, 0x53, 0x53), 3));
    for (int i = 0; i < 2; ++i) {
        if (badRows[i] < 0 || badCols[i] < 0)
            continue;                                // -1 = 这个位置没有要提示的格子
        const QRectF bad(board.x() + badCols[i] * cell + 2, board.y() + badRows[i] * cell + 2,
                         cell - 4, cell - 4);
        p.drawRoundedRect(bad, 10, 10);
    }
}

// 画一颗宝石。所有宝石形状完全一样（圆角方块），只靠颜色区分。
//   p        : 已经建好的画笔（paintEvent 里创建，避免每颗宝石都新建一个 QPainter）
//   rect     : 这颗宝石要占的矩形
//   kind     : 颜色编号 0~5，用来查 kGemColors
//   selected : 是否处于"选中"状态（选中时加白边）
void GameWidget::drawGem(QPainter &p, const QRectF &rect, int kind, bool selected) const
{
    const QColor color = kGemColors[kind % 6];    // %6 是防御性写法，防止越界

    // 主体：加深的描边 + 纯色填充
    p.setPen(QPen(color.darker(150), 2));
    p.setBrush(color);
    p.drawRoundedRect(rect, 10, 10);

    // 选中态：白色描边画在最外层，和任意宝石颜色都能区分开
    if (selected) {
        p.setBrush(Qt::NoBrush);                 // 只要边，不要再填一遍颜色
        p.setPen(QPen(Qt::white, 3));
        p.drawRoundedRect(rect.adjusted(-1, -1, 1, 1), 10, 10);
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
    int n = 0;
    for (int r = 0; r < N; ++r) {
        for (int c = 0; c < N; ++c) {
            if (marks[r][c]) {
                m_board[r][c] = -1;              // -1 = 空，下一步 dropAndRefill 会补上
                ++n;
            }
        }
    }
    return n;
}

// 重力：每列把宝石往下压实，顶部空出来的位置随机补新宝石。
//
// 用"双指针"实现最省事（write 是写指针，r 是读指针）：
//   例子：一列从上到下是 [空, 2, 空, 5, 空, 3]
//   第 1 段扫完 → [空, 空, 空, 2, 5, 3]，此时 write = 2
//   第 2 段把下标 0、1、2 三格补上新颜色 → [7, 4, 9, 2, 5, 3]
//
// 注意：第 2 段是"自动填充"—— 唯一凭空产生新宝石的地方。
// 这里故意不检查三连，因为补出来的连锁是好事，交给 resolve() 的循环继续处理。
void GameWidget::dropAndRefill()
{
    for (int c = 0; c < N; ++c) {
        // ── 第 1 段：往下压实 ──
        int write = N - 1;                       // 写指针，从最底下开始
        for (int r = N - 1; r >= 0; --r) {       // 读指针从下往上扫
            if (m_board[r][c] >= 0)              // 不是空格就搬下去
                m_board[write--][c] = m_board[r][c];
        }

        // ── 第 2 段：顶部空位补新宝石（自动填充）──
        for (int r = write; r >= 0; --r)         // write 以上全是被搬空的位置
            m_board[r][c] = QRandomGenerator::global()->bounded(kKinds);
    }
}

// 【主流程】交换之后的处理：判定 → 消除 → 下落 → 再判定 …… 直到棋盘稳定。
//
// while 循环就是"连锁"的来源：下落补进来的新宝石如果又凑成三连，
// 循环会再走一圈把它消掉，所以一次交换可能连续消好几次。
void GameWidget::resolve()
{
    int marks[N][N];

    while (findMatches(marks)) {                 // 还有能消的就继续
        const int cleared = clearMarked(marks);  // 清成空格，拿到颗数
        if (cleared <= 0)
            break;                               // 保险：万一标记为 0 颗，别死循环

        m_score += cleared * kScorePerGem;       // 每颗 10 分：消 3 颗 = 30 分
        emit scoreChanged(m_score);              // 通知外壳更新分数标签
        dropAndRefill();                         // 让上面的掉下来、顶部补新的
    }

    // 循环结束后棋盘已经稳定。如果这时一步都走不动（死局），就整盘重排。
    if (!hasPossibleMove()) {
        newBoard();
        emit scoreChanged(m_score);
    }

    update();                                    // 所有数据都改完了，只要重画一次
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

// 「重新开始」按钮调这个：分数清零、清掉各种临时状态、重铺棋盘。
void GameWidget::restart()
{
    m_score = 0;
    m_selRow = m_selCol = -1;
    m_badR1 = m_badC1 = m_badR2 = m_badC2 = -1;
    m_undoStack.clear();                             // 新的一局，回退历史也清空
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
    if (m_undoStack.isEmpty())
        return;                                       // 没有可回退的步骤，静默返回

    const Snapshot s = m_undoStack.takeLast();        // 取出并移除栈顶
    std::memcpy(m_board, s.board, sizeof(m_board));   // 还原棋盘
    m_score = s.score;                                // 还原分数
    m_selRow = m_selCol = -1;
    m_badR1 = m_badC1 = m_badR2 = m_badC2 = -1;

    emit scoreChanged(m_score);                       // 分数标签跟着变回去
    update();
}
