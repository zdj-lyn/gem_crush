// MatchEngine：匹配识别 + 形状分组 + 队列驱动的级联消解 + 计分。
#pragma once

#include "board.h"

#include <functional>
#include <set>
#include <vector>

namespace gc {

// 一个匹配组：由若干条相交的同色线段合并而成
struct MatchGroup {
    enum Shape { kLine3, kLine4, kLine5, kL, kT, kCross };

    Shape shape = kLine3;
    bool horizontal = true;   // 直线组的走向（非直线组忽略）
    std::vector<Pos> cells;   // 该组覆盖的全部格子，已去重
    Pos anchor;               // 特殊宝石生成位置：交叉点（直线组取中点）
};

struct CascadeEvent {
    enum Phase { kClear, kFall, kRefill, kFinished };
    Phase phase = kFinished;
    std::vector<Pos> cells;      // kClear 时有效：被消除的格子
    std::vector<FallMove> moves; // kFall 时有效：每颗宝石的下落轨迹，供动画使用
    int level = 0;               // 第几层级联，从 1 开始
    int gained = 0;              // 本轮得分（kClear 时有效）
    int total = 0;               // 累计得分（kFinished 时有效）
};

using StepCallback = std::function<void(const CascadeEvent&)>;

class MatchEngine {
public:
    // 形状 -> 特殊宝石类型（不在 match-3 里生成特殊宝石的返回 kSpecialNone）
    static int specialForShape(const MatchGroup& group);

    // 把待消除集合中被消除的特殊宝石的影响范围展开（支持连锁触发）
    std::set<Pos> expandSpecials(const Board& board, std::set<Pos> cells) const;

    // 按形状分组的匹配结果：L 形 / T 形 / 十字形各成一组
    std::vector<MatchGroup> findMatchGroups(const Board& board) const;

    // 全部匹配格，已按坐标去重（交叉匹配只出现一次）
    std::vector<Pos> findMatches(const Board& board) const;
    bool hasMatch(const Board& board) const;

    // 单格基础分 * 连击倍数（层级越高倍数越大，封顶 5）
    static int comboMultiplier(int level);
    static int scoreFor(int cellCount, int level);

    // 队列驱动的级联：消除 -> 掉落 -> 补充 -> 再扫描，直到无匹配或达到 maxLevel
    int resolveCascade(Board& board, int maxLevel, const StepCallback& onStep) const;

    static const int kDefaultMaxLevel = 5;
};

}  // namespace gc
