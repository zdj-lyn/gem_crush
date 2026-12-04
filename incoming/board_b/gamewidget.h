#ifndef GAMEWIDGET_H
#define GAMEWIDGET_H

#include <QList>
#include <QRectF>
#include <QWidget>

QT_BEGIN_NAMESPACE
class QMouseEvent;
class QPaintEvent;
class QPainter;
QT_END_NAMESPACE

// 棋盘控件：自己画 6x6 的宝石格子，自己处理鼠标点击。
// 它只管棋盘，不管外面的按钮和分数标签。
class GameWidget : public QWidget
{
    Q_OBJECT

public:
    // 棋盘边长（6 = 6x6）。想改成 8x8 只改这一个数字
    static constexpr int N = 6;

    // 用几种宝石颜色：5 种在 6x6 上手感最好；改 4 更简单，改 6 更难
    static constexpr int kKinds = 5;

    // 每颗宝石消掉给多少分
    static constexpr int kScorePerGem = 10;

    explicit GameWidget(QWidget *parent = nullptr);

    QSize sizeHint() const override;

public slots:
    void restart();                 // 重新开一局（分数清零）
    void undo();                    // 回退一步，撤销上一次交换

signals:
    void scoreChanged(int score);    // 分数变化时通知外壳

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    // 扫描一张棋盘表，把三连以上的格子标进 marks，返回是否找到
    static bool scan(const int board[N][N], int marks[N][N]);

    bool findMatches(int marks[N][N]) const;
    bool hasPossibleMove() const;      // 还有没有能消的一步棋
    void newBoard();                   // 铺满棋盘（保证开局无三连、且有解）
    int  clearMarked(const int marks[N][N]);   // 消除被标记的格子，返回个数
    void dropAndRefill();              // 下落 + 顶部补充新宝石
    void resolve();                    // 消除 → 下落 → 连环消
    void flashInvalid(int r1, int c1, int r2, int c2);   // 非法交换的红框提示
    void drawGem(QPainter &p, const QRectF &rect, int kind, bool selected) const;
    QRect boardRect() const;           // 棋盘在控件里占的正方形区域（居中）

    void pushSnapshot();               // 把当前局面存进回退栈

    bool isInside(int row, int col) const
    {
        return row >= 0 && row < N && col >= 0 && col < N;
    }

    int m_board[N][N];                 // -1 表示空格子
    int m_selRow = -1;                 // 当前选中的格子，-1 表示没选
    int m_selCol = -1;
    int m_badR1 = -1, m_badC1 = -1;    // 非法交换的两个格子（画红框用）
    int m_badR2 = -1, m_badC2 = -1;
    int m_score = 0;

    // 回退用：每走一步合法棋之前，把整个棋盘和分数存一份
    struct Snapshot {
        int board[N][N];
        int score;
    };
    QList<Snapshot> m_undoStack;
};

#endif // GAMEWIDGET_H
