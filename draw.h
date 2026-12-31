#pragma once
#include <dwmapi.h>
#include <uxtheme.h>
struct Theme {
    bool light=false;
    COLORREF ink=0,subtle=0,accent=0,surface=0,control=0;
    bool operator==(const Theme&)const=default;
};
Theme theme;
COLORREF mix(COLORREF a,COLORREF b,int pct){
    auto channel=[&](int x,int y){return (x*pct+y*(100-pct))/100;};
    return RGB(channel(GetRValue(a),GetRValue(b)),channel(GetGValue(a),GetGValue(b)),channel(GetBValue(a),GetBValue(b)));
}
Theme systemTheme(){
    DWORD light=1,len=4;
    RegGetValue(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"SystemUsesLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&len);
    Theme t;
    t.light=light;
    t.ink=light?RGB(25,25,25):RGB(250,250,250);
    t.surface=light?RGB(247,247,247):RGB(35,35,35);
    t.control=mix(t.ink,t.surface,7);
    t.subtle=mix(t.ink,t.surface,73);
    DWORD palette[8]{};len=sizeof palette;
    if(!RegGetValue(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent",
        L"AccentPalette",RRF_RT_REG_BINARY,nullptr,palette,&len) && len>=24)
        t.accent=palette[light?5:1]&0xffffff;
    else t.accent=GetSysColor(COLOR_HIGHLIGHT);
    HIGHCONTRAST hc{sizeof(hc)};
    if(SystemParametersInfo(SPI_GETHIGHCONTRAST,sizeof hc,&hc,0) && (hc.dwFlags&HCF_HIGHCONTRASTON)){
        t.ink=t.subtle=GetSysColor(COLOR_WINDOWTEXT);
        t.surface=t.control=GetSysColor(COLOR_WINDOW);
        t.accent=GetSysColor(COLOR_HIGHLIGHT);
    }
    return t;
}
int hit(int x,int y){
    if(x<px(208))return y>=height-px(6) && duration>0?3:4;
    return std::min(2,(x-px(208))*3/px(108));
}
void draw(HWND w){
    if(!IsWindowVisible(w))return;
    HDC screen=GetDC(nullptr),dc=CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader={sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB};
    DWORD* pixels=nullptr;
    auto bitmap=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,(void**)&pixels,nullptr,0);
    if(!bitmap){DeleteDC(dc);ReleaseDC(nullptr,screen);return;}
    auto old=SelectObject(dc,bitmap);
    std::fill_n(pixels,width*height,0);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,RGB(255,255,255));
    auto label=[&](LPCWSTR text,int x,int y,int right,int bottom,int size,bool icon){
        HFONT font=CreateFont(-px(size),0,0,0,icon?400:500,0,0,0,DEFAULT_CHARSET,
            0,0,ANTIALIASED_QUALITY,0,icon?L"Segoe Fluent Icons":L"Segoe UI Variable Text");
        auto prev=SelectObject(dc,font);
        RECT r{px(x),y,px(right),bottom};
        DrawText(dc,text,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX|(icon?DT_CENTER:0));
        SelectObject(dc,prev);DeleteObject(font);
    };
    bool small=height<px(36);
    label(L"\uEC4F",0,0,28,height,16,true);
    label(title.c_str(),33,0,202,small?height:height/2+1,13,false);
    if(!small)label(artist.c_str(),33,height/2,202,height-1,11,false);
    LPCWSTR icons[]={L"\uE892",state==2?L"\uE769":L"\uE768",L"\uE893"};
    for(int i=0;i<3;i++)label(icons[i],208+36*i,0,244+36*i,height,i==1?16:13,true);
    GdiFlush();
    int fill=duration>0?MulDiv(px(169),std::clamp(pos,0,duration),duration):0;
    for(int y=0;y<height;y++)for(int x=0;x<width;x++){
        DWORD& pixel=pixels[y*width+x];
        int alpha=pixel&255;
        int area=x<px(208)?4:std::min(2,(x-px(208))*3/px(108));
        COLORREF c=x<px(28)?theme.accent:(!small && y>=height/2 && area==4?theme.subtle:theme.ink);
        if(duration>0 && x>=px(33) && x<px(202) && y>=height-px(hover==3?3:2)){
            c=theme.accent;alpha=x<px(33)+fill?255:58;
        }else if(area==hover && !alpha){
            int dx=area==4?std::max(0,abs(x-px(103))-px(89)):abs(x-px(226+36*area));
            int dy=abs(y-height/2);
            int radius=std::min(px(15),height/2);
            if(dx*dx+dy*dy<radius*radius){alpha=24;c=theme.ink;}
        }
        alpha=std::max(alpha,1);
        pixel=(DWORD(alpha)<<24)|((GetRValue(c)*alpha/255)<<16)|((GetGValue(c)*alpha/255)<<8)|(GetBValue(c)*alpha/255);
    }
    RECT r;GetWindowRect(w,&r);
    POINT at{r.left,r.top},zero{};
    SIZE sz{width,height};BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
    UpdateLayeredWindow(w,screen,&at,&sz,dc,&zero,0,&blend,ULW_ALPHA);
    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);ReleaseDC(nullptr,screen);
}
void refresh(HWND w){
    HWND bar=FindWindow(L"Shell_TrayWnd",nullptr);
    RECT r{};
    if(!bar || !IsWindowVisible(bar) || !GetWindowRect(bar,&r)){
        if(IsWindowVisible(w))ShowWindow(w,SW_HIDE);
        return;
    }
    scale=GetDpiForWindow(bar)/96.;
    if(r.right-r.left<px(320) || r.bottom-r.top<px(16) || r.top>=GetSystemMetrics(SM_CYSCREEN)-2){
        if(IsWindowVisible(w))ShowWindow(w,SW_HIDE);
        return;
    }
    width=px(316);height=std::min(px(44),int(r.bottom-r.top)-px(2));
    int left=r.left+px(8),top=r.top+(r.bottom-r.top-height)/2;
    RECT prev;GetWindowRect(w,&prev);
    constexpr UINT flags=SWP_NOACTIVATE|SWP_NOOWNERZORDER;
    // Follow Explorer's z-order. A fullscreen app may be above both windows.
    auto topmost=[](HWND h){return (GetWindowLongPtr(h,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0;};
    bool pinned=topmost(bar);
    if(topmost(w)!=pinned)
        SetWindowPos(w,pinned?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,flags|SWP_NOMOVE|SWP_NOSIZE);
    HWND above=GetWindow(bar,GW_HWNDPREV);
    if(!IsWindowVisible(w)||above!=w||prev.left!=left||prev.top!=top||
        prev.right-left!=width||prev.bottom-top!=height){
        HWND after=above;
        if(!above || topmost(above)!=pinned)after=pinned?HWND_TOPMOST:HWND_TOP;
        UINT order=above==w?SWP_NOZORDER:0;
        SetWindowPos(w,after,left,top,width,height,flags|SWP_SHOWWINDOW|order);
    }
    draw(w);
}
