// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstddef>
#include <cstring>
#include <vector>

// The games of the Quake engine go from texture to texture with every polygon
// of the world, and the driver of a card may take a system call for each draw.
// Triangles that do not blend, and test and write the depth, give one picture
// in any order, but where two are equally deep. So the draws of one state and
// one texture become one, from one such pair to the next.
namespace OpenGL
{
template <typename Vertex, typename Operation> class Groups
{
    static constexpr unsigned Table = 1 << 14;
    struct Depth { unsigned long long where = 0; unsigned group = 0; };
    std::vector<Depth> depths;
    std::vector<unsigned> group_of;
    std::vector<Operation> merged;
    std::vector<size_t> filled;
    std::vector<Vertex> vertices;
    unsigned run = 0;   // the first group of this run; what the table has of older ones is gone

    static unsigned long long Mix(unsigned long long h) { h *= 0x9e3779b97f4a7c15ull; return h ^ h >> 29; }
    // Where a triangle is: at its three corners in any order, or anywhere at
    // one depth when it faces the eye.
    static unsigned long long Where(const Vertex *v)
    {
        const float depth = v[0].position[2] / v[0].position[3];
        if (v[1].position[2] / v[1].position[3] == depth && v[2].position[2] / v[2].position[3] == depth)
        {
            unsigned bits;
            std::memcpy(&bits, &depth, 4);
            return Mix(bits + 1ull) | 1;
        }
        unsigned long long sum = 0;
        for (int i = 0; i < 3; ++i)
        {
            unsigned long long half[2];
            std::memcpy(half, v[i].position, 16);
            sum += Mix(Mix(half[0]) + half[1]);
        }
        return sum | 1;
    }
    // Takes the triangles of a draw in; false when another group has one there.
    bool Take(const Vertex *v, size_t count, unsigned group)
    {
        for (size_t i = 0; i + 2 < count; i += 3)
        {
            const auto where = Where(v + i);
            for (size_t at = where >> 20;; ++at)
            {
                Depth &d = depths[at % Table];
                if (d.group < run) { d = {where, group}; break; }
                if (d.where != where) continue;
                if (d.group != group) return false;
                break;
            }
        }
        return true;
    }

  public:
    // any_order(op): whether the draw is of the kind above.
    template <typename F> void Join(std::vector<Vertex> &queued, std::vector<Operation> &operations, F any_order)
    {
        depths.assign(Table, {});
        group_of.clear();
        merged.clear();
        run = 1;
        size_t triangles = 0;   // of this run
        for (const Operation &op : operations)
        {
            const bool any = any_order(op) && op.count / 3 <= Table / 2;
            triangles += op.count / 3;
            unsigned group = run;
            if (any && triangles <= Table / 2)
                while (group <= merged.size() && (merged[group - 1].state != op.state || merged[group - 1].textures != op.textures)) ++group;
            if (!any || triangles > Table / 2 || !Take(queued.data() + op.first, op.count, group))
            {
                group = run = unsigned(merged.size()) + 1;
                triangles = op.count / 3;
                if (any) Take(queued.data() + op.first, op.count, group);
            }
            if (group > merged.size()) merged.push_back(op);
            else merged[group - 1].count += op.count;
            group_of.push_back(group - 1);
            if (!any) run = group + 1, triangles = 0;
        }
        if (merged.size() == operations.size()) return;
        size_t first = 0;
        filled.clear();
        for (Operation &op : merged) { filled.push_back(op.first = first); first += op.count; }
        vertices.resize(first);
        for (size_t i = 0; i < operations.size(); ++i)
        {
            const Operation &op = operations[i];
            size_t &to = filled[group_of[i]];
            if (op.count) std::memcpy(static_cast<void *>(vertices.data() + to), queued.data() + op.first, op.count * sizeof(Vertex));
            to += op.count;
        }
        queued.swap(vertices);
        operations.swap(merged);
    }
};
}
