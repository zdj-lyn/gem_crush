#ifndef GAMEWIDGET_H
#define GAMEWIDGET_H

#include <QElapsedTimer>
#include <QList>
#include <QRectF>
#include <QString>
#include <QStringList>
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

    // 目标分：达到就算通关（只在"目标分模式"下生效）。想改就改这一个数字
    static constexpr int kTargetScore = 300;

    // 游戏模式
    enum Mode : int {
        ModeTarget  = 0,   // 目标分模式：达到 kTargetScore 就结束
        ModeEndless = 1    // 无尽模式：没有目标分，可以一直玩
    };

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
        ShapeL,           // L 形：交叉点为中心炸 3x3
        ShapeT,           // T 形：交叉点为中心炸 3x3
        ShapeCross        // 十字：交叉点为中心炸 3x3
    };

    explicit GameWidget(QWidget *parent = nullptr);

    QSize sizeHint() const override;

    // ---- 两张同步的线性表（下标 i 对应同一步操作）----
    // ① 操作序列，格式 "[行,列]->[行,列]"
    const QStringList &moveLog() const { return m_moveLog; }
    // ② 每一步操作结束后的累计得分
    const QList<int> &scoreLog() const { return m_scoreLog; }

    // ---- 模式与目标分 ----
    void setMode(Mode mode);                  // 切换模式（会重开一局）
    Mode mode() const { return m_mode; }
    int  targetScore() const { return kTargetScore; }
    bool isFinished() const { return m_finished; }   // 目标分模式下的"已通关"

public slots:
    void restart();
    void undo();

signals:
    void scoreChanged(int score);

    // 【动画/进度钩子】每层连锁的每一小步都会发一次
    void cascadeStep(int level, int step, int count);

    // 棋盘死局、已自动重排
    void boardReshuffled();

    // 一步操作结算完毕（两张线性表各追加了一条）
    void moveLogged(const QString &move, int scoreAfter);

    // 目标分模式下达到目标分（游戏结束）
    void targetReached(int target);

    // 模式变了（外壳据此启用/禁用「记录」「历史记录」等按钮）
    void modeChanged(int mode);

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

    // 特殊宝石触发的视觉提示（高亮范围 + 名称横幅，短暂显示后淡出）
    struct SpecialHint {
        int shape = ShapeLine3;
        bool horizontal = true;
        int row = 0;
        int col = 0;
    };

    // ---- 棋盘判定 ----
    static bool scan(const int board[N][N], int marks[N][N]);
    bool findMatches(int marks[N][N]) const;
    bool hasPossibleMove() const;
    void newBoard();
    int  clearMarked(const int marks[N][N]);   // 待消除坐标先入队，再逐个出队清除
    int  dropGems();
    int  refillTop();

    // ---- 形状识别与效果（图 + BFS）----
    static int  collectRuns(const int board[N][N], Run runs[], int maxRuns);
    int  analyzeGroups(MatchGroup groups[], int maxGroups) const;
    void expandByShape(const MatchGroup &group, int marks[N][N]) const;
    bool prepareLayer(int marks[N][N]);

    // ---- 动画状态机 ----
    void resolve();
    void beginFlash(const int marks[N][N]);
    void beginFall();
    void beginDropIn();
    void finishCascade();
    void tickAnimation();
    void checkTarget();                // 目标分模式下检查是否达标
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

    Mode m_mode = ModeTarget;          // 当前模式
    bool m_finished = false;           // 目标分模式下是否已达成目标（达成后不再接受操作）

    // 本次操作的两个格子（交换成功后先记下，等连锁全部结算完再写进日志）
    int m_pendingR1 = -1, m_pendingC1 = -1;
    int m_pendingR2 = -1, m_pendingC2 = -1;

    // ---- 动画数据 ----
    QTimer *m_animTimer = nullptr;
    AnimState m_animState = AnimIdle;
    int m_animElapsed = 0;
    int m_level = 0;
    int m_flash[N][N];
    int m_fromRow[N][N];
    int m_delay[N][N];

    // 特殊宝石提示：触发时记录形状与落点，绘制时高亮并显示名称
    QList<SpecialHint> m_hints;
    QElapsedTimer m_hintClock;

    // ---- 两张同步的线性表 ----
    QStringList m_moveLog;             // ① 操作序列："[2,3]->[2,4]"
    QList<int>  m_scoreLog;            // ② 该步之后的累计得分

    // 回退用：每走一步合法棋之前，把整盘棋和分数存一份（LIFO 快照栈）
    struct Snapshot {
        int board[N][N];
        int score;
    };
    QList<Snapshot> m_undoStack;
};

#endif // GAMEWIDGET_H
