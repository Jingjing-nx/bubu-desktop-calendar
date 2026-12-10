#pragma once
#include "pictures.h"
#include "../shared/desktop_paper.h"
#include <versionhelpers.h>

static Gdiplus::Bitmap *DesktopTilePicture(const wchar_t *day,int index) {
    wchar_t path[MAX_PATH];
    if(!ArtFile(path,L"desktop",day)) return nullptr;
    Gdiplus::Bitmap sheet(path,TRUE);
    if(sheet.GetWidth()!=SheetWidth || sheet.GetHeight()!=SheetHeight) return nullptr;
    const DesktopRegion &r=DesktopRegions[index];
    return sheet.Clone(r.sx,r.sy,r.width,r.height,PixelFormat24bppRGB);
}

static Gdiplus::Bitmap *LeafPicture(const wchar_t *day) { return DesktopTilePicture(day,DesktopLeafIndex); }

static Gdiplus::Bitmap *DesktopPicture(const wchar_t *day) {
    wchar_t background[MAX_PATH],dated[MAX_PATH];
    if(!PackageFile(background,L"art\\desktop\\background.png") || !ArtFile(dated,L"desktop",day)) return nullptr;
    ImagePatch pieces[ARRAYSIZE(DesktopRegions)];
    for(unsigned i=0;i<ARRAYSIZE(DesktopRegions);i++) {
        const DesktopRegion &r=DesktopRegions[i];
        pieces[i]={r.sx,r.sy,r.width,r.height,r.x,r.y,r.width,r.height};
    }
    return ComposePicture(background,dated,DesktopWidth,DesktopHeight,SheetWidth,SheetHeight,pieces,ARRAYSIZE(pieces));
}

static bool DrawDesktopPaper(Gdiplus::Graphics &g,Gdiplus::Bitmap &master,Gdiplus::Rect area) {
    using namespace Gdiplus;
    PaperLayout layout=LayoutDesktopPaper(area.Width,area.Height);
    SolidBrush paper(Color::White);
    if(!layout.count || g.FillRectangle(&paper,area)!=Ok) return false;
    GraphicsState state=g.Save();
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    ImageAttributes edges;
    edges.SetWrapMode(WrapModeTileFlipXY);
    bool ok=true;
    for(int i=0;i<layout.count && ok;i++) {
        const PaperSlice &r=layout.slices[i];
        Rect dest(area.X+r.x,area.Y+r.y,r.w,r.h);
        ok=g.DrawImage(&master,dest,r.sx,r.sy,r.sw,r.sh,UnitPixel,&edges)==Ok;
    }
    g.Restore(state);
    return ok;
}

struct DesktopMonitors { RECT *rects; unsigned count,capacity; };
static BOOL CALLBACK CollectDesktopMonitor(HMONITOR monitor,HDC,LPRECT,LPARAM data) {
    auto *screens=reinterpret_cast<DesktopMonitors *>(data);
    MONITORINFO info={sizeof(info)};
    if(!GetMonitorInfoW(monitor,&info)) return FALSE;
    if(screens->count==screens->capacity) {
        unsigned capacity=screens->capacity?screens->capacity*2:4;
        SIZE_T bytes=capacity*sizeof(RECT);
        void *rects=screens->rects?HeapReAlloc(GetProcessHeap(),0,screens->rects,bytes):HeapAlloc(GetProcessHeap(),0,bytes);
        if(!rects) return FALSE;
        screens->rects=static_cast<RECT *>(rects);
        screens->capacity=capacity;
    }
    screens->rects[screens->count++]=info.rcMonitor;
    return TRUE;
}

