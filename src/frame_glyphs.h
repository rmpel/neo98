// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// The signs on window buttons, scroll bars, check boxes and radio buttons, for
// a Windows without MARLETT.TTF (Windows NT 3.51). Drawn here from simple
// shapes, under the characters Marlett has them at.
namespace FrameGlyphs
{
// Whether the pixel `x`, `y` of a cell of `n` by `n` belongs to the sign.
inline bool Pixel(char code, int n, int x, int y)
{
    if (n <= 0 || x < 0 || y < 0 || x >= n || y >= n) return false;
    const auto part = [&](int of16) { return (n * of16 + 8) / 16; };
    const auto frame = [&](int l, int t, int r, int b, int top) {
        return x >= l && x < r && y >= t && y < b && (x == l || x == r - 1 || y == b - 1 || y < t + top);
    };
    // A triangle with its base of 2k+1 pixels, k steps deep.
    const auto triangle = [&](int along, int across, bool back) {
        const int k = n < 8 ? 1 : (n - 1) / 4, first = (n - k - 1) / 2, step = along - first, middle = (n - 1) / 2;
        const int half = back ? step : k - step;
        return step >= 0 && step <= k && across >= middle - half && across <= middle + half;
    };
    const int thick = n >= 20 ? 3 : 2;
    // Rings of check boxes (square) and radio buttons (round), by half.
    const auto ring = [&](bool round, int inset, bool upper) {
        const int size = n - 2 * inset;
        if (size < 3) return false;
        const int u = x - inset, v = y - inset;
        if (u < 0 || v < 0 || u >= size || v >= size) return false;
        bool edge;
        if (round) {
            const auto inside = [&](int a, int b) {
                const int p = 2 * a + 1 - size, q = 2 * b + 1 - size;
                return a >= 0 && b >= 0 && a < size && b < size && p * p + q * q <= size * size - size / 2;
            };
            edge = inside(u, v) && !(inside(u - 1, v) && inside(u + 1, v) && inside(u, v - 1) && inside(u, v + 1));
        } else edge = !u || !v || u == size - 1 || v == size - 1;
        return edge && (u + v < size - 1) == upper;
    };
    const auto disc = [&](int inset) {
        const int size = n - 2 * inset, p = 2 * (x - inset) + 1 - size, q = 2 * (y - inset) + 1 - size;
        return size > 0 && p * p + q * q <= size * size - size / 2;
    };
    const auto check = [&](int l, int t, int size) {
        const int u = x - l, v = y - t, turn = size / 3, heavy = size >= 7 ? 3 : 2;
        if (u < 0 || u >= size) return false;
        const int from = size - heavy - (u < turn ? turn - u : u - turn);
        return v >= from && v < from + heavy;
    };
    switch (code)
    {
    case '0': return y >= part(12) - thick + 1 && y <= part(12) && x >= part(3) && x < part(10);
    case '1': return frame(part(2), part(2), part(13), part(13), thick);
    case '2': return frame(part(5), part(2), part(13), part(9), thick) && !(x < part(10) && y >= part(6)) ? true : frame(part(2), part(6), part(10), part(13), thick);
    case 'r': {
        const int l = part(3), size = part(12) - l, u = x - l, v = y - l;
        return u >= 0 && v >= 0 && v < size && u < size + 1 && (u == v || u == v + 1 || u == size - 1 - v || u == size - v);
    }
    case 's': {
        const int u = x * 16 / n, v = y * 16 / n;
        return (v >= 2 && v < 4 && u >= 5 && u < 11) || (v >= 3 && v < 6 && (u == 4 || u == 5 || u == 10 || u == 11)) ||
               (v >= 6 && v < 8 && u >= 8 && u < 11) || (v >= 8 && v < 10 && u >= 7 && u < 9) || (v >= 11 && v < 13 && u >= 7 && u < 9);
    }
    case '3': return triangle(x, y, true);
    case '4': case '8': return triangle(x, y, false);
    case '5': return triangle(y, x, true);
    case '6': return triangle(y, x, false);
    case 'a': return check((n - (n * 7 + 6) / 13) / 2, (n - (n * 7 + 6) / 13) / 2, (n * 7 + 6) / 13);
    case 'b': return check((n - (n * 7 + 6) / 13) / 2, (n - (n * 7 + 6) / 13) / 2, (n * 7 + 6) / 13);
    case 'h': return disc(part(5));
    case 'i': return disc(part(5));
    case 'o': case 'p': {
        // The lines of the size grip, light (o) and dark (p), towards the corner.
        const int d = (n - 1 - x) + (n - 1 - y);
        return d < n && (code == 'o' ? d % 4 == 3 : d % 4 == 1 || d % 4 == 2);
    }
    case 'c': return ring(false, 0, true);
    case 'd': return ring(false, 0, false);
    case 'e': return ring(false, 1, true);
    case 'f': return ring(false, 1, false);
    case 'g': return x >= 2 && y >= 2 && x < n - 2 && y < n - 2;
    case 'j': return ring(true, 0, true);
    case 'k': return ring(true, 0, false);
    case 'l': return ring(true, 1, true);
    case 'm': return ring(true, 1, false);
    case 'n': return disc(2);
    }
    return false;
}
}
