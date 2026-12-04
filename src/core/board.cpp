#include "board.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace gc {

namespace {

// 判断某一格值是否与同行/同列前两格构成三连（生成时排除用）
bool completesRun(const std::vector<std::vector<int>>& g, int r, int c, int gem) {
    if (c >= 2 && g[r][c - 1] == gem && g[r][c - 2] == gem) return true;
    if (r >= 2 && g[r - 1][c] == gem && g[r - 2][c] == gem) return true;
    return false;
}

bool gridHasMatch(const std::vector<std::vector<int>>& g) {
    const int rows = static_cast<int>(g.size());
    if (rows == 0) return false;
    const int cols = static_cast<int>(g[0].size());
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c + 2 < cols; ++c) {
            const int v = g[r][c];
            if (v != kEmpty && v == g[r][c + 1] && v == g[r][c + 2]) return true;
        }
    }
    for (int c = 0; c < cols; ++c) {
        for (int r = 0; r + 2 < rows; ++r) {
            const int v = g[r][c];
            if (v != kEmpty && v == g[r + 1][c] && v == g[r + 2][c]) return true;
        }
    }
    return false;
}

}  // namespace

Board::Board(int rows, int cols, int gemTypes, unsigned seed)
    : rows_(rows), cols_(cols), gemTypes_(gemTypes), rng_(seed) {
    grid_.assign(rows_, std::vector<int>(cols_, kEmpty));
    special_.assign(rows_, std::vector<int>(cols_, kSpecialNone));
}

int Board::specialAt(const Pos& p) const {
    if (!inBounds(p)) return kSpecialNone;
    return special_[p.row][p.col];
}

void Board::setSpecial(const Pos& p, int special) {
    if (!inBounds(p)) return;
    special_[p.row][p.col] = special;
}

bool Board::inBounds(const Pos& p) const {
    return p.row >= 0 && p.row < rows_ && p.col >= 0 && p.col < cols_;
}

int Board::at(const Pos& p) const {
    if (!inBounds(p)) return kEmpty;
    return grid_[p.row][p.col];
}

void Board::set(const Pos& p, int gem) {
    if (!inBounds(p)) return;
    grid_[p.row][p.col] = gem;
    if (gem == kEmpty) special_[p.row][p.col] = kSpecialNone;  // 清空格子时连特殊属性一起清掉
}

int Board::randomGem() {
    std::uniform_int_distribution<int> dist(0, gemTypes_ - 1);
    return dist(rng_);
}

bool Board::areAdjacent(const Pos& a, const Pos& b) const {
    if (!inBounds(a) || !inBounds(b)) return false;
    return gc::areAdjacent(a, b);
}

void Board::swapGems(const Pos& a, const Pos& b) {
    if (!inBounds(a) || !inBounds(b)) return;
    std::swap(grid_[a.row][a.col], grid_[b.row][b.col]);
    std::swap(special_[a.row][a.col], special_[b.row][b.col]);  // 特殊宝石跟着走
}

std::vector<FallMove> Board::collapse() {
    std::vector<FallMove> moves;
    for (int c = 0; c < cols_; ++c) {
        int write = rows_ - 1;
        for (int r = rows_ - 1; r >= 0; --r) {
            if (grid_[r][c] != kEmpty) {
                if (write != r) {
                    grid_[write][c] = grid_[r][c];
                    special_[write][c] = special_[r][c];
                    grid_[r][c] = kEmpty;
                    special_[r][c] = kSpecialNone;
                    moves.push_back(FallMove{Pos(r, c), Pos(write, c)});
                }
                --write;
            }
        }
    }
    return moves;
}

void Board::refillEmpty() {
    for (int r = 0; r < rows_; ++r)
        for (int c = 0; c < cols_; ++c)
            if (grid_[r][c] == kEmpty) grid_[r][c] = randomGem();
}

bool Board::hasEmpty() const { return emptyCount() > 0; }

int Board::emptyCount() const {
    int n = 0;
    for (int r = 0; r < rows_; ++r)
        for (int c = 0; c < cols_; ++c)
            if (grid_[r][c] == kEmpty) ++n;
    return n;
}

void Board::refillAll() {
    for (int r = 0; r < rows_; ++r)
        for (int c = 0; c < cols_; ++c) grid_[r][c] = randomGem();
}

bool Board::hasAnyMatch() const { return gridHasMatch(grid_); }

bool Board::hasAnyLegalMove() const {
    // 在副本上试交换，避免在 const 成员函数里改动真棋盘
    std::vector<std::vector<int>> g = grid_;
    for (int r = 0; r < rows_; ++r) {
        for (int c = 0; c < cols_; ++c) {
            if (c + 1 < cols_) {
                std::swap(g[r][c], g[r][c + 1]);
                const bool ok = gridHasMatch(g);
                std::swap(g[r][c], g[r][c + 1]);
                if (ok) return true;
            }
            if (r + 1 < rows_) {
                std::swap(g[r][c], g[r + 1][c]);
                const bool ok = gridHasMatch(g);
                std::swap(g[r][c], g[r + 1][c]);
                if (ok) return true;
            }
        }
    }
    return false;
}