static Gdiplus::Bitmap *MakeDesktopFrame(Gdiplus::Bitmap &master,const RECT *screens,unsigned count,bool canSpan) {
    using namespace Gdiplus;
    if(!count) return nullptr;
    RECT bounds=screens[0];
    double widest=0,narrowest=0;
    int tallest=0;
    for(unsigned i=0;i<count;i++) {
        const RECT &r=screens[i];
        int w=r.right-r.left,h=r.bottom-r.top;
        if(w<=0 || h<=0) return nullptr;
        UnionRect(&bounds,&bounds,&r);
        double ratio=(double)w/h;
        if(!i || ratio<narrowest) narrowest=ratio;
        if(ratio>widest) widest=ratio;
        if(h>tallest) tallest=h;
    }
    bool span=canSpan && count>1;
    int w=span?bounds.right-bounds.left:PaperPixel(widest*tallest);
    int h=span?bounds.bottom-bounds.top:tallest;
    // Limit memory on large display walls, preserving all monitor proportions.
    double scale=PaperMin(1,8192.0/(w>h?w:h));
    while((double)w*h*scale*scale>24.0*1024*1024) scale*=.875;
    int width=PaperPixel(w*scale),height=PaperPixel(h*scale);
    if(width<=0 || height<=0) return nullptr;
    Bitmap *frame=new Bitmap(width,height,PixelFormat24bppRGB);
    if(!frame) return nullptr;
    bool ok;
    {
        Graphics g(frame);
        ok=g.Clear(Color::White)==Ok;
        if(span) {
            for(unsigned i=0;i<count && ok;i++) {
                const RECT &r=screens[i];
                int left=MulDiv(r.left-bounds.left,width,w),right=MulDiv(r.right-bounds.left,width,w);
                int top=MulDiv(r.top-bounds.top,height,h),bottom=MulDiv(r.bottom-bounds.top,height,h);
                ok=DrawDesktopPaper(g,master,Rect(left,top,right-left,bottom-top));
            }
        } else if(ok) {
            // Windows 7 shares one picture across monitors. At different aspect ratios,
            // only the outer white paper may be trimmed by the system's Fill setting.
            int safeWidth=PaperPixel(narrowest*height);
            if(safeWidth>width) safeWidth=width;
            ok=DrawDesktopPaper(g,master,Rect((width-safeWidth)/2,0,safeWidth,height));
        }
    }
    if(!ok) {delete frame;return nullptr;}
    return frame;
}

