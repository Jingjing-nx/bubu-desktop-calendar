#pragma once
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <strsafe.h>
#include "../shared/lock_scene.h"
#include "package_paths.h"

static_assert(sizeof LockRotation == 31, "December edition requires exactly 31 dated lock entries");

inline bool TodayKey(wchar_t *out) {
    SYSTEMTIME day; GetLocalTime(&day);
    out[0]=0;
    if (day.wYear!=2026 || day.wMonth!=12) return false;
    wsprintfW(out,L"%04u-%02u-%02u",day.wYear,day.wMonth,day.wDay);
    return true;
}
inline bool ArtFile(wchar_t *out,const wchar_t *channel,const wchar_t *date) {
    wchar_t name[64];
    // Channel and filename are selected by the application.
    wsprintfW(name,L"art\\%s\\%s.jpg",channel,date);
    return PackageFile(out,name);
}
inline Gdiplus::Rect Fit(Gdiplus::Rect bounds,UINT width,UINT height) {
    if (!width || !height) return Gdiplus::Rect(bounds.X,bounds.Y,0,0);
    int w=bounds.Width, h=MulDiv(w,(int)height,(int)width);
    if(h>bounds.Height) {h=bounds.Height;w=MulDiv(h,(int)width,(int)height);}
    return Gdiplus::Rect(bounds.X+(bounds.Width-w)/2,bounds.Y+(bounds.Height-h)/2,w,h);
}
inline Gdiplus::Bitmap *ComposePicture(const wchar_t *basePath,const wchar_t *dated,int width,int height,
                                      int sheetWidth,int sheetHeight,const ImagePatch *areas,int count) {
    using namespace Gdiplus;
    Bitmap base(basePath,TRUE), sheet(dated,TRUE);
    if(base.GetWidth()!=(UINT)width || base.GetHeight()!=(UINT)height ||
       sheet.GetWidth()!=(UINT)sheetWidth || sheet.GetHeight()!=(UINT)sheetHeight) return nullptr;
    Bitmap *result=new Bitmap(width,height,PixelFormat24bppRGB);
    if(!result) return nullptr;
    bool ok;
    {
        Graphics paint(result);
        paint.SetCompositingMode(CompositingModeSourceCopy);
        paint.SetPixelOffsetMode(PixelOffsetModeHalf);
        paint.SetInterpolationMode(InterpolationModeNearestNeighbor);
        ok=paint.DrawImage(&base,Rect(0,0,width,height),0,0,width,height,UnitPixel)==Ok;
        for(int i=0;i<count && ok;i++) {
            const ImagePatch &r=areas[i];
            paint.SetInterpolationMode(r.sw==r.w && r.sh==r.h?InterpolationModeNearestNeighbor:InterpolationModeHighQualityBicubic);
            ok=paint.DrawImage(&sheet,Rect(r.x,r.y,r.w,r.h),r.sx,r.sy,r.sw,r.sh,UnitPixel)==Ok;
        }
    }
    if(!ok) {delete result;return nullptr;}
    return result;
}
inline int LockScene(const wchar_t *day) {
    return SceneForDate(StrToIntW(day),StrToIntW(day+5),StrToIntW(day+8));
}
inline Gdiplus::Bitmap *LockPicture(const wchar_t *day,int aspect) {
    int scene=LockScene(day);
    if(scene<0) return nullptr;
    wchar_t base[MAX_PATH],tiles[MAX_PATH],stem[12];
    wsprintfW(stem,L"%d-%d",scene,aspect);
    if(!ArtFile(base,L"scenes",stem) || !ArtFile(tiles,L"lock",day)) return nullptr;
    return ComposePicture(base,tiles,3200,aspect?2000:1800,LockSheetWidth,LockSheetHeight,LockAreas[scene][aspect],LockPatchCount);
}
inline bool DrawLockScene(Gdiplus::Graphics &g,Gdiplus::Rect bounds,Gdiplus::Bitmap &original,int scene,int aspect) {
    using namespace Gdiplus;
    if(scene<0 || bounds.Width<1 || bounds.Height<1) return false;
    LockFrameLayout layout=LockLayout(bounds.Width,bounds.Height,aspect);
    GraphicsState state=g.Save();
    g.SetPixelOffsetMode(PixelOffsetModeHalf);g.SetInterpolationMode(InterpolationModeNearestNeighbor);
    ImageAttributes edges;edges.SetWrapMode(WrapModeTileFlipXY);
    bool ok=true;
    for(int i=0;i<4 && ok;i++) {
        LockRect r=layout.edge[i];
        if(!r.w || !r.h) continue;
        int length=i<2?r.h:r.w;
        int w=i<2?1:length,h=i<2?length:1;
        Bitmap strip(w,h,PixelFormat24bppRGB);
        for(int k=0;k<length && ok;k++) {
            unsigned char c[3];LockBandColor(LockEdgeColors[scene][aspect][i],k,length,c);
            ok=strip.SetPixel(i<2?0:k,i<2?k:0,Color(255,c[0],c[1],c[2]))==Ok;
        }
        if(ok) ok=g.DrawImage(&strip,Rect(bounds.X+r.x,bounds.Y+r.y,r.w,r.h),0,0,w,h,UnitPixel,&edges)==Ok;
    }
    LockRect r=layout.scene;
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    if(ok) ok=g.DrawImage(&original,Rect(bounds.X+r.x,bounds.Y+r.y,r.w,r.h),0,0,
                          original.GetWidth(),original.GetHeight(),UnitPixel,&edges)==Ok;
    g.Restore(state);return ok;
}
inline bool SaveLockJPEG(Gdiplus::Bitmap &original,const wchar_t *dest,bool legacy,int w,int h,int scene,int aspect) {
    using namespace Gdiplus;
    if(w<=0 || h<=0) return false;
    const int limit=legacy?1920:3840;
    const int longest=w>h?w:h;
    int width=longest>limit?MulDiv(w,limit,longest):w, height=longest>limit?MulDiv(h,limit,longest):h;
    const CLSID jpeg={0x557cf401,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    const GUID qualityId={0x1d5be4b5,0xfa4a,0x452d,{0x9c,0xdd,0x5d,0xb3,0x51,0x05,0xe7,0xeb}};
    for(int pass=0;pass<3;pass++,width=width*3/4,height=height*3/4) {
        Bitmap canvas(width,height,PixelFormat24bppRGB);
        {
            Graphics g(&canvas);
            if(!DrawLockScene(g,Rect(0,0,width,height),original,scene,aspect)) return false;
        }
        for(ULONG quality=90;quality>=45;quality-=15) {
            EncoderParameters params={};
            params.Count=1; params.Parameter[0].Guid=qualityId; params.Parameter[0].NumberOfValues=1;
            params.Parameter[0].Type=EncoderParameterValueTypeLong; params.Parameter[0].Value=&quality;
            if(canvas.Save(dest,&jpeg,&params)!=Ok) return false;
            WIN32_FILE_ATTRIBUTE_DATA file={};
            if(!GetFileAttributesExW(dest,GetFileExInfoStandard,&file)) return false;
            if(!legacy || (!file.nFileSizeHigh && file.nFileSizeLow<245*1024)) return true;
            DeleteFileW(dest);
        }
    }
    return false;
}
inline bool LockJPEG(const wchar_t *day,const wchar_t *dest,bool legacy) {
    int w=GetSystemMetrics(SM_CXSCREEN), h=GetSystemMetrics(SM_CYSCREEN);
    int aspect=LockAspect(w,h);
    Gdiplus::Bitmap *frame=LockPicture(day,aspect);
    if(!frame) return false;
    bool ok=SaveLockJPEG(*frame,dest,legacy,w,h,LockScene(day),aspect);
    delete frame;
    return ok;
}
