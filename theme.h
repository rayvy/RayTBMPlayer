#include "badges.h"
void syncTheme(){
    Theme next=systemTheme();
    if(next==theme && bg)return;
    theme=next;
    if(bg)DeleteObject(bg);
    bg=CreateSolidBrush(theme.surface);
    if(panel){
        BOOL dark=!theme.light;int corner=2;
        DwmSetWindowAttribute(panel,20,&dark,sizeof dark);
        DwmSetWindowAttribute(panel,33,&corner,sizeof corner);
        SetWindowTheme(listbox,dark?L"DarkMode_Explorer":L"Explorer",nullptr);
        RedrawWindow(panel,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    draw(widget);
}
HFONT normal,smallFont,bold,icons;
void box(HDC dc,RECT r,COLORREF color,int radius=5){
    auto brush=SelectObject(dc,GetStockObject(DC_BRUSH)),pen=SelectObject(dc,GetStockObject(NULL_PEN));
    SetDCBrushColor(dc,color);
    RoundRect(dc,r.left,r.top,r.right,r.bottom,px(radius*2),px(radius*2));
    SelectObject(dc,brush);SelectObject(dc,pen);
}
void text(HDC dc,Str str,HFONT f,COLORREF c,RECT r,UINT align=DT_LEFT){
    auto old=SelectObject(dc,f);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,c);
    DrawText(dc,str.c_str(),-1,&r,DT_NOPREFIX|DT_END_ELLIPSIS|DT_SINGLELINE|DT_VCENTER|align);
    SelectObject(dc,old);
}
RECT rect(int l,int t,int r,int b){return {px(l),px(t),px(r),px(b)};}
void header(HDC dc){
    auto art=rect(16,14,80,78);
    box(dc,art,theme.control,6);
    if(preview.art.pixels.empty())text(dc,L"\uEC4F",icons,theme.accent,art,DT_CENTER);
    else{
        int n=Artwork::side;
        BITMAPINFO bi{};bi.bmiHeader={sizeof(BITMAPINFOHEADER),n,-n,1,32,BI_RGB};
        auto clip=CreateRoundRectRgn(art.left,art.top,art.right+1,art.bottom+1,px(12),px(12));
        int saved=SaveDC(dc);ExtSelectClipRgn(dc,clip,RGN_AND);
        SetStretchBltMode(dc,HALFTONE);SetBrushOrgEx(dc,0,0,nullptr);
        StretchDIBits(dc,art.left,art.top,px(64),px(64),0,0,n,n,preview.art.pixels.data(),&bi,DIB_RGB_COLORS,SRCCOPY);
        RestoreDC(dc,saved);DeleteObject(clip);
    }
    auto t=analysis.get(current);
    bool tags=prefs.metadata && !t.title.empty();
    Str main=current.empty()?name:(tags?t.title:current.stem().wstring());
    Str second=current.empty()?L"Music  ·  "+std::to_wstring(library.size()):tags&&!t.artist.empty()?t.artist:
        (playingList.empty()?L"Music":playingList);
    text(dc,main,bold,theme.ink,rect(94,10,492,33));
    text(dc,error.empty()?second:error,normal,theme.subtle,rect(94,32,492,51));
    if(duration){
        int span=px(303);
        int fill=MulDiv(span,dragging?dragMs:pos,duration);
        for(int x=0;x<span;x++){
            int h=amplitude(x,span,px(21)),y=px(66)-h/2;
            RECT line{px(94)+x,y,px(94)+x+1,y+h};
            SetDCBrushColor(dc,x<fill?theme.accent:mix(theme.subtle,theme.surface,62));
            FillRect(dc,&line,(HBRUSH)GetStockObject(DC_BRUSH));
        }
        text(dc,clockText(dragging?dragMs:pos)+L" / "+clockText(duration),smallFont,theme.subtle,rect(397,53,492,78),DT_RIGHT);
    }else text(dc,L"Выбери трек в списке",normal,theme.subtle,rect(94,52,412,77));
}
void paintPanel(HWND w){
    PAINTSTRUCT ps{};HDC out=BeginPaint(w,&ps);
    RECT r;GetClientRect(w,&r);
    HDC dc=CreateCompatibleDC(out);
    auto bmp=CreateCompatibleBitmap(out,r.right,r.bottom);auto old=SelectObject(dc,bmp);
    FillRect(dc,&r,bg);header(dc);
    box(dc,rect(16,134,300,166),theme.control);
    text(dc,L"\uE721",icons,theme.subtle,rect(20,134,48,166),DT_CENTER);
    if(GetFocus()==search)box(dc,rect(17,164,299,166),theme.accent,1);
    text(dc,L"\uE995",icons,theme.subtle,rect(15,listHeight+236,46,listHeight+270),DT_CENTER);
    box(dc,rect(16,listHeight+226,492,listHeight+227),theme.control,0);
    auto p=ps.rcPaint;
    BitBlt(out,p.left,p.top,p.right-p.left,p.bottom-p.top,dc,p.left,p.top,SRCCOPY);
    SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);EndPaint(w,&ps);
}
void paintItem(DRAWITEMSTRUCT& d){
    auto dc=d.hDC;
    RECT r=d.rcItem;
    FillRect(dc,&r,bg);
    int id=d.CtlID;
    bool selected=d.itemState&ODS_SELECTED;
    if(id==12){
        if(d.itemID>=rows.size())return;
        auto& p=rows[d.itemID];
        bool playing=p==current;
        auto rowBg=selected?mix(theme.ink,theme.surface,10):playing?theme.control:theme.surface;
        if(selected || playing){
            RECT item=r;item.bottom-=px(1);
            box(dc,item,rowBg);
            if(playing)box(dc,{r.left,r.top+px(8),r.left+px(3),r.bottom-px(8)},theme.accent,2);
        }
        auto tags=analysis.get(p);
        bool use=prefs.metadata && !tags.title.empty();
        Str label=use?tags.title:p.stem().wstring();
        Str sub=use?tags.artist:L"";
        if(sub.empty()){
            sub=p.extension().wstring().substr(1);
            CharUpperBuff(sub.data(),DWORD(sub.size()));
        }
        text(dc,label,font,playing?theme.accent:theme.ink,{r.left+px(10),r.top+px(1),r.right-px(157),r.top+px(21)});
        text(dc,sub,smallFont,theme.subtle,{r.left+px(10),r.top+px(19),r.right-px(157),r.bottom-px(1)});
        auto key=p.lexically_relative(root).wstring();
        for(int j=0;j<5;j++){
            bool on=lists[tabs[j+1]].contains(key);
            LONG left=r.right-px(151)+px(30*j);
            RECT icon{left+px(2),r.top+px(6),left+px(28),r.bottom-px(6)};
            auto tile=on?mix(badges::color(j+1),rowBg,14):rowBg;
            if(on)box(dc,icon,tile,6);
            badges::paint(dc,icon,j+1,on,tile);
        }
        return;
    }
    if(id>=30 && id<36){
        int j=id-30;
        bool activeTab=j==tabIndex();
        auto color=j?badges::color(j):theme.accent;
        RECT icon=r;icon.right=icon.left+px(22);
        RECT label=r;label.left+=px(23);
        if(j)badges::paint(dc,icon,j,activeTab,theme.surface);
        else text(dc,L"\uE8F1",icons,color,icon,DT_CENTER);
        text(dc,tabs[j],font,activeTab?theme.ink:theme.subtle,label);
        if(activeTab)box(dc,{r.left+px(3),r.bottom-px(3),r.right-px(7),r.bottom},color,2);
        return;
    }
    bool preset=id>=20 && id<26;
    bool checked=(preset && prefs.volume==id-20) || (id==18 && prefs.metadata) ||
        (id==19 && prefs.spectrum) || (id==11 && prefs.shuffle) || (id==14 && prefs.repeat);
    COLORREF fill=checked && preset?theme.accent:checked?mix(theme.accent,theme.surface,17):theme.control;
    POINT cursor;GetCursorPos(&cursor);ScreenToClient(d.hwndItem,&cursor);
    if(selected || PtInRect(&r,cursor))fill=mix(theme.ink,fill,selected?14:6);
    box(dc,r,fill);
    auto c=checked?(preset?theme.surface:theme.accent):theme.ink;
    if(id==17){
        auto a=r;a.left+=px(10);a.right-=px(26);
        text(dc,prefs.newest?L"Сначала новые":L"Сначала старые",font,c,a);
        a=r;a.left=r.right-px(29);
        text(dc,prefs.newest?L"\uE74B":L"\uE74A",icons,theme.subtle,a,DT_CENTER);
    }else if(id==15 || id==11 || id==14 || id==16){
        LPCWSTR glyph=id==15?L"\uE72C":id==11?L"\uE8B1":id==14?(prefs.repeat==1?L"\uE8ED":L"\uE8EE"):L"\uE768";
        text(dc,glyph,icons,id==16?theme.accent:c,r,DT_CENTER);
        if(checked)box(dc,{r.right/2-px(7),r.bottom-px(4),r.right/2+px(7),r.bottom-px(1)},theme.accent,1);
    }else{
        Str s=id==18?(prefs.metadata?L"Метаданные":L"Имя файла"):textOf(d.hwndItem);
        if(id==19)s=prefs.spectrum?L"Спектр  ✓":L"Спектр";
        text(dc,s,font,c,r,DT_CENTER);
    }
}
