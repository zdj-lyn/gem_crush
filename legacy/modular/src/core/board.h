// BoardModel：棋盘状态、交换、掉落、补充、撤销、存档。
// 只用标准库，方便脱离 GUI 做单元测试。
#pragma once

#include "types.h"

#include <random>
#include <utility>
#include <string>
#include <vector>

namespace gc {

class Board {
public:
    Board(int rows = 8, int cols = 8, int gemTypes = kGemTypeCount, unsigned seed = 0u);

    int rows() const { return rows_; }
    int cols() const { return cols_; }
    int gemTypes() const { return gemTypes_; }

    bool inBounds(const Pos& p) const;
    int  at(const Pos& p) const;              // 越界返回 kEmpty
    int  specialAt(const Pos& p) const;       // 特殊宝石类型，普通宝石返回 kSpecialNone
    const std::vector<std::vector<int>>& specialGrid() const { return special_; }
    void setSpecial(const Pos& p, int special);
    void set(const Pos& p, int gem);
    const std::vector<std::vector<int>>& grid() const { return grid_; }

    // ---- 交换 ----
    bool areAdjacent(const Pos& a, const Pos& b) const;  // 相邻且都在界内
    void swapGems(const Pos& a, const Pos& b);           // 纯交换，不做合法性判断

    // ---- 掉落与补充 ----
    std::vector<FallMove> collapse();  // 按列自底向上压缩，返回每一颗宝石的下落轨迹
    void refillEmpty();   // 空位在顶部补新宝石
    bool hasEmpty() const;
    int  emptyCount() const;

    // ---- 生成与重排 ----
    void refillAll();     // 全部重填（调试用）
    // 生成"无初始三连且至少存在一步可行解"的棋盘
    static Board generate(int rows, int cols, int gemTypes, unsigned seed);

    // 是否还存在至少一步可行交换（死局检测）
    bool hasLegalMove() const;
    // 无解重排：整盘重铺，直到"无初始三连"且"至少一步可行解"
    // 返回是否成功。来源：组员B 的 GameWidget::newBoard / hasPossibleMove 思路
    bool reshuffle();

    // ---- 撤销（栈）----
    void pushUndo();
    void popUndo();       // 丢弃最近一次快照（非法交换时用）
    bool undo();
    bool canUndo() const { return !undo_.empty(); }
    void clearUndo() { undo_.clear(); }

    // ---- 序列化 ----
    // 格式：{"rows":8,"cols":8,"gemTypes":5,"grid":[[..],[..]]}
    std::string toJson() const;
    bool fromJson(const std::string& text);
    bool saveToFile(const std::string& path) const;
    bool loadFromFile(const std::string& path);

    int randomGem();

private:
    bool hasAnyMatch() const;
    bool hasAnyLegalMove() const;
    // 逐格填色，保证不出现"填进去就三连"
    void fillWithoutRuns();

    int rows_;
    int cols_;
    int gemTypes_;
    std::vector<std::vector<int>> grid_;
    std::vector<std::vector<int>> special_;  // 与 grid_ 同尺寸，记录特殊宝石
    // 快照栈：每项是 (宝石网格, 特殊宝石网格)
    std::vector<std::pair<std::vector<std::vector<int>>, std::vector<std::vector<int>>>> undo_;
    std::mt19937 rng_;
};

}  // namespace gc
