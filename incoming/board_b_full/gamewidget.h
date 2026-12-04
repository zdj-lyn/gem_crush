#ifndef GAMEWIDGET_H
#define GAMEWIDGET_H

#include <QList>
#include <QRectF>
#include <QWidget>

QT_BEGIN_NAMESPACE
class QMouseEvent;
class QPaintEvent;
class QPainter;
class QTimer;
QT_END_NAMESPACE

// 棋盘控件：自己画 6x6 的宝石格子，自己处理鼠标点击，动画也自己驱动。
class GameWidget : public QWidget
{
    Q_OBJECT

public:
    // 棋盘边长（6 = 6x6）。想改成 8x8 只改这一个数字
    static constexpr int N = 6;

    // 用几种宝石颜色：5 种在 6x6 上手感最好
    static constexpr int kKinds = 5;

    // 每颗宝石消掉给多少分
    static constexpr int kScorePerGem = 10;

    // 动画钩子 cascadeStep() 里的"阶段"编号
    enum Step : int {
        StepClear  = 0,
        StepFall   = 1,
        StepRefill = 2
    };

    // 匹配形状（决定额外消哪些格子）
    enum Shape : int {
        ShapeLine3 = 0,   // 普通三连：只消这 3 个
        ShapeLine4,       // 直线四连：整行 / 整列全消
        ShapeLine5,       // 直线五连：全场同色全消
        ShapeL,           // L 形：交叉点炸 3x3
        ShapeT,           // T 形：交叉点炸 3x3
        ShapeCross        // 十字：交叉点炸 3x3
    };

    explicit GameWidget(QWidget *parent = nullptr);

    QSize sizeHint() const override;

public slots:
    void restart();
    void undo();

signals:
    void scoreChanged(int score);

    // 【动画/进度钩子】每层连锁的每一小步都会发一次
    void cascadeStep(int level, int step, int count);

    // 棋盘死局、已自动重排
    void boardReshuffled();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    // ---- 动画节奏（单位：毫秒）----
    static constexpr int kTickMs    = 16;
    static constexpr int kFlashMs   = 150;
    static constexpr int kFallMs    = 240;
    static constexpr int kDropInMs  = 220;
    static constexpr int kStaggerMs = 45;

    enum AnimState : int { AnimIdle = 0, AnimFlash, AnimFall, AnimDropIn };

    // 一条长度 >= 3 的同色线段
    struct Run {
        bool horizontal;
        int line;      // 横线记行号，竖线记列号
        int start;     // 起始列（横）或起始行（竖）
        int len;
    };

    // 一个匹配组：若干条相交线段合并成的一坨
    struct MatchGroup {
        int shape = ShapeLine3;
        bool horizontal = true;
        int anchorRow = 0, anchorCol = 0;   // 交叉点（直线组为线段中点）
        int cellCount = 0;
        int cells[N * N] = {};              // 压平后的格子下标 r * N + c
    };

    // ---- 棋盘判定 ----
    static bool scan(const int board[N][N], int marks[N][N]);
    bool findMatches(int marks[N][N]) const;
    bool hasPossibleMove() const;
    void newBoard();
    int  clearMarked(const int marks[N][N]);
    int  dropGems();
    int  refillTop();

    // ---- 形状识别与效果 ----
    static int  collectRuns(const int board[N][N], Run runs[], int maxRuns);
    int  analyzeGroups(MatchGroup groups[], int maxGroups) const;
    void expandByShape(const MatchGroup &group, int marks[N][N]) const;
    bool prepareLayer(int marks[N][N]) const;   // 找匹配 + 按形状扩展 marks

    // ---- 动画状态机 ----
    void resolve();
    void beginFlash(const int marks[N][N]);
    void beginFall();
    void beginDropIn();
    void finishCascade();
    void tickAnimation();
    double animOffsetRows(int row, int col) const;
    double flashProgress() const;
    bool isAnimating() const { return m_animState != AnimIdle; }

    // ---- 其它 ----
    void flashInvalid(int r1, int c1, int r2, int c2);
    void drawGem(QPainter &p, const QRectF &rect, int kind, bool selected) const;
    QRect boardRect() const;
    void pushSnapshot();

    bool isInside(int row, int col) const
    {
        return row >= 0 && row < N && col >= 0 && col < N;
    }

    int m_board[N][N];                 // -1 表示空格子
    int m_selRow = -1;
    int m_selCol = -1;
    int m_badR1 = -1, m_badC1 = -1;
    int m_badR2 = -1, m_badC2 = -1;
    int m_score = 0;

    // ---- 动画数据 ----
    QTimer *m_animTimer = nullptr;
    AnimState m_animState = AnimIdle;
    int m_animElapsed = 0;
    int m_level = 0;
    int m_flash[N][N];
    int m_fromRow[N][N];
    int m_delay[N][N];

    struct Snapshot {
        int board[N][N];
        int score;
    };
    QList<Snapshot> m_undoStack;
};

#endif // GAMEWIDGET_H
