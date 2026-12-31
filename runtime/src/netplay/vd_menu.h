#pragma once
#include <algorithm>

namespace VDMenu {
// The first row contains one invitation per guest. The two lower rows
// contain Paste and the Start/Leave pair. Mouse hits use the same indices.
inline int MoveHost(int cursor, int guests, int dx, int dy) {
    guests = std::clamp(guests, 1, 3);
    cursor = std::clamp(cursor, 0, guests + 2);
    if (dy) {
        if (cursor < guests) return dy > 0 ? guests : guests + 1;
        if (cursor == guests) return dy > 0 ? guests + 1 : 0;
        return dy > 0 ? 0 : guests;
    }
    if (!dx) return cursor;
    if (cursor < guests) return (cursor + guests + dx) % guests;
    if (cursor == guests) return cursor;
    return cursor == guests + 1 ? guests + 2 : guests + 1;
}
inline int MoveEntry(int cursor, int dx, int dy) {
    if (dy) return cursor == 2 ? 0 : 2;
    return dx && cursor < 2 ? 1 - cursor : cursor;
}
}
