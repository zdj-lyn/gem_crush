#include "matchengine.h"

#include <algorithm>
#include <map>
#include <set>

namespace gc {

namespace {

// 一条同色线段：横线记 row，竖线记 col
struct Run {
    bool horizontal;
    int line;   // horizontal 时为行号，否则为列号
    int start;  // 起始列（横）或起始行（竖）
    int len;
};

Pos runCell(const Run& run, int k) {
    return run.horizontal ? Pos(run.line, run.start + k) : Pos(run.start + k, run.line);
}

// 扫描出所有长度 >= 3 的同色线段
std::vector<Run> collectRuns(const Board& board) {
    std::vector<Run> runs;
    const auto& g = board.grid();
    const int rows = board.rows();
    const int cols = board.cols();

    for (int r = 0; r < rows; ++r) {
        int c = 0;
        while (c < cols) {
            const int gem = g[r][c];
            int e = c + 1;
            while (e < cols && g[r][e] == gem) ++e;
            if (gem != kEmpty && e - c >= 3) runs.push_back(Run{true, r, c, e - c});
            c = e;
        }
    }

    for (int c = 0; c < cols; ++c) {
        int r = 0;
        while (r < rows) {
            const int gem = g[r][c];
            int e = r + 1;
            while (e < rows && g[e][c] == gem) ++e;
            if (gem != kEmpty && e - r >= 3) runs.push_back(Run{false, c, r, e - r});
            r = e;
        }
    }
    return runs;
}

// 并查集：把相交的线段合并成同一个匹配组（对应课件“图与搜索”的连通块）
class Dsu {
public:
    explicit Dsu(int n) : parent_(n), rank_(n, 0) {
        for (int i = 0; i < n; ++i) parent_[i] = i;
    }
    int find(int x) {
        while (parent_[x] != x) {
            parent_[x] = parent_[parent_[x]];  // 路径压缩
            x = parent_[x];
        }
        return x;
    }
    void merge(int a, int b) {
        a = find(a);
        b = find(b);
        if (a == b) return;
        if (rank_[a] < rank_[b]) std::swap(a, b);
        parent_[b] = a;
        if (rank_[a] == rank_[b]) ++rank_[a];
    }

private:
    std::vector<int> parent_;
    std::vector<int> rank_;
};

}  // namespace

std::vector<MatchGroup> MatchEngine::findMatchGroups(const Board& board) const {
    std::vector<MatchGroup> groups;
    const std::vector<Run> runs = collectRuns(board);
    if (runs.empty()) return groups;

    const int cols = board.cols();
    const int cellCount = board.rows() * cols;
    Dsu dsu(cellCount);
    auto indexOf = [cols](const Pos& p) { return p.row * cols + p.col; };

    // 同一线段内部的格子并到一起
    for (const Run& run : runs) {
        const int root = indexOf(runCell(run, 0));
        for (int k = 1; k < run.len; ++k) dsu.merge(root, indexOf(runCell(run, k)));
    }

    // 按并查集的根把线段分组（共享格子的线段自然落到同一组）
    std::map<int, std::vector<int>> buckets;  // 根 -> 线段下标
    for (int i = 0; i < static_cast<int>(runs.size()); ++i) {
        buckets[dsu.find(indexOf(runCell(runs[i], 0)))].push_back(i);
    }

    for (const auto& bucket : buckets) {
        const std::vector<int>& members = bucket.second;

        // 1) 收集格子并去重
        std::set<Pos> cellSet;
        for (int ri : members) {
            const Run& run = runs[ri];
            for (int k = 0; k < run.len; ++k) cellSet.insert(runCell(run, k));
        }

        // 2) 统计每个格子被几条线段覆盖，覆盖次数最多的就是交叉点
        std::map<Pos, int> cover;
        for (int ri : members) {
            const Run& run = runs[ri];
            for (int k = 0; k < run.len; ++k) ++cover[runCell(run, k)];
        }
        Pos anchor = *cellSet.begin();
        int best = 0;
        for (const auto& kv : cover) {
            if (kv.second > best) {
                best = kv.second;
                anchor = kv.first;
            }
        }

        // 3) 判定形状
        MatchGroup group;
        group.cells.assign(cellSet.begin(), cellSet.end());
        group.anchor = anchor;

        if (members.size() == 1) {
            const Run& run = runs[members[0]];
            group.horizontal = run.horizontal;
            group.shape = run.len >= 5 ? MatchGroup::kLine5
                        : run.len == 4 ? MatchGroup::kLine4
                                         : MatchGroup::kLine3;
            group.anchor = runCell(run, run.len / 2);
        } else if (members.size() == 2) {
            const Run& a = runs[members[0]];
            const Run& b = runs[members[1]];
            if (a.horizontal == b.horizontal) {
                group.shape = MatchGroup::kCross;  // 理论上不会出现，兜底
            } else {
                const Run& h = a.horizontal ? a : b;
                const Run& v = a.horizontal ? b : a;
                // 交叉点在横向线段上的位置，以及是否落在两端
                const bool hEnd = (anchor.col == h.start) || (anchor.col == h.start + h.len - 1);
                const bool vEnd = (anchor.row == v.start) || (anchor.row == v.start + v.len - 1);
                if (hEnd && vEnd) {
                    group.shape = MatchGroup::kL;      // 拐角
                } else if (hEnd || vEnd) {
                    group.shape = MatchGroup::kT;      // 只在一端相交
                } else {
                    group.shape = MatchGroup::kCross;  // 十字，交点在线段中部
                }
            }
        } else {
            group.shape = MatchGroup::kCross;          // 三条及以上线段相交
        }
        groups.push_back(group);
    }

    return groups;
}

std::vector<Pos> MatchEngine::findMatches(const Board& board) const {
    // 直接复用分组结果：组的格子并起来就是全部匹配格，天然去重
    std::set<Pos> hits;
    for (const MatchGroup& group : findMatchGroups(board))
        for (const Pos& p : group.cells) hits.insert(p);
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

        if (onStep) {
            CascadeEvent ev;
            ev.phase = CascadeEvent::kClear;
            ev.cells = hits;
            ev.level = level;
            ev.gained = gained;
            ev.total = total;
            onStep(ev);
        }

        for (const Pos& p : hits) board.set(p, kEmpty);

        // 下落：把每颗宝石的 from -> to 一起交给界面，动画才有数据可播
        const std::vector<FallMove> moves = board.collapse();
        if (onStep) {
            CascadeEvent ev;
            ev.phase = CascadeEvent::kFall;
            ev.moves = moves;
            ev.level = level;
            ev.gained = static_cast<int>(moves.size());
            ev.total = total;
            onStep(ev);
        }

        board.refillEmpty();
        if (onStep) {
            CascadeEvent ev;
            ev.phase = CascadeEvent::kRefill;
            ev.level = level;
            ev.total = total;
            onStep(ev);
        }
    }

    if (onStep) {
        CascadeEvent ev;
        ev.phase = CascadeEvent::kFinished;
        ev.total = total;
        onStep(ev);
    }
    return total;
}

}  // namespace gc
