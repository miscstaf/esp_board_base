#include "diagnostics/geometry.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

int main() {
    using diagnostics::Layout;
    using diagnostics::Point;
    // Real profile plus representative larger portrait and landscape layouts.
    for (const auto layout : {Layout{240, 320}, Layout{320, 480},
                              Layout{480, 320}, Layout{800, 480}}) {
        assert(layout.supported());
        const auto canvas = layout.canvas();
        assert(canvas.width > 0 && canvas.height > 0);
        assert(canvas.x >= 0 && canvas.y >= 0);
        assert(canvas.x + canvas.width <= layout.width);
        assert(canvas.y + canvas.height <= layout.height - 50);
        for (unsigned i = 0; i < 5; ++i) {
            const auto p = layout.target(i);
            assert(p.x - 18 >= 0 && p.x + 18 < layout.width);
            assert(p.y - 18 >= 0 && p.y + 18 < layout.height);
        }
        const auto center = layout.target(2);
        assert(center.x - 18 > canvas.x && center.x + 18 < canvas.x + canvas.width);
        assert(center.y - 18 > canvas.y && center.y + 18 < canvas.y + canvas.height);
    }
    assert((!Layout{239, 320}.supported()));
    assert((!Layout{320, 240}.supported()));
    Point p{};
    auto map = [&](int x, int y, bool swap = false, bool ix = false, bool iy = false) {
        return diagnostics::mapTouch(x, y, 240, 320, 800, 480, swap, ix, iy, p);
    };
    assert(map(0, 0) && p.x == 0 && p.y == 0);
    assert(map(239, 319) && p.x == 799 && p.y == 479);
    assert(map(0, 319, true) && p.x == 799 && p.y == 0);
    assert(map(0, 0, false, true, true) && p.x == 799 && p.y == 479);
    assert(!map(240, 0) && !map(0, 320));
    // Exercise the complete raw domain, including reversed and swapped axes.
    for (unsigned mode = 0; mode < 8; ++mode) {
        for (int x = 0; x < 240; ++x) for (int y = 0; y < 320; ++y) {
            assert(map(x, y, mode & 1, mode & 2, mode & 4));
            assert(p.x >= 0 && p.x < 800 && p.y >= 0 && p.y < 480);
        }
    }
    std::puts("Geometry and touch mapping: PASS (four sizes, eight axis mappings)");
}
