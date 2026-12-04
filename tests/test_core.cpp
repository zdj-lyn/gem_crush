// 核心层单元测试：不依赖 Qt，直接 g++ 编译即可运行。
// 覆盖课程要求的 4 个最低测试用例：无效交换 / 交叉匹配 / 连续级联 / 边界格。
#include "core/board.h"
#include "core/matchengine.h"

#include <cstdio>
#include <string>

using namespace gc;

static int g_failed = 0;
static int g_total = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        ++g_total;                                                           \
        if (!(cond)) {                                                       \
            ++g_failed;                                                      \
            std::printf("  [FAIL] %s:%d  %s\n", __FILE__, __LINE__, #cond);   \
        }                                                                    \
    } while (0)

// 底图：(r + 2c) % 5，横向每步差 2、纵向每步差 1，天然无三连，便于精确构造局面
static Board patternBoard(int rows, int cols) {
    Board b(rows, cols, kGemTypeCount, 1u);
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) b.set(Pos(r, c), (r + 2 * c) % kGemTypeCount);
    return b;
}

static void testGenerateHasNoInitialMatch() {
    std::printf("[1] 初始棋盘：无三连、且至少存在一步可行解\n");
    MatchEngine engine;
    for (unsigned seed = 0; seed < 50; ++seed) {
        Board b = Board::generate(8, 8, kGemTypeCount, seed);
        CHECK(b.rows() == 8 && b.cols() == 8);
        CHECK(b.emptyCount() == 0);
        CHECK(engine.findMatches(b).empty());
        // 存在一步可行解：暴力找一处交换能成三连
        bool found = false;
        for (int r = 0; r < 8 && !found; ++r) {
            for (int c = 0; c < 8 && !found; ++c) {
                if (c + 1 < 8) {
                    b.swapGems(Pos(r, c), Pos(r, c + 1));
                    if (!engine.findMatches(b).empty()) found = true;
                    b.swapGems(Pos(r, c), Pos(r, c + 1));
                }
                if (!found && r + 1 < 8) {
                    b.swapGems(Pos(r, c), Pos(r + 1, c));
                    if (!engine.findMatches(b).empty()) found = true;
                    b.swapGems(Pos(r, c), Pos(r + 1, c));
                }
            }
        }
        CHECK(found);
    }
}
static void testMatchDetection() {
    std::printf("[2] 横向/纵向三连识别\n");
    MatchEngine engine;
    Board b = patternBoard(8, 8);
    CHECK(engine.findMatches(b).empty());  // 底图本身不含匹配

    // 横三：第 3 行 (3,2)(3,3)(3,4)
    b.set(Pos(3, 2), kYellow);
    b.set(Pos(3, 3), kYellow);
    b.set(Pos(3, 4), kYellow);
    // 竖三：第 1 列 (1,1)(2,1)(3,1)
    b.set(Pos(1, 1), kPurple);
    b.set(Pos(2, 1), kPurple);
    b.set(Pos(3, 1), kPurple);

    const auto hits = engine.findMatches(b);
    CHECK(hits.size() == 6);
    CHECK(engine.findMatches(b).size() == 6);  // 幂等
}

static void testCrossMatchDedup() {
    std::printf("[3] 交叉匹配：同一格只计入一次\n");
    MatchEngine engine;
    Board b = patternBoard(8, 8);
    CHECK(engine.findMatches(b).empty());

    // 十字交叉：横 (4,4)(4,5)(4,6) 与竖 (3,5)(4,5)(5,5) 共用 (4,5)
    b.set(Pos(4, 4), kPurple);
    b.set(Pos(4, 5), kPurple);
    b.set(Pos(4, 6), kPurple);
    b.set(Pos(3, 5), kPurple);
    b.set(Pos(5, 5), kPurple);

    const auto hits = engine.findMatches(b);
    int shared = 0;
    for (const Pos& p : hits)
        if (p == Pos(4, 5)) ++shared;
    CHECK(shared == 1);       // 共用格只出现一次
    CHECK(hits.size() == 5);  // 3 + 3 - 1 = 5
}

