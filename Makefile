CC ?= cc
PKG_CONFIG ?= pkg-config
WL_SHIMEJI_PREFIX ?= /usr/local
PREFIX ?= /usr/local

JSON_C_CFLAGS = $(shell $(PKG_CONFIG) --cflags json-c)
JSON_C_LIBS = $(shell $(PKG_CONFIG) --libs json-c)
WL_SHIMEJI_CFLAGS ?= -I$(WL_SHIMEJI_PREFIX)/include/wl_shimeji
WL_SHIMEJI_LIBS ?= -L$(WL_SHIMEJI_PREFIX)/lib -lwayland-shimeji-plugins

CFLAGS ?= -O2
COMMON_CFLAGS = -std=gnu11 -Wall -Wextra
SOURCES = src/plugin.c src/ipc.c src/tree.c src/state.c
OBJECTS = $(SOURCES:src/%.c=build/%.o)
TESTS = build/test_ipc build/test_tree build/test_state build/test_plugin

.PHONY: all check install clean
all: build/libswaysupport.so

build:
	mkdir -p $@

build/%.o: src/%.c | build
	$(CC) $(CPPFLAGS) $(WL_SHIMEJI_CFLAGS) $(JSON_C_CFLAGS) $(CFLAGS) $(COMMON_CFLAGS) -fPIC -fvisibility=hidden -MMD -MP -c $< -o $@

build/libswaysupport.so: $(OBJECTS)
	$(CC) $(LDFLAGS) -shared -Wl,-z,defs -o $@ $^ $(WL_SHIMEJI_LIBS) $(JSON_C_LIBS) $(LDLIBS)

build/test_ipc: tests/test_ipc.c build/ipc.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(COMMON_CFLAGS) $(LDFLAGS) -Isrc $^ -o $@ $(LDLIBS)

build/test_tree: tests/test_tree.c build/tree.o
	$(CC) $(CPPFLAGS) $(WL_SHIMEJI_CFLAGS) $(CFLAGS) $(COMMON_CFLAGS) $(LDFLAGS) -Isrc $^ -o $@ $(JSON_C_LIBS) $(LDLIBS)

build/test_state: tests/test_state.c build/state.o
	$(CC) $(CPPFLAGS) $(WL_SHIMEJI_CFLAGS) $(CFLAGS) $(COMMON_CFLAGS) $(LDFLAGS) -Isrc $^ -o $@ $(LDLIBS)

build/test_plugin: tests/test_plugin.c $(OBJECTS) | build/libswaysupport.so
	$(CC) $(CPPFLAGS) $(WL_SHIMEJI_CFLAGS) $(CFLAGS) $(COMMON_CFLAGS) $(LDFLAGS) -Isrc $^ -o $@ \
		-Wl,--wrap=ipc_open,--wrap=clock_gettime,--wrap=plugin_init \
		$(WL_SHIMEJI_LIBS) $(JSON_C_LIBS) -ldl $(LDLIBS)

check: $(TESTS)
	@set -e; for test in $(TESTS); do echo "$$test"; "./$$test"; done

install: all
	install -Dm755 build/libswaysupport.so "$(DESTDIR)$(PREFIX)/lib/wl_shimeji/libswaysupport.so"

clean:
	rm -rf build

-include $(OBJECTS:.o=.d)
