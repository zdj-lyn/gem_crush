// MatchEngine：匹配识别 + 队列驱动的级联消解 + 计分。
#pragma once

#include "board.h"

#include <functional>
#include <vector>

namespace gc {

struct CascadeEvent {
    enum Phase { kClear, kFall, kRefill, kFinished };
    Phase phase;
    std::vector<Pos> cells;  // kClear 时有效
    int level;               // 第几层级联，从 1 开始
    int gained;              // 本轮得分（kClear 时有效）
    int total;               // 累计得分（kFinished 时有效）
};

using StepCallback = std::function<void(const CascadeEvent&)>;

class MatchEngine {
public:
    // 返回全部匹配格，已按坐标去重（交叉匹配只出现一次）
    std::vector<Pos> findMatches(const Board& board) const;
    bool hasMatch(const Board& board) const;

    // 单格基础分 * 连击倍数（层级越高倍数越大，封顶 5）
    static int comboMultiplier(int level);
    static int scoreFor(int cellCount, int level);

    // 队列驱动的级联：消除 -> 掉落 -> 补充 -> 再扫描，直到无匹配或达到 maxLevel
    // 返回本次级联总得分
    int resolveCascade(Board& board, int maxLevel, const StepCallback& onStep) const;

    static const int kDefaultMaxLevel = 5;
};

}  // namespace gc
