#pragma once

// Keep identical on client and server. Coordinates are half terrain cells
// (256 steps per ADT), including the staggered center vertices.
namespace OceanFloor
{
    struct Frame
    {
        int map, col, row;
    };

    inline Frame const* Find(int map)
    {
        static constexpr Frame frames[] =
        {
            {0,107,0}, {1,0,0}, {571,31,-36},
            {1461,107,0}, {1462,0,0}, {1463,31,-36}, {1464,0,-36},
            {1465,107,-36}, {1466,62,0}, {1467,92,-36}, {1468,40,62},
            {1470,102,62}, {1471,155,62}
        };
        for (Frame const& frame : frames)
            if (map == frame.map)
                return &frame;

        return nullptr;
    }

    inline float Mix(float a, float b, float t)
    {
        return a + (b - a) * t;
    }

    inline float Random(unsigned x, unsigned y)
    {
        unsigned n = x * 1597334677u + y * 3812015801u;
        n = (n ^ (n >> 16)) * 2246822519u;
        return float((n ^ (n >> 13)) & 65535) / 32768.f - 1.f;
    }

    inline float Relief(int x, int y, int step)
    {
        int i = x / step, j = y / step;
        int k = (i + 1) % (168 * 256 / step);
        int l = (j + 1) % (151 * 256 / step);
        float u = float(x % step) / step, v = float(y % step) / step;
        u *= u * (3 - 2 * u);
        v *= v * (3 - 2 * v);
        return Mix(Mix(Random(i, j), Random(k, j), u), Mix(Random(i, l), Random(k, l), u), v);
    }

    inline float Raised(Frame const& frame, int col, int row, float original)
    {
        if (original >= -22.f)
            return original;

        static constexpr char shelf[][1345] =
        {
#include "OceanShelf.inc"
        };
        static_assert(sizeof(shelf) / sizeof(shelf[0]) == 1208);
        int x = (col + (frame.col + 168) * 256) % (168 * 256);
        int y = (row + (frame.row + 151) * 256) % (151 * 256);
        int i = (x + 168 * 256 - 16) % (168 * 256);
        int j = (y + 151 * 256 - 16) % (151 * 256);
        int a = i / 32, b = j / 32, c = (a + 1) % 1344, d = (b + 1) % 1208;
        float u = float(i % 32) / 32, v = float(j % 32) / 32;
        if (shelf[b][a] == '.' || shelf[b][c] == '.' || shelf[d][a] == '.' || shelf[d][c] == '.')
            return original;

        // Keep authored underwater areas and world content at native depth.
        // Interpolate the strength separately so mixed cells meet the shelf.
        auto strength = [](char s) { return s >= 'a' ? float(s - 'a') / 10.f : 1.f; };
        auto level = [](char s) { return s >= 'a' ? 'Z' : s; };
        char tl = shelf[b][a], tr = shelf[b][c], bl = shelf[d][a], br = shelf[d][c];
        float weight = Mix(Mix(strength(tl), strength(tr), u), Mix(strength(bl), strength(br), u), v);
        if (weight <= 0.f)
            return original;

        float t = (Mix(Mix(level(tl), level(tr), u), Mix(level(bl), level(br), u), v) - 'A') / 25.f;
        float depth = 26 + 82 * t + (4 + 14 * t) * Relief(x, y, 128)
            + 5 * Relief(x, y, 32) + 1.6f * Relief(x, y, 8);
        float floor = depth < 22 ? -22.f : -depth;
        if (original >= floor || weight >= 1.f)
            return original < floor ? floor : original;

        return Mix(original, floor, weight * weight * (3 - 2 * weight));
    }
}