void Board::fillWithoutRuns() {
    grid_.assign(rows_, std::vector<int>(cols_, kEmpty));
    special_.assign(rows_, std::vector<int>(cols_, kSpecialNone));
    for (int r = 0; r < rows_; ++r) {
        for (int c = 0; c < cols_; ++c) {
            // 从"不会立即形成三连"的候选里随机取，保证铺完没有现成的三连
            std::vector<int> candidates;
            for (int g = 0; g < gemTypes_; ++g) {
                if (completesRun(grid_, r, c, g)) continue;
                candidates.push_back(g);
            }
            if (candidates.empty()) {
                grid_[r][c] = randomGem();
            } else {
                std::uniform_int_distribution<int> pick(
                    0, static_cast<int>(candidates.size()) - 1);
                grid_[r][c] = candidates[pick(rng_)];
            }
        }
    }
}

Board Board::generate(int rows, int cols, int gemTypes, unsigned seed) {
    Board b(rows, cols, gemTypes, seed);
    if (rows < 1 || cols < 1) return b;

    for (int attempt = 0; attempt < 200; ++attempt) {
        b.fillWithoutRuns();
        if (b.hasAnyLegalMove()) return b;   // 有解校验：一步都走不了就重铺
    }
    return b;
}

bool Board::hasLegalMove() const { return hasAnyLegalMove(); }

bool Board::reshuffle() {
    for (int attempt = 0; attempt < 50; ++attempt) {
        fillWithoutRuns();
        if (hasAnyLegalMove()) return true;
    }
    return hasAnyLegalMove();
}

void Board::pushUndo() { undo_.push_back(std::make_pair(grid_, special_)); }

void Board::popUndo() {
    if (!undo_.empty()) undo_.pop_back();
}

bool Board::undo() {
    if (undo_.empty()) return false;
    grid_ = undo_.back().first;
    special_ = undo_.back().second;
    undo_.pop_back();
    return true;
}

std::string Board::toJson() const {
    std::ostringstream os;
    os << "{\"rows\":" << rows_ << ",\"cols\":" << cols_ << ",\"gemTypes\":" << gemTypes_
       << ",\"grid\":[";
    for (int r = 0; r < rows_; ++r) {
        if (r) os << ',';
        os << '[';
        for (int c = 0; c < cols_; ++c) {
            if (c) os << ',';
            os << grid_[r][c];
        }
        os << ']';
    }
    os << "],\"special\":[";
    for (int r = 0; r < rows_; ++r) {
        if (r) os << ',';
        os << '[';
        for (int c = 0; c < cols_; ++c) {
            if (c) os << ',';
            os << special_[r][c];
        }
        os << ']';
    }
    os << "]}";
    return os.str();
}

bool Board::fromJson(const std::string& text) {
    // 简洁解析：按出现顺序读取整数，前三个是 rows/cols/gemTypes，其后是格子值
    std::vector<int> nums;
    std::size_t i = 0;
    while (i < text.size()) {
        const char ch = text[i];
        if (ch == '-' || (ch >= '0' && ch <= '9')) {
            const bool neg = (ch == '-');
            if (neg) ++i;
            long v = 0;
            bool any = false;
            while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
                v = v * 10 + (text[i] - '0');
                ++i;
                any = true;
            }
            if (any) nums.push_back(static_cast<int>(neg ? -v : v));
        } else {
            ++i;
        }
    }
    if (nums.size() < 3) return false;

    const int rows = nums[0];
    const int cols = nums[1];
    const int types = nums[2];
    if (rows <= 0 || cols <= 0 || types <= 0) return false;
    if (nums.size() < static_cast<std::size_t>(3 + rows * cols)) return false;

    rows_ = rows;
    cols_ = cols;
    gemTypes_ = types;
    grid_.assign(rows_, std::vector<int>(cols_, kEmpty));
    std::size_t k = 3;
    for (int r = 0; r < rows_; ++r)
        for (int c = 0; c < cols_; ++c) grid_[r][c] = nums[k++];

    special_.assign(rows_, std::vector<int>(cols_, kSpecialNone));
    // 旧存档没有 special 段，读不到就全部当普通宝石
    if (nums.size() >= static_cast<std::size_t>(3 + 2 * rows * cols)) {
        for (int r = 0; r < rows_; ++r)
            for (int c = 0; c < cols_; ++c) special_[r][c] = nums[k++];
    }
    undo_.clear();
    return true;
}

bool Board::saveToFile(const std::string& path) const {
    std::ofstream out(path.c_str(), std::ios::binary);
    if (!out) return false;
    out << toJson();
    return out.good();
}

bool Board::loadFromFile(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    return fromJson(ss.str());
}

}  // namespace gc
