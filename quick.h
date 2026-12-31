#pragma once
#include "quickkey.h"
namespace Quick {
inline HWND popup=nullptr,input=nullptr,results=nullptr;
inline std::vector<fs::path> matches;
inline std::vector<std::pair<Str,fs::path>> index;
inline Str lower(Str s){
    if(!s.empty())CharLowerBuff(s.data(),DWORD(s.size()));
    return s;
}
inline void build(){
    index.clear();index.reserve(library.size());
    for(auto& file:library){
        auto t=analysis.get(file);
        index.emplace_back(lower(t.artist+L" "+t.title+L" "+file.filename().wstring()),file);
    }
}
inline void filter(Str query){
    matches.clear();
    std::vector<Str> words;
    size_t i=0;
    query=lower(query);
    while((i=query.find_first_not_of(L" \t",i))!=Str::npos){
        auto end=query.find_first_of(L" \t",i);
        words.push_back(query.substr(i,end-i));
        i=end;
    }
    for(auto& [key,file]:index){
        bool found=true;
        for(auto& word:words)if(key.find(word)==Str::npos){found=false;break;}
        if(found)matches.push_back(file);
    }
}
inline void reload(){
    filter(textOf(input));
    SendMessage(results,LB_SETCOUNT,matches.size(),0);
    SendMessage(results,LB_SETTOPINDEX,0,0);
    if(!matches.empty())SendMessage(results,LB_SETCURSEL,0,0);
    InvalidateRect(results,nullptr,TRUE);InvalidateRect(popup,nullptr,FALSE);
}
inline void selectAllQueue(const fs::path& file){
    active.clear();playingList.clear();
    queue=library;
    if(prefs.shuffle)orderQueue(file);
}
inline void accept(){
    int i=int(SendMessage(results,LB_GETCURSEL,0,0));
    if(i<0 || i>=int(matches.size()))return;
    auto file=matches[i];
    ShowWindow(popup,SW_HIDE);
    selectAllQueue(file);
    play(file);
}
inline bool key(MSG& m){
    if(!popup || !IsWindowVisible(popup) || m.message!=WM_KEYDOWN ||
       (m.hwnd!=input && m.hwnd!=results && m.hwnd!=popup))return false;
    if(m.wParam==VK_ESCAPE){ShowWindow(popup,SW_HIDE);return true;}
    if(m.wParam==VK_RETURN){accept();return true;}
    if(m.wParam==VK_UP || m.wParam==VK_DOWN){
        int n=int(matches.size()),i=int(SendMessage(results,LB_GETCURSEL,0,0));
        if(n)SendMessage(results,LB_SETCURSEL,std::clamp(i+(m.wParam==VK_UP?-1:1),0,n-1),0);
        return true;
    }
    return false;
}
inline HFONT face=nullptr,detail=nullptr,symbol=nullptr;
inline WNDPROC oldInput=nullptr;
inline LRESULT CALLBACK edit(HWND h,UINT m,WPARAM w,LPARAM l){
    auto rc=CallWindowProc(oldInput,h,m,w,l);
    if(m==WM_PAINT && !GetWindowTextLength(h)){
        HDC dc=GetDC(h);RECT r;GetClientRect(h,&r);r.left+=px(4);
        text(dc,L"Найти трек в ALL",face,theme.subtle,r);
        ReleaseDC(h,dc);
    }
    return rc;
}
inline LRESULT CALLBACK handler(HWND h,UINT m,WPARAM w,LPARAM l){
    switch(m){
    case WM_CLOSE:ShowWindow(h,SW_HIDE);return 0;
    case WM_ACTIVATE:if(LOWORD(w)==WA_INACTIVE)ShowWindow(h,SW_HIDE);return 0;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps;auto dc=BeginPaint(h,&ps);
        FillRect(dc,&ps.rcPaint,bg);
        text(dc,L"\uE721",symbol,theme.accent,rect(10,10,48,50),DT_CENTER);
        box(dc,rect(15,54,485,56),theme.accent,1);
        text(dc,matches.empty()?L"Ничего не найдено":L"ALL   ·   "+std::to_wstring(matches.size()),detail,theme.subtle,rect(18,311,210,345));
        text(dc,L"↑ ↓  Выбрать     Enter  Играть     Esc  Закрыть",detail,theme.subtle,rect(170,311,482,345),DT_RIGHT);
        EndPaint(h,&ps);return 0;
    }
    case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:
        SetTextColor((HDC)w,theme.ink);SetBkColor((HDC)w,theme.surface);return (LRESULT)bg;
    case WM_MEASUREITEM:((MEASUREITEMSTRUCT*)l)->itemHeight=px(40);return TRUE;
    case WM_DRAWITEM:{
        auto& d=*(DRAWITEMSTRUCT*)l;auto r=d.rcItem;auto dc=d.hDC;
        FillRect(dc,&r,bg);
        if(d.itemID>=matches.size())return TRUE;
        auto& file=matches[d.itemID];auto t=analysis.get(file);
        bool selected=d.itemState&ODS_SELECTED;
        if(selected){
            box(dc,r,mix(theme.accent,theme.surface,15));
            text(dc,L"\uE768",symbol,theme.accent,{r.right-px(36),r.top,r.right,r.bottom},DT_CENTER);
        }
        bool metadata=prefs.metadata&&!t.title.empty();
        text(dc,metadata?t.title:file.stem().wstring(),face,theme.ink,
             {r.left+px(11),r.top,r.right-px(40),r.top+px(22)});
        auto sub=metadata?t.artist:t.title;
        if(sub.empty())sub=file.filename().wstring();
        text(dc,sub,detail,theme.subtle,{r.left+px(11),r.top+px(21),r.right-px(40),r.bottom-px(2)});
        return TRUE;
    }
    case WM_COMMAND:
        if((HWND)l==input && HIWORD(w)==EN_CHANGE && results)reload();
        if((HWND)l==results && HIWORD(w)==LBN_DBLCLK)accept();
        return 0;
    }
    return DefWindowProc(h,m,w,l);
}
inline void show(bool foreground=true){
    if(popup && IsWindowVisible(popup)){ShowWindow(popup,SW_HIDE);return;}
    if(panel)ShowWindow(panel,SW_HIDE);
    if(!popup){
        WNDCLASS wc{};wc.lpfnWndProc=handler;wc.hInstance=GetModuleHandle(nullptr);
        wc.lpszClassName=L"RayQuick";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);RegisterClass(&wc);
        popup=CreateWindowEx(WS_EX_TOPMOST|WS_EX_TOOLWINDOW,wc.lpszClassName,L"RayTBMPlayer · ALL",
            WS_POPUP|WS_CLIPCHILDREN,0,0,px(500),px(346),widget,nullptr,wc.hInstance,nullptr);
        auto make=[](int height,LPCWSTR family){return CreateFont(-px(height),0,0,0,400,0,0,0,DEFAULT_CHARSET,
            0,0,CLEARTYPE_QUALITY,0,family);};
        face=make(15,L"Segoe UI Variable Text");detail=make(12,L"Segoe UI Variable Text");symbol=make(16,L"Segoe Fluent Icons");
        input=CreateWindow(L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,px(50),px(20),px(427),px(23),
            popup,(HMENU)1,wc.hInstance,nullptr);
        SendMessage(input,WM_SETFONT,(WPARAM)face,0);SendMessage(input,EM_SETLIMITTEXT,160,0);
        oldInput=(WNDPROC)SetWindowLongPtr(input,GWLP_WNDPROC,(LONG_PTR)edit);
        results=CreateWindow(L"LISTBOX",L"",WS_CHILD|WS_VISIBLE|WS_VSCROLL|LBS_NODATA|LBS_OWNERDRAWFIXED|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,
            px(12),px(66),px(476),px(240),popup,(HMENU)2,wc.hInstance,nullptr);
    }
    BOOL dark=!theme.light;int radius=2;
    DwmSetWindowAttribute(popup,20,&dark,sizeof dark);DwmSetWindowAttribute(popup,33,&radius,sizeof radius);
    SetWindowTheme(results,dark?L"DarkMode_Explorer":L"Explorer",nullptr);
    build();SetWindowText(input,L"");reload();
    RECT r;SystemParametersInfo(SPI_GETWORKAREA,0,&r,0);
    if(!foreground)return;
    SetWindowPos(popup,HWND_TOPMOST,(r.right+r.left-px(500))/2,r.top+(r.bottom-r.top-px(346))/3,
        0,0,SWP_SHOWWINDOW|SWP_NOSIZE);
    SetForegroundWindow(popup);SetFocus(input);
}
inline void close(){
    if(popup)DestroyWindow(popup);
    for(auto f:{face,detail,symbol})if(f)DeleteObject(f);
}
}
