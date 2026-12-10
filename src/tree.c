/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "tree.h"

#include <json-c/json.h>
#include <json-c/json_c_version.h>
#include <limits.h>
#include <string.h>

static json_object *parse_object(const char *data, size_t length)
{
    if (length == 0 || length > INT_MAX)
        return NULL;

    struct json_tokener *parser = json_tokener_new_ex(128);
    if (!parser)
        return NULL;
    json_tokener_set_flags(parser, JSON_TOKENER_STRICT | JSON_TOKENER_VALIDATE_UTF8);
    json_object *object = json_tokener_parse_ex(parser, data, (int)length);
    size_t offset = json_tokener_get_parse_end(parser);
    /* Before 0.19, strict mode can mistake UTF-8 bytes for control characters. */
    if (json_c_version_num() < 0x001300 && !object &&
        offset < length && (unsigned char)data[offset] >= 0x80) {
        json_tokener_reset(parser);
        json_tokener_set_flags(parser, JSON_TOKENER_VALIDATE_UTF8);
        object = json_tokener_parse_ex(parser, data, (int)length);
    }
    bool valid = json_tokener_get_error(parser) == json_tokener_success &&
                 json_tokener_get_parse_end(parser) == length &&
                 json_object_is_type(object, json_type_object);
    json_tokener_free(parser);
    if (!valid) {
        json_object_put(object);
        return NULL;
    }
    return object;
}

static json_object *field(json_object *object, const char *key)
{
    json_object *value = NULL;
    json_object_object_get_ex(object, key, &value);
    return value;
}

static bool string_is(json_object *value, const char *expected)
{
    return json_object_is_type(value, json_type_string) &&
           (size_t)json_object_get_string_len(value) == strlen(expected) &&
           strcmp(json_object_get_string(value), expected) == 0;
}

static bool true_field(json_object *object, const char *key)
{
    json_object *value = field(object, key);
    return json_object_is_type(value, json_type_boolean) && json_object_get_boolean(value);
}

static bool read_coordinate(json_object *rect, const char *key, int32_t *coordinate)
{
    json_object *value = field(rect, key);
    if (!json_object_is_type(value, json_type_int))
        return false;
    int64_t number = json_object_get_int64(value);
    if (number < INT32_MIN || number > INT32_MAX)
        return false;
    *coordinate = number;
    return true;
}

static bool read_view(json_object *node, size_t titlebar_rows, window_state_t *state)
{
    json_object *type = field(node, "type");
    if ((!string_is(type, "con") && !string_is(type, "floating_con")) ||
        !true_field(node, "focused") || !true_field(node, "visible"))
        return false;

    json_object *shell = field(node, "shell");
    json_object *xid = field(node, "window");
    if (!(json_object_is_type(shell, json_type_string) && json_object_get_string_len(shell) > 0) &&
        !json_object_is_type(field(node, "app_id"), json_type_string) &&
        !(json_object_is_type(xid, json_type_int) && json_object_get_int64(xid) > 0))
        return false;

    json_object *id = field(node, "id");
    if (!json_object_is_type(id, json_type_int) || json_object_get_int64(id) <= 0 ||
        json_object_get_uint64(id) > INT64_MAX)
        return false;

    json_object *rect = field(node, "rect");
    window_state_t view = { .id = json_object_get_int64(id), .active = true };
    if (!json_object_is_type(rect, json_type_object) ||
        !read_coordinate(rect, "x", &view.x) || !read_coordinate(rect, "y", &view.y) ||
        !read_coordinate(rect, "width", &view.width) || !read_coordinate(rect, "height", &view.height) ||
        view.width <= 0 || view.height <= 0 ||
        (int64_t)view.x + view.width > INT32_MAX ||
        (int64_t)view.y + view.height > INT32_MAX)
        return false;

    int32_t titlebar_height;
    json_object *decoration = field(node, "deco_rect");
    if (json_object_is_type(decoration, json_type_object) &&
        read_coordinate(decoration, "height", &titlebar_height) && titlebar_height > 0) {
        /* Sway omits the titlebar rows from the top of the IPC rect. */
        int64_t decoration_height = (int64_t)titlebar_height * (int64_t)titlebar_rows;
        if ((int64_t)view.y - decoration_height < INT32_MIN ||
            (int64_t)view.height + decoration_height > INT32_MAX)
            return false;
        view.y = (int64_t)view.y - decoration_height;
        view.height = (int64_t)view.height + decoration_height;
    }

    *state = view;
    return true;
}

static bool find_view(json_object *node, size_t titlebar_rows, window_state_t *state)
{
    if (!json_object_is_type(node, json_type_object))
        return false;
    if (read_view(node, titlebar_rows, state))
        return true;

    const char *child_keys[] = { "nodes", "floating_nodes" };
    bool stacked = string_is(field(node, "layout"), "stacked");
    for (size_t key = 0; key < sizeof(child_keys) / sizeof(child_keys[0]); ++key) {
        json_object *children = field(node, child_keys[key]);
        if (!json_object_is_type(children, json_type_array))
            continue;
        size_t count = json_object_array_length(children);
        for (size_t i = 0; i < count; ++i)
            if (find_view(json_object_array_get_idx(children, i), stacked ? count : 1, state))
                return true;
    }
    return false;
}

bool tree_read(const char *data, size_t length, window_state_t *state)
{
    *state = (window_state_t){0};
    json_object *root = parse_object(data, length);
    bool valid = root && string_is(field(root, "type"), "root") &&
                 json_object_is_type(field(root, "nodes"), json_type_array);
    if (valid)
        find_view(root, 1, state);
    json_object_put(root);
    return valid;
}

bool subscription_accepted(const char *data, size_t length)
{
    json_object *reply = parse_object(data, length);
    bool accepted = reply && true_field(reply, "success");
    json_object_put(reply);
    return accepted;
}
