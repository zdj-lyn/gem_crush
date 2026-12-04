#include "matchengine.h"

#include <algorithm>
#include <set>

namespace gc {

std::vector<Pos> MatchEngine::findMatches(const Board& board) const {
    const auto& g = board.grid();
    const int rows = board.rows();
    const int cols = board.cols();
    std::set<Pos> hits;  // 用 set 去重：一个格子同时属于横向和纵向匹配时只保留一次

    // 横向扫描
    for (int r = 0; r < rows; ++r) {
        int c = 0;
        while (c < cols) {
            const int gem = g[r][c];
            int e = c + 1;
            while (e < cols && g[r][e] == gem) ++e;
            if (gem != kEmpty && e - c >= 3)
                for (int k = c; k < e; ++k) hits.insert(Pos(r, k));
            c = e;
        }
    }

    // 纵向扫描
    for (int c = 0; c < cols; ++c) {
        int r = 0;
        while (r < rows) {
            const int gem = g[r][c];
            int e = r + 1;
            while (e < rows && g[e][c] == gem) ++e;
            if (gem != kEmpty && e - r >= 3)
                for (int k = r; k < e; ++k) hits.insert(Pos(k, c));
            r = e;
        }
    }

    return std::vector<Pos>(hits.begin(), hits.end());
}

bool MatchEngine::hasMatch(const Board& board) const {
    return !findMatches(board).empty();
}

int MatchEngine::comboMultiplier(int level) {
    if (level < 1) return 1;
    return std::min(level, 5);
}

int MatchEngine::scoreFor(int cellCount, int level) {
    return cellCount * 10 * comboMultiplier(level);
}

int MatchEngine::resolveCascade(Board& board, int maxLevel, const StepCallback& onStep) const {
    int total = 0;

    for (int level = 1; level <= maxLevel; ++level) {
        const std::vector<Pos> hits = findMatches(board);
        if (hits.empty()) break;

        const int gained = scoreFor(static_cast<int>(hits.size()), level);
        total += gained;

        if (onStep) onStep(CascadeEvent{CascadeEvent::kClear, hits, level, gained, total});

        for (const Pos& p : hits) board.set(p, kEmpty);

        board.collapse();
        if (onStep) onStep(CascadeEvent{CascadeEvent::kFall, std::vector<Pos>(), level, 0, total});

        board.refillEmpty();
        if (onStep) onStep(CascadeEvent{CascadeEvent::kRefill, std::vector<Pos>(), level, 0, total});
    }

    if (onStep) onStep(CascadeEvent{CascadeEvent::kFinished, std::vector<Pos>(), 0, 0, total});
    return total;
}

}  // namespace gc
