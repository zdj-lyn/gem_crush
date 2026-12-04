// 基础类型：坐标与宝石编码。不依赖 Qt，可在无 GUI 环境下单测。
#pragma once

namespace gc {

// 宝石类型。用 -1 表示空格，便于二维数组直接存放。
enum Gem : int {
    kEmpty  = -1,
    kRed    = 0,
    kGreen  = 1,
    kYellow = 2,
    kBlue   = 3,
    kPurple = 4,
    kGemTypeCount = 5
};

// 棋盘坐标，(row, col) 从 0 开始，与设计文档约定一致。
struct Pos {
    int row = 0;
    int col = 0;

    Pos() = default;
    Pos(int r, int c) : row(r), col(c) {}

    bool operator==(const Pos& o) const { return row == o.row && col == o.col; }
    bool operator!=(const Pos& o) const { return !(*this == o); }
    // 供 std::set 去重用：交叉匹配必须按坐标唯一化
    bool operator<(const Pos& o) const {
        return row != o.row ? row < o.row : col < o.col;
    }
};

// 特殊宝石：消除时额外触发范围效果
enum Special : int {
    kSpecialNone = 0,
    kSpecialRowBlast = 1,  // 横火箭：消除整行
    kSpecialColBlast = 2,  // 竖火箭：消除整列
    kSpecialBomb = 3,      // 炸弹：消除 3×3
    kSpecialRainbow = 4    // 彩虹：消除场上所有同色宝石
};

// 一次下落：宝石从 from 掉到 to（同一列，to.row > from.row）。
// 供界面播放下落动画用，算法层不关心怎么画。
struct FallMove {
    Pos from;
    Pos to;
};

// 四邻接判定（不含对角）
inline bool areAdjacent(const Pos& a, const Pos& b) {
    const int dr = a.row - b.row;
    const int dc = a.col - b.col;
    return (dr == 0 && (dc == 1 || dc == -1)) || (dc == 0 && (dr == 1 || dr == -1));
}

}  // namespace gc
