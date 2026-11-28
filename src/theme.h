#pragma once

#include "util.h"
#include <windows.h>
#include <string>
#include <vector>
#include <functional>

namespace dm {

namespace theme {
constexpr uint32_t BG = 0xF0F0F0;
constexpr uint32_t CANVAS = 0xF7F7F7;
constexpr uint32_t SURFACE = 0xFFFFFF;
constexpr uint32_t SURFACE_ALT = 0xF7F7F7;
constexpr uint32_t SURFACE_SOFT = 0xE9E9E9;
constexpr uint32_t BORDER = 0xD4D4D4;
constexpr uint32_t BORDER_STRONG = 0xA6A6A6;
constexpr uint32_t TEXT = 0x111111;
constexpr uint32_t TEXT2 = 0x3A3A3A;
constexpr uint32_t MUTED = 0x6E6E6E;
constexpr uint32_t FAINT = 0x9A9A9A;
constexpr uint32_t ACCENT = 0x0067C0;
constexpr uint32_t ACCENT_HOVER = 0x005A9E;
constexpr uint32_t ACCENT_SOFT = 0xE5F1FB;
constexpr uint32_t ACCENT_LINE = 0xA9D3F0;
constexpr uint32_t NAVY = 0x111827;
constexpr uint32_t NAVY2 = 0x1E293B;
constexpr uint32_t SUCCESS = 0x107C10;
constexpr uint32_t SUCCESS_SOFT = 0xE6F4E6;
constexpr uint32_t WARNING = 0xC77700;
constexpr uint32_t WARNING_SOFT = 0xFFF4E5;
constexpr uint32_t DANGER = 0xC42B1C;
constexpr uint32_t DANGER_SOFT = 0xFDE7E9;
constexpr uint32_t GRID = 0xE5E5E5;
constexpr uint32_t SIDEBAR = 0xF7F7F7;
}

enum Cmd : int {
    CMD_NONE = 0,

    CMD_TITLE_MIN = 10,
    CMD_TITLE_MAX,
    CMD_TITLE_CLOSE,

    CMD_FILE_NEW = 100,
    CMD_FILE_OPEN,
    CMD_FILE_SAVE,
    CMD_FILE_SAVE_AS,
    CMD_FILE_EXPORT_DDL,
    CMD_FILE_IMPORT_EXCEL,
    CMD_FILE_EXPORT_EXCEL,
    CMD_FILE_EXPORT_REPORT,
    CMD_FILE_EXIT,

    CMD_EDIT_UNDO = 120,
    CMD_EDIT_REDO,
    CMD_EDIT_DUPLICATE,
    CMD_EDIT_DELETE,
    CMD_EDIT_FIND,
    CMD_EDIT_COPY,
    CMD_EDIT_PASTE,

    CMD_VIEW_ALL = 140,
    CMD_VIEW_FIT,
    CMD_VIEW_ZOOM_IN,
    CMD_VIEW_ZOOM_OUT,
    CMD_VIEW_AUTOLAYOUT,
    CMD_VIEW_INSPECTOR,

    CMD_MODEL_NEW_ENTITY = 160,
    CMD_MODEL_NEW_RELATION,
    CMD_MODEL_LEVEL_CONCEPT,
    CMD_MODEL_LEVEL_LOGICAL,
    CMD_MODEL_LEVEL_PHYSICAL,
    CMD_MODEL_SETTINGS,
    CMD_MODEL_ROOTS,
    CMD_MODEL_CHANGELOG,
    CMD_LANG_HANS,
    CMD_LANG_HANT,
    CMD_LANG_EN,

    CMD_HELP_GUIDE = 190,
    CMD_HELP_ABOUT,

    CMD_MENU_FILE = 220,
    CMD_MENU_EDIT,
    CMD_MENU_VIEW,
    CMD_MENU_MODEL,
    CMD_MENU_TOOLS,
    CMD_MENU_HELP,

    CMD_SEARCH_FOCUS = 250,
    CMD_DB_PICK = 251,
    CMD_STATUS_DB = 252,

    CMD_CANVAS_ZOOM_IN = 270,
    CMD_CANVAS_ZOOM_OUT,
    CMD_CANVAS_FIT,
    CMD_CANVAS_AUTOLAYOUT,

    CMD_INSPECTOR_CLOSE = 290,
    CMD_INSPECTOR_EDIT,
    CMD_INSPECTOR_DUPLICATE,
    CMD_INSPECTOR_DELETE,
    CMD_INSPECTOR_EDIT_REL,
    CMD_INSPECTOR_DELETE_REL,

    CMD_REGION_ALL = 300,
    CMD_REGION_ADD,
    CMD_REGION_CONTEXT_BASE = 320, // + index
    CMD_REGION_ACTION_RENAME = 340,
    CMD_REGION_ACTION_DELETE,
    CMD_REGION_ACTION_UP,
    CMD_REGION_ACTION_DOWN,
    CMD_REGION_BASE = 600,

    CMD_ENTITY_BASE = 100000,   // + entity index
    CMD_ENTITY_ADD_BASE = 200000, // + region index
    CMD_RELATION_BASE = 300000, // + relation index
    CMD_DB_BASE = 4000,       // + db index
    CMD_QUICK_ENTITY = 5000,
    CMD_QUICK_DDL = 5001,
    CMD_EXPORT_MENU = 5002,
    CMD_ENTITY_BG_COLOR = 5003,
    CMD_LEVEL_PICK = 5004,
    CMD_ENTITY_FONT_COLOR = 5005,
    CMD_SIDEBAR_ENTITY_BASE = 400000, // + entity index
    CMD_SIDEBAR_TOGGLE_BASE = 500000, // + region index
    CMD_SIDEBAR_ROOT_TOGGLE = 8600,
    CMD_SIDEBAR_EXPAND_ALL = 8601,
    CMD_SIDEBAR_COLLAPSE_ALL = 8602,
    CMD_CANVAS_FIELD_BASE = 600000,
    CMD_SIDEBAR_SCROLL = 8500,

    CMD_DIALOG_OK = 9700,
    CMD_DIALOG_CANCEL,
};

struct Hit {
    RECT r{};
    int cmd = CMD_NONE;
    int data = 0;
};

inline bool pointInRect(const RECT& r, POINT p) {
    return p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom;
}
inline RECT makeRect(int x, int y, int w, int h) {
    RECT r{ x, y, x + w, y + h };
    return r;
}
inline RECT inflateRect(RECT r, int d) {
    r.left -= d; r.top -= d; r.right += d; r.bottom += d;
    return r;
}

} // namespace dm