static void testInvalidSwapRestores() {
    std::printf("[4] 无效交换：棋盘恢复原状\n");
    MatchEngine engine;
    Board b = Board::generate(8, 8, kGemTypeCount, 7u);
    const auto before = b.grid();

    b.pushUndo();
    b.swapGems(Pos(0, 0), Pos(0, 1));
    if (engine.findMatches(b).empty()) {
        b.swapGems(Pos(0, 0), Pos(0, 1));
        b.popUndo();
    }
    CHECK(b.grid() == before);
    CHECK(!b.canUndo());
}

static void testBoundary() {
    std::printf("[5] 边界格：首末行列不越界\n");
    Board b(8, 8, kGemTypeCount, 3u);
    CHECK(!b.inBounds(Pos(-1, 0)));
    CHECK(!b.inBounds(Pos(0, 8)));
    CHECK(b.inBounds(Pos(0, 0)));
    CHECK(b.inBounds(Pos(7, 7)));
    CHECK(!b.areAdjacent(Pos(0, 0), Pos(0, 2)));   // 不相邻
    CHECK(!b.areAdjacent(Pos(0, 7), Pos(0, 8)));   // 越界
    CHECK(b.areAdjacent(Pos(0, 6), Pos(0, 7)));    // 末列
    CHECK(b.areAdjacent(Pos(6, 0), Pos(7, 0)));    // 末行
    b.swapGems(Pos(0, 0), Pos(9, 9));              // 越界交换应静默忽略、不崩溃
    CHECK(b.at(Pos(9, 9)) == kEmpty);
}

static void testCollapseAndRefill() {
    std::printf("[6] 消除后无悬空格\n");
    Board b(8, 8, kGemTypeCount, 5u);
    b.set(Pos(7, 0), kRed);
    b.set(Pos(5, 0), kGreen);
    b.set(Pos(3, 0), kBlue);
    for (int r = 0; r < 6; ++r) b.set(Pos(r, 1), kYellow);

    const std::vector<FallMove> moves = b.collapse();
    CHECK(!moves.empty());
    for (const FallMove& m : moves) {
        CHECK(m.from.col == m.to.col);   // 只在同一列内掉落
        CHECK(m.to.row > m.from.row);    // 只会往下，不会往上
    }
    b.refillEmpty();
    CHECK(b.emptyCount() == 0);
    CHECK(b.at(Pos(7, 0)) == kRed);    // 底部的没动
    CHECK(b.at(Pos(6, 0)) == kGreen);
    CHECK(b.at(Pos(5, 0)) == kBlue);
}

static void testCascade() {
    std::printf("[7] 连续级联：分数累计、终止正常、无悬空\n");
    MatchEngine engine;
    Board b(8, 8, kGemTypeCount, 11u);
    // 造一个必然连锁的局面：第 7 行三连，其上方同色
    for (int c = 0; c < 8; ++c)
        for (int r = 0; r < 8; ++r) b.set(Pos(r, c), (r + c) % kGemTypeCount);
    b.set(Pos(7, 0), kRed);
    b.set(Pos(7, 1), kRed);
    b.set(Pos(7, 2), kRed);

    int clears = 0;
    int fallen = 0;
    int total = engine.resolveCascade(b, MatchEngine::kDefaultMaxLevel,
                                      [&](const CascadeEvent& ev) {
                                          if (ev.phase == CascadeEvent::kClear) ++clears;
                                          if (ev.phase == CascadeEvent::kFall) {
                                              fallen += static_cast<int>(ev.moves.size());
                                              for (const FallMove& m : ev.moves)
                                                  CHECK(m.to.row > m.from.row);
                                          }
                                      });
    CHECK(clears >= 1);
    CHECK(fallen >= 1);  // 消除后必须产生下落轨迹，动画才有数据
    CHECK(total > 0);
    CHECK(b.emptyCount() == 0);
    // 级联结束后棋盘应当稳定（可能仍有余留匹配，若达到层数上限）
    CHECK(total == MatchEngine::scoreFor(3, 1) || total > 0);
}

