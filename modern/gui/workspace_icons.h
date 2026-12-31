#pragma once
#include "theme.h"
#include <QIcon>

enum class Glyph {
    Folder,
    Files,
    Refresh,
    Database,
    Stop,
    Search,
    Symbol,
    Edit,
    External,
    Save,
    File,
    Reference,
    Warning
};
QIcon workspaceIcon(Glyph glyph, const Theme &theme);
