#pragma once
enum { DesktopWidth=3200, DesktopHeight=2000, SheetWidth=1680, SheetHeight=1184 };
typedef struct { int sx, sy, x, y, width, height; } DesktopRegion;
enum { DesktopLeafIndex=0 };
static const DesktopRegion DesktopRegions[] = {
    {0, 0, 2183, 801, 780, 1040},
    {784, 0, 2192, 204, 888, 480},
    {0, 1048, 274, 1744, 1312, 130}
};