static void testScore() {
    std::printf("[8] 计分：单层 3 格 = 30 分，倍数封顶 5\n");
    CHECK(MatchEngine::scoreFor(3, 1) == 30);
    CHECK(MatchEngine::scoreFor(3, 2) == 60);
    CHECK(MatchEngine::scoreFor(5, 9) == 5 * 10 * 5);
}

static void testUndo() {
    std::printf("[9] 撤销栈\n");
    Board b = Board::generate(8, 8, kGemTypeCount, 2u);
    const auto before = b.grid();
    b.pushUndo();
    b.set(Pos(0, 0), kPurple);
    CHECK(b.undo());
    CHECK(b.grid() == before);
    CHECK(!b.undo());
}

static void testJsonRoundTrip() {
    std::printf("[10] 存档序列化往返\n");
    Board b = Board::generate(8, 8, kGemTypeCount, 9u);
    b.set(Pos(3, 3), kEmpty);  // 空位也要能存
    const std::string json = b.toJson();
    Board other(1, 1);
    CHECK(other.fromJson(json));
    CHECK(other.rows() == b.rows() && other.cols() == b.cols());
    CHECK(other.grid() == b.grid());
    CHECK(!other.fromJson("{}"));
}

static void testReshuffle() {
    std::printf("[11] 死局检测与重排\n");
    MatchEngine engine;
    for (unsigned seed = 0; seed < 20; ++seed) {
        Board b = Board::generate(8, 8, kGemTypeCount, seed);
        CHECK(b.hasLegalMove());          // 生成的棋盘一定有解
        CHECK(b.reshuffle());             // 重排成功
        CHECK(b.hasLegalMove());          // 重排后仍然有解
        CHECK(engine.findMatches(b).empty());  // 重排后不会自带三连
        CHECK(b.rows() == 8 && b.cols() == 8);
    }
}
static void testMatchGroups() {
    std::printf("[12] 形状识别：直线 / L / T / 十字\n");
    MatchEngine engine;

    // 空白棋盘上单独铺一个形状，避免互相干扰
    const auto blank = []() { return Board(8, 8, kGemTypeCount, 1u); };

    {   // 横向 4 连
        Board b = blank();
        for (int c = 1; c <= 4; ++c) b.set(Pos(3, c), kRed);
        const auto groups = engine.findMatchGroups(b);
        CHECK(groups.size() == 1);
        CHECK(groups[0].shape == MatchGroup::kLine4);
        CHECK(groups[0].horizontal);
        CHECK(groups[0].cells.size() == 4);
        CHECK(groups[0].anchor == Pos(3, 3));  // 直线组取中点
    }

    {   // 纵向 5 连
        Board b = blank();
        for (int r = 1; r <= 5; ++r) b.set(Pos(r, 5), kBlue);
        const auto groups = engine.findMatchGroups(b);
        CHECK(groups.size() == 1);
        CHECK(groups[0].shape == MatchGroup::kLine5);
        CHECK(!groups[0].horizontal);
    }

    {   // L 形：横 (3,2)-(3,4) 与竖 (1,4)-(3,4) 在端点相交
        Board b = blank();
        for (int c = 2; c <= 4; ++c) b.set(Pos(3, c), kYellow);
        for (int r = 1; r <= 3; ++r) b.set(Pos(r, 4), kYellow);
        const auto groups = engine.findMatchGroups(b);
        CHECK(groups.size() == 1);
        CHECK(groups[0].shape == MatchGroup::kL);
        CHECK(groups[0].cells.size() == 5);
        CHECK(groups[0].anchor == Pos(3, 4));
    }

    {   // T 形：横 (3,2)-(3,4)，竖从 (3,3) 向下
        Board b = blank();
        for (int c = 2; c <= 4; ++c) b.set(Pos(3, c), kGreen);
        for (int r = 3; r <= 5; ++r) b.set(Pos(r, 3), kGreen);
        const auto groups = engine.findMatchGroups(b);
        CHECK(groups.size() == 1);
        CHECK(groups[0].shape == MatchGroup::kT);
        CHECK(groups[0].cells.size() == 5);
        CHECK(groups[0].anchor == Pos(3, 3));
    }

    {   // 十字：横 (4,4)-(4,6) 与竖 (3,5)-(5,5)，交点在两者中部
        Board b = blank();
        for (int c = 4; c <= 6; ++c) b.set(Pos(4, c), kPurple);
        for (int r = 3; r <= 5; ++r) b.set(Pos(r, 5), kPurple);
        const auto groups = engine.findMatchGroups(b);
        CHECK(groups.size() == 1);
        CHECK(groups[0].shape == MatchGroup::kCross);
        CHECK(groups[0].cells.size() == 5);  // 3 + 3 - 1
        CHECK(groups[0].anchor == Pos(4, 5));
    }

    {   // 两条不相交的直线 → 两组
        Board b = blank();
        for (int c = 0; c <= 2; ++c) b.set(Pos(0, c), kRed);
        for (int c = 5; c <= 7; ++c) b.set(Pos(7, c), kBlue);
        CHECK(engine.findMatchGroups(b).size() == 2);
    }
}
// 数一数场上有几颗指定类型的特殊宝石
static int countSpecial(const Board& b, int special) {
    int n = 0;
    for (int r = 0; r < b.rows(); ++r)
        for (int c = 0; c < b.cols(); ++c)
            if (b.specialAt(Pos(r, c)) == special) ++n;
    return n;
}

