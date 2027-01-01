// SPDX-License-Identifier: GPL-2.0-or-later
// Draws that may come in any order become one; the others stay where they are.
#include "../src/opengl_groups.h"
#include <array>
#include <cstdio>
#include <string>

struct Vertex { float position[4]; };
struct Operation { size_t first = 0, count = 0; unsigned state = 0; std::array<int, 2> textures{}; bool blend = false; };

int main()
{
    int failed = 0;
    // Each letter is a draw of one triangle: of its texture, at its own place.
    // A capital blends. A digit after it puts it at that place, a dot at one
    // depth from the eye all over.
    const auto joined = [&](const std::string &text) {
        std::vector<Vertex> queued;
        std::vector<Operation> operations;
        for (size_t i = 0; i < text.size(); ++i)
        {
            Operation op;
            op.blend = text[i] < 'a';
            op.textures[0] = text[i] | 32;
            op.first = queued.size();
            op.count = 3;
            float place = 100 + float(i);
            bool facing = false;
            if (i + 1 < text.size() && text[i + 1] == '.') facing = true, place = float(++i);
            else if (i + 1 < text.size() && text[i + 1] >= '0' && text[i + 1] <= '9') place = float(text[++i]);
            const int turn = int(i) % 3;   // the same triangle may start at another corner
            for (int k = 0; k < 3; ++k)
            {
                const int c = (k + turn) % 3;
                queued.push_back({{place + float(c % 2), float(c / 2), facing ? 5.0f : place + float(c), 10.0f}});
            }
            operations.push_back(op);
        }
        const auto before = queued;
        OpenGL::Groups<Vertex, Operation> groups;
        groups.Join(queued, operations, [](const Operation &op) { return !op.blend; });
        std::string out;
        size_t at = 0;
        for (const auto &op : operations)
        {
            if (op.first != at) ++failed;
            at += op.count;
            out += (out.empty() ? "" : " ") + std::string(1, char(op.blend ? op.textures[0] - 32 : op.textures[0])) + std::to_string(op.count / 3);
        }
        if (at != before.size() || queued.size() != before.size()) ++failed;
        return out;
    };
    const auto check = [&](const char *text, const char *expected) {
        const auto got = joined(text);
        if (got != expected) { ++failed; printf("FAIL %s: %s, not %s\n", text, got.c_str(), expected); }
    };
    check("abab", "a2 b2");
    check("abcabca", "a3 b2 c2");
    check("abAab", "a1 b1 A1 a1 b1");      // nothing passes one that blends
    check("a1b1ab", "a1 b2 a1");           // equally deep: the order stays
    check("a1a1bab", "a3 b2");             // of one draw it stays anyway
    check("a.b.a.b.", "a1 b1 a1 b1");      // a menu: everything at one depth
    check("a.bab", "a2 b2");
    check("abc", "a1 b1 c1");
    printf(failed ? "OPENGL GROUPS FAIL: %d\n" : "OPENGL GROUPS PASS\n", failed);
    return failed != 0;
}
