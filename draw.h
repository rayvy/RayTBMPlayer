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
int extra(){return prefs.spectrum?31:0;}
int waveTop(){return height-std::min(height/2,px(13));}
bool dragging=false;
int dragMs=0,pointX=-1;
int seekAt(int x){return MulDiv(std::clamp(x-px(33),0,px(169)),duration,px(169));}
int hit(int x,int y){
    if(x<px(208+extra()))return x>=px(31) && x<=px(205) && y>=waveTop() && duration>0?3:4;
    return std::clamp((x-px(208+extra()))*3/px(108),0,2);
}
Str clockText(int ms){
    int s=ms/1000;
    return std::to_wstring(s/60)+(s%60<10?L":0":L":")+std::to_wstring(s%60);
}
DWORD rgba(COLORREF c,int a){
    return (DWORD(a)<<24)|((GetRValue(c)*a/255)<<16)|((GetGValue(c)*a/255)<<8)|(GetBValue(c)*a/255);
}
int amplitude(int col,int span,int h){
    if(!preview.ready)return 1;
    int from=col*512/span,to=std::min(512,std::max(from+1,(col+1)*512/span)),sum=0;
    for(int j=from;j<to;j++)sum+=preview.wave[j];
    return std::max(1,int(std::round(h*sum/(255.*(to-from)))));
}
std::array<float,5> highlight{};
void draw(HWND w){
    if(!IsWindowVisible(w) || width<1 || height<1)return;
    HDC screen=GetDC(nullptr),dc=CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader={sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB};
    DWORD* pixels=nullptr;
    auto bitmap=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,(void**)&pixels,nullptr,0);
    if(!bitmap){DeleteDC(dc);ReleaseDC(nullptr,screen);return;}
    auto old=SelectObject(dc,bitmap);
    std::fill_n(pixels,width*height,0);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));
    auto label=[&](LPCWSTR text,int x,int y,int right,int bottom,int size,bool icon){
        HFONT font=CreateFont(-px(size),0,0,0,icon?400:500,0,0,0,DEFAULT_CHARSET,
            0,0,ANTIALIASED_QUALITY,0,icon?L"Segoe Fluent Icons":L"Segoe UI Variable Text");
        auto prev=SelectObject(dc,font);
        RECT r{px(x),y,px(right),bottom};
        DrawText(dc,text,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX|(icon?DT_CENTER:0));
        SelectObject(dc,prev);DeleteObject(font);
    };
    if(preview.art.pixels.empty())label(L"\uEC4F",0,0,28,height,16,true);
    Str caption=dragging?clockText(dragMs)+L"   /   "+clockText(duration):
        hover==3?clockText(seekAt(pointX))+L"   /   "+clockText(duration):title;
    label(caption.c_str(),33,0,202,duration?waveTop():height,13,false);
    LPCWSTR icons[]={L"\uE892",state==2?L"\uE769":L"\uE768",L"\uE893"};
    for(int i=0;i<3;i++)label(icons[i],208+extra()+36*i,0,244+extra()+36*i,height,i==1?16:13,true);
    GdiFlush();
    int side=std::min(px(26),height-2),radius=px(4);
    for(int y=0;y<height;y++)for(int x=0;x<width;x++){
        DWORD& pixel=pixels[y*width+x];
        int alpha=pixel&255;
        int area=x<px(208+extra())?4:hit(x,y);
        COLORREF c=x<px(28)?theme.accent:theme.ink;
        int u=x-(px(28)-side)/2,v=y-(height-side)/2;
        if(u>=0 && u<side && v>=0 && v<side && !preview.art.pixels.empty()){
            int mx=std::max(0,radius-std::min(u,side-1-u)),my=std::max(0,radius-std::min(v,side-1-v));
            if(mx*mx+my*my<=radius*radius){
                int n=Artwork::side;
                pixel=preview.art.pixels[(v*n/side)*n+u*n/side];continue;
            }
        }
        if(!alpha && highlight[area]>.01f){
            int dx=area==4?std::max(0,abs(x-px(103))-px(95)):std::max(0,abs(x-px(226+extra()+36*area))-px(10));
            int dy=std::max(0,abs(y-height/2)-(height/2-px(7)));
            if(dx*dx+dy*dy<=px(5)*px(5)){alpha=int(24*highlight[area]);c=theme.ink;}
        }
        pixel=rgba(c,std::max(1,alpha));
    }
    if(duration){
        int span=px(169),available=height-waveTop()-2,mid=waveTop()+available/2;
        int fill=MulDiv(span,std::clamp(dragging?dragMs:pos,0,duration),duration);
        for(int x=0;x<span;x++){
            int h=amplitude(x,span,available);
            int y0=mid-h/2,y1=y0+h;
            bool mark=abs(x-fill)<px(1) || (hover==3 && x==pointX-px(33));
            if(mark){y0=waveTop();y1=height-1;}
            DWORD color=rgba(x<fill?theme.accent:theme.ink,mark?255:x<fill?245:138);
            for(int y=y0;y<y1;y++)pixels[y*width+px(33)+x]=color;
        }
    }
    if(prefs.spectrum){
        for(int i=0;i<Meter::bands;i++){
            int h=std::min(height,px(2)+int((height-px(8))*(state==2?audio.meter.values[i]:0)));
            for(int x=px(210+4*i);x<px(212+4*i);x++)
                for(int y=(height-h)/2;y<(height-h)/2+h;y++)pixels[y*width+x]=rgba(theme.accent,state==2?245:115);
        }
    }
    RECT r;GetWindowRect(w,&r);
    POINT at{r.left,r.top},zero{};SIZE sz{width,height};
    BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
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
    width=px(316+extra());height=std::min(px(44),int(r.bottom-r.top)-px(2));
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
