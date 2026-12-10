/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "tree.h"
#include <assert.h>

static window_state_t fixture(const char *path)
{
    FILE *file = fopen(path, "r");
    assert(file);
    char data[4096];
    size_t length = fread(data, 1, sizeof(data), file);
    assert(feof(file) && !ferror(file));
    fclose(file);
    window_state_t state;
    assert(tree_read(data, length, &state));
    return state;
}

#define WINDOW_WITH_RECT(rect) "{\"type\":\"root\",\"nodes\":[{\"type\":\"con\"," \
    "\"id\":2,\"shell\":\"xdg_shell\",\"focused\":true,\"visible\":true,\"rect\":" rect "}]}"
#define PARSE(data) tree_read((data), sizeof(data) - 1, &state)

int main(void)
{
    window_state_t state = fixture("tests/fixtures/tiling.json");
    assert(state.active && state.id == 12345 && state.x == 100 && state.width == 1280);
    state = fixture("tests/fixtures/floating.json");
    assert(state.active && state.id == 4294967297LL && state.y == 176 && state.height == 504);
    state = fixture("tests/fixtures/stacked.json");
    assert(state.active && state.id == 9 && state.y == -120 && state.height == 528);
    state = fixture("tests/fixtures/multihead.json");
    assert(state.active && state.x == -1700 && state.y == -120 && state.width == 800);
    state = fixture("tests/fixtures/empty.json");
    assert(!state.active);

    assert(!PARSE("{\"type\":\"root\",\"nodes\":["));
    assert(!PARSE("{\"type\":\"root\",\"nodes\":[]} junk"));
    assert(!PARSE("{\"type\":\"root\",\"nodes\":[]}\0junk"));
    assert(!PARSE("{\"type\":\"root\",\"nodes\":[],\"name\":\"\xff\"}"));
    assert(!PARSE("{\"type\":\"root\",\"nodes\":{}}"));
    assert(PARSE(WINDOW_WITH_RECT("{\"x\":2147483647,\"y\":0,\"width\":1,\"height\":1}")));
    assert(!state.active);
    assert(PARSE(WINDOW_WITH_RECT("{\"x\":-2147483649,\"y\":0,\"width\":1,\"height\":1}")));
    assert(!state.active);
    assert(PARSE(WINDOW_WITH_RECT("{\"x\":0,\"y\":0,\"width\":0,\"height\":1}")));
    assert(!state.active);
    assert(PARSE(WINDOW_WITH_RECT("{\"x\":0,\"y\":0,\"width\":1.5,\"height\":1}")));
    assert(!state.active);
}