static bool SaveDesktopBitmap(Gdiplus::Bitmap &image,const wchar_t *dest) {
    wchar_t cache[MAX_PATH],temp[MAX_PATH];
    if(!CacheFolder(cache) || !GetTempFileNameW(cache,L"wcd",0,temp)) return false;
    const CLSID bmp={0x557cf400,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    bool ok=image.Save(temp,&bmp,nullptr)==Gdiplus::Ok && MoveFileExW(temp,dest,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    if(!ok) DeleteFileW(temp);
    return ok;
}

// Keep the current wallpaper intact while writing the next one. Reusing a few
// Win7-compatible BMPs bounds disk use throughout the year.
static bool WriteDesktop(const wchar_t *day,wchar_t *dest,bool &span) {
    wchar_t cache[MAX_PATH],active[MAX_PATH]={},registered[MAX_PATH]={};
    if(!CacheFolder(cache)) return false;
    SystemParametersInfoW(SPI_GETDESKWALLPAPER,MAX_PATH,active,0);
    DWORD cb=sizeof(registered);
    RegGetValueW(HKEY_CURRENT_USER,L"Control Panel\\Desktop",L"Wallpaper",RRF_RT_REG_SZ,nullptr,registered,&cb);
    const wchar_t *names[]={L"mint-desktop-a.bmp",L"mint-desktop-b.bmp",L"mint-desktop-c.bmp"};
    for(const auto *name:names) {
        if(!JoinPath(dest,cache,name)) return false;
        if(lstrcmpiW(dest,active)!=0 && lstrcmpiW(dest,registered)!=0) break;
    }
    DesktopMonitors screens={};
    bool enumerated=EnumDisplayMonitors(nullptr,nullptr,CollectDesktopMonitor,reinterpret_cast<LPARAM>(&screens)) && screens.count;
    Gdiplus::Bitmap *master=enumerated?DesktopPicture(day):nullptr;
    span=IsWindows8OrGreater() && screens.count>1;
    Gdiplus::Bitmap *frame=master?MakeDesktopFrame(*master,screens.rects,screens.count,span):nullptr;
    delete master;
    if(screens.rects) HeapFree(GetProcessHeap(),0,screens.rects);
    if(!frame) return false;
    bool ok=SaveDesktopBitmap(*frame,dest);
    delete frame;
    return ok;
}

static const wchar_t *desktopKey=L"Control Panel\\Desktop";
struct WallpaperOption { DWORD present; wchar_t value[32]; };
struct PersonalDesktop { wchar_t path[MAX_PATH]; WallpaperOption style,tile; };

static bool ReadWallpaperOption(const wchar_t *name,WallpaperOption &option) {
    DWORD size=sizeof(option.value);
    LSTATUS status=RegGetValueW(HKEY_CURRENT_USER,desktopKey,name,RRF_RT_REG_SZ,nullptr,option.value,&size);
    option.present=status==ERROR_SUCCESS;
    return option.present || status==ERROR_FILE_NOT_FOUND;
}
static bool WriteWallpaperOption(const wchar_t *name,const WallpaperOption &option) {
    if(option.present) return RegSetKeyValueW(HKEY_CURRENT_USER,desktopKey,name,REG_SZ,option.value,
                                             (lstrlenW(option.value)+1)*sizeof(wchar_t))==ERROR_SUCCESS;
    LSTATUS status=RegDeleteKeyValueW(HKEY_CURRENT_USER,desktopKey,name);
    return status==ERROR_SUCCESS || status==ERROR_FILE_NOT_FOUND;
}
static bool ReadDesktop(PersonalDesktop &desktop) {
    DWORD size=sizeof(desktop.path);
    // The registry keeps the source even when SPI returns a transcoded copy.
    if(RegGetValueW(HKEY_CURRENT_USER,desktopKey,L"Wallpaper",RRF_RT_REG_SZ,nullptr,desktop.path,&size)!=ERROR_SUCCESS &&
       !SystemParametersInfoW(SPI_GETDESKWALLPAPER,MAX_PATH,desktop.path,0)) return false;
    return ReadWallpaperOption(L"WallpaperStyle",desktop.style) && ReadWallpaperOption(L"TileWallpaper",desktop.tile);
}
static bool IsCalendarDesktop(const wchar_t *path) {
    const wchar_t *name=PathFindFileNameW(path);
    if(!GeneratedFrame(name,false) || !lstrcmpiW(name,L"fixed-forest-water.bmp") || !lstrcmpiW(name,L"personal-wallpaper.bmp")) return false;
    wchar_t folder[MAX_PATH],expected[MAX_PATH];
    return CacheFolder(folder,false) && JoinPath(expected,folder,name) && !lstrcmpiW(expected,path);
}
static bool IsThemeCache(const wchar_t *path) {
    const wchar_t *name=PathFindFileNameW(path);
    if(StrCmpNIW(name,L"Transcoded",10) && StrCmpNIW(name,L"CachedImage_",12)) return false;
    wchar_t appdata[MAX_PATH],themes[MAX_PATH];
    return SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,appdata)) &&
           JoinPath(themes,appdata,L"Microsoft\\Windows\\Themes") && PathIsPrefixW(themes,path);
}
static bool ApplyDesktopSettings(PersonalDesktop &next,const PersonalDesktop &previous) {
    if(WriteWallpaperOption(L"WallpaperStyle",next.style) && WriteWallpaperOption(L"TileWallpaper",next.tile) &&
       SystemParametersInfoW(SPI_SETDESKWALLPAPER,0,next.path,SPIF_UPDATEINIFILE|SPIF_SENDCHANGE)) return true;
    WriteWallpaperOption(L"WallpaperStyle",previous.style);
    WriteWallpaperOption(L"TileWallpaper",previous.tile);
    return false;
}
static bool SetDesktop(const wchar_t *day,wchar_t *applied) {
    PersonalDesktop previous={},next={};
    bool span=false;
    if(!WriteDesktop(day,next.path,span) || !ReadDesktop(previous)) return false;
    if(!IsCalendarDesktop(previous.path)) {
        // Windows can overwrite its Themes cache as soon as a new picture is set.
        if(IsThemeCache(previous.path)) {
            wchar_t cache[MAX_PATH],copy[MAX_PATH];
            Gdiplus::Bitmap original(previous.path,TRUE);
            if(!CacheFolder(cache) || !JoinPath(copy,cache,L"personal-wallpaper.bmp") ||
               !SaveDesktopBitmap(original,copy)) return false;
            StringCchCopyW(previous.path,MAX_PATH,copy);
        }
        if(RegSetKeyValueW(HKEY_CURRENT_USER,settingsKey,L"PersonalDesktop",REG_BINARY,&previous,sizeof(previous))!=ERROR_SUCCESS) return false;
    }
    next.style.present=1;StringCchCopyW(next.style.value,ARRAYSIZE(next.style.value),span?L"22":L"10");
    next.tile={1,L"0"};
    if(!ApplyDesktopSettings(next,previous)) return false;
    StringCchCopyW(applied,MAX_PATH,next.path);
    return true;
}
static bool RestorePersonalDesktop(bool independentCalendar) {
    PersonalDesktop current={},saved={};
    if(!ReadDesktop(current)) return false;
    if(!IsCalendarDesktop(current.path)) return true;
    DWORD size=sizeof(saved);
    LSTATUS result=RegGetValueW(HKEY_CURRENT_USER,settingsKey,L"PersonalDesktop",RRF_RT_REG_BINARY,nullptr,&saved,&size);
    // Older packages never saved the original picture. They may leave their last background on stop.
    if(result==ERROR_FILE_NOT_FOUND || result==ERROR_PATH_NOT_FOUND) return !independentCalendar;
    if(result!=ERROR_SUCCESS || size!=sizeof(saved) || saved.path[MAX_PATH-1] ||
       saved.style.value[31] || saved.tile.value[31] || IsCalendarDesktop(saved.path) ||
       (*saved.path && !PathFileExistsW(saved.path))) return false;
    if(!ApplyDesktopSettings(saved,current)) return false;
    RegDeleteKeyValueW(HKEY_CURRENT_USER,settingsKey,L"PersonalDesktop");
    return true;
}