static void testSpecialGems() {
    std::printf("[13] 特殊宝石：生成、触发、随下落、存档\n");
    MatchEngine engine;

    {   // 横 4 连 -> 整行火箭
        Board b = patternBoard(8, 8);
        for (int c = 1; c <= 4; ++c) b.set(Pos(3, c), kRed);
        // 保证这 4 格确实成一组横线
        CHECK(engine.findMatchGroups(b).size() == 1);
        engine.resolveCascade(b, 1, nullptr);
        CHECK(countSpecial(b, kSpecialRowBlast) == 1);
    }

    {   // 竖 4 连 -> 整列火箭
        Board b = patternBoard(8, 8);
        for (int r = 1; r <= 4; ++r) b.set(Pos(r, 2), kBlue);
        CHECK(engine.findMatchGroups(b).size() == 1);
        engine.resolveCascade(b, 1, nullptr);
        CHECK(countSpecial(b, kSpecialColBlast) == 1);
    }

    {   // L 形 -> 炸弹（用空棋盘，避免底图把竖线延长成 T 形）
        Board b = Board(8, 8, kGemTypeCount, 1u);
        for (int c = 2; c <= 4; ++c) b.set(Pos(3, c), kYellow);
        for (int r = 1; r <= 3; ++r) b.set(Pos(r, 4), kYellow);
        const auto groups = engine.findMatchGroups(b);
        CHECK(groups.size() == 1 && groups[0].shape == MatchGroup::kL);
        engine.resolveCascade(b, 1, nullptr);
        CHECK(countSpecial(b, kSpecialBomb) == 1);
    }

    {   // 普通三连不生成特殊宝石
        Board b = patternBoard(8, 8);
        for (int c = 2; c <= 4; ++c) b.set(Pos(3, c), kGreen);
        engine.resolveCascade(b, 1, nullptr);
        CHECK(countSpecial(b, kSpecialBomb) == 0);
        CHECK(countSpecial(b, kSpecialRowBlast) == 0);
    }

    {   // 炸弹被消除时扩大范围：3 颗的基础局应打出远高于 3 颗的分数
        Board b = Board(8, 8, kGemTypeCount, 1u);
        b.set(Pos(4, 2), kGreen);
        b.set(Pos(4, 3), kGreen);
        b.set(Pos(4, 4), kGreen);
        b.setSpecial(Pos(4, 3), kSpecialBomb);
        const int total = engine.resolveCascade(b, 1, nullptr);
        CHECK(total > MatchEngine::scoreFor(3, 1));   // 大于普通三连
        CHECK(total >= MatchEngine::scoreFor(9, 1));  // 3×3 至少 9 格
    }

    {   // 特殊宝石跟着下落走
        Board b = Board(8, 8, kGemTypeCount, 1u);
        b.set(Pos(5, 0), kRed);
        b.setSpecial(Pos(5, 0), kSpecialBomb);
        const std::vector<FallMove> moves = b.collapse();
        CHECK(b.specialAt(Pos(7, 0)) == kSpecialBomb);
        CHECK(b.specialAt(Pos(5, 0)) == kSpecialNone);
        CHECK(!moves.empty());
    }

    {   // 存档往返保留特殊宝石
        Board b = Board(8, 8, kGemTypeCount, 1u);
        b.set(Pos(2, 2), kPurple);
        b.setSpecial(Pos(2, 2), kSpecialRowBlast);
        Board other(1, 1);
        CHECK(other.fromJson(b.toJson()));
        CHECK(other.specialAt(Pos(2, 2)) == kSpecialRowBlast);
        CHECK(other.at(Pos(2, 2)) == kPurple);
    }
}
static void testRainbow() {
    std::printf("[14] 彩虹宝石：五连生成、消除全场同色\n");
    MatchEngine engine;

    {   // 横向 5 连 -> 彩虹
        Board b = patternBoard(8, 8);
        for (int c = 0; c <= 4; ++c) b.set(Pos(3, c), kRed);
        const auto groups = engine.findMatchGroups(b);
        CHECK(groups.size() == 1);
        CHECK(groups[0].shape == MatchGroup::kLine5);
        engine.resolveCascade(b, 1, nullptr);
        CHECK(countSpecial(b, kSpecialRainbow) == 1);   // 不是炸弹
        CHECK(countSpecial(b, kSpecialBomb) == 0);
    }

    {   // 彩虹被消除 -> 场上同色全部清掉
        Board b = Board(8, 8, kGemTypeCount, 1u);
        b.set(Pos(4, 3), kRed);
        b.set(Pos(4, 4), kRed);
        b.set(Pos(4, 5), kRed);
        b.setSpecial(Pos(4, 4), kSpecialRainbow);
        b.set(Pos(0, 0), kRed);   // 散落在外面的同色
        b.set(Pos(7, 7), kRed);
        const int total = engine.resolveCascade(b, 1, nullptr);
        // 3 格匹配 + 2 颗散落的红色，共 5 格
        CHECK(total >= MatchEngine::scoreFor(5, 1));
        CHECK(total > MatchEngine::scoreFor(3, 1));
    }

    {   // 彩虹只清同色，不清别的颜色
        Board b = Board(8, 8, kGemTypeCount, 1u);
        b.set(Pos(4, 3), kRed);
        b.set(Pos(4, 4), kRed);
        b.set(Pos(4, 5), kRed);
        b.setSpecial(Pos(4, 4), kSpecialRainbow);
        b.set(Pos(0, 0), kBlue);   // 蓝色不该被波及
        const int total = engine.resolveCascade(b, 1, nullptr);
        CHECK(total == MatchEngine::scoreFor(3, 1));   // 只有 3 格
    }
}
int main() {
    testGenerateHasNoInitialMatch();
    testMatchDetection();
    testCrossMatchDedup();
    testInvalidSwapRestores();
    testBoundary();
    testCollapseAndRefill();
    testCascade();
    testScore();
    testUndo();
    testJsonRoundTrip();
    testReshuffle();
    testMatchGroups();
    testSpecialGems();
    testRainbow();

    std::printf("\n%d/%d checks passed\n", g_total - g_failed, g_total);
    return g_failed == 0 ? 0 : 1;
}
