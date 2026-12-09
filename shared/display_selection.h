#pragma once

enum DisplayContent { DesktopContent=1, LockContent=2, CalendarContent=4, AllContent=7 };

static inline int NormalizeDisplaySelection(long long selection) {
    if (selection < 0 || selection > AllContent) return 0;
    if (selection & DesktopContent) selection &= ~CalendarContent;
    return (int)selection;
}

static inline int SelectionFromLegacyMode(int mode) {
    switch (mode) {
        case 0: return DesktopContent;
        case 1: return LockContent;
        case 2: return DesktopContent | LockContent;
        case 3: case 5: return CalendarContent;
        default: return 0;
    }
}
