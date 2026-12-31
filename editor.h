#pragma once
#include <commdlg.h>
#include <memory>

namespace Editor {
constexpr LPCWSTR labels[]{L"Название",L"Исполнитель",L"Альбом",L"Жанр",L"Год",L"№ трека"};
constexpr int x[]{159,159,16,16,247,356},y[]{48,112,191,255,255,255},wide[]{293,293,436,220,98,96};
inline HWND win=nullptr,fields[6]{},buttons[4]{};
inline HFONT body=nullptr,subtitle=nullptr,heading=nullptr;
inline Artwork art;
inline Metadata::Record initial,working;
inline fs::path track;
inline Stamp opened;
inline Str status;
inline bool busy=false,failed=false;
inline std::unique_ptr<Metadata::Change> change;
inline std::thread worker;
inline Str problem;
inline void setStatus(Str s,bool bad=false){
    status=std::move(s);failed=bad;InvalidateRect(win,nullptr,FALSE);
}
inline void wait(bool enabled){
    busy=enabled;
    for(HWND field:fields)EnableWindow(field,!busy);
    for(HWND button:buttons)EnableWindow(button,!busy);
}
inline void choose(){
    wchar_t path[32768]{};
    OPENFILENAME dialog{sizeof(dialog)};
    dialog.hwndOwner=win;dialog.lpstrFile=path;dialog.nMaxFile=32768;
    dialog.lpstrFilter=L"Обложки (*.jpg, *.jpeg, *.png)\0*.jpg;*.jpeg;*.png\0\0";
    dialog.lpstrTitle=L"Обложка трека";dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    if(!GetOpenFileName(&dialog))return;
    std::ifstream in(fs::path(path),std::ios::binary|std::ios::ate);
    auto n=in.tellg();
    if(n<=0 || n>16*1024*1024){setStatus(L"Выбери PNG или JPEG до 16 МБ.",true);return;}
    Metadata::Bytes data;data.resize(unsigned(n));
    Artwork next;
    if(!in.seekg(0).read(data.data(),n) || !Metadata::mime(data) || !thumbnail(data,next)){
        setStatus(L"Не удалось прочитать изображение.",true);return;
    }
    working.image=data;art=std::move(next);setStatus(L"Новая обложка выбрана.");
}
inline void saveChanges(){
    if(busy)return;
    for(int i=0;i<6;i++)working.fields[i]=textOf(fields[i]);
    if(working.fields==initial.fields && working.image==initial.image){ShowWindow(win,SW_HIDE);return;}
    if(working.fields[4]!=initial.fields[4] && !working.fields[4].empty() &&
        (working.fields[4].size()!=4 || working.fields[4].find_first_not_of(L"0123456789")!=Str::npos)){
        setStatus(L"Год указывается четырьмя цифрами.",true);SetFocus(fields[4]);return;
    }
    if(working.fields[5]!=initial.fields[5] && !working.fields[5].empty() &&
        (working.fields[5].size()>5 || working.fields[5].find_first_not_of(L"0123456789")!=Str::npos ||
        _wtoi(working.fields[5].c_str())<1 || _wtoi(working.fields[5].c_str())>65535)){
        setStatus(L"Введи номер трека от 1 до 65535.",true);SetFocus(fields[5]);return;
    }
    change=std::make_unique<Metadata::Change>();
    change->root=root;change->file=track;change->original=opened;
    change->before=initial;change->after=working;
    if(track==current && !Metadata::localOnly(track))analysis.select({});
    wait(true);setStatus(L"Проверка и сохранение…");
    worker=std::thread([]{
        CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        problem=change->prepare(store.parent_path()/L"Backups");
        CoUninitialize();
        PostMessage(win,WM_APP+37,0,0);
    });
}
inline void finish(){
    if(!worker.joinable())return;
    worker.join();
    if(problem.empty()){
        bool live=track==current,local=Metadata::localOnly(track);
        bool resume=live && audio.out && !local;
        auto cursor=audio.pos;bool paused=audio.paused;
        if(live && !local)analysis.select({});
        if(resume)audio.close();
        bool saved=change->commit();
        if(!saved)problem=L"Не удалось заменить файл. Возможно, он занят.";
        if(saved){
            auto stamp=timestamp(track);dates[track]=stamp;
            {
                std::lock_guard guard(analysis.lock);
                analysis.tags[track]={working.fields[0],working.fields[1]};
                analysis.keys[track]={std::hash<Str>{}(track.native()),stamp.time,stamp.size};
            }
            analysis.cacheTags();analysis.dirty=true;
            sortByDate(library);
            if(!prefs.shuffle)sortByDate(queue);
            if(panel)refill();
        }
        if(resume){
            if(audio.open(track)){
                if(cursor>0)audio.seek(cursor);
                if(paused)audio.toggle();
            }else{audio.close();error=L"Не удалось возобновить воспроизведение";}
        }
        if(live){
            if(saved)preview.art=art;
            analysis.select(track);updatePump();
        }
    }
    if(!problem.empty() && track==current)analysis.select(track);
    change.reset();wait(false);
    if(!problem.empty())setStatus(problem,true);
    else ShowWindow(win,SW_HIDE);
}
inline void paint(HWND h){
    PAINTSTRUCT ps{};auto dc=BeginPaint(h,&ps);
    FillRect(dc,&ps.rcPaint,bg);
    text(dc,L"Теги трека",heading,theme.ink,rect(16,7,156,39));
    text(dc,track.filename().wstring(),subtitle,theme.subtle,rect(158,10,451,38),DT_RIGHT);
    auto tile=rect(16,48,143,175);
    box(dc,tile,theme.control,7);
    if(art.pixels.empty())text(dc,L"Нет обложки",body,theme.subtle,tile,DT_CENTER);
    else{
        constexpr int n=Artwork::side;
        BITMAPINFO bi{};bi.bmiHeader={sizeof(BITMAPINFOHEADER),n,-n,1,32,BI_RGB};
        SetStretchBltMode(dc,HALFTONE);SetBrushOrgEx(dc,0,0,nullptr);
        StretchDIBits(dc,tile.left,tile.top,tile.right-tile.left,tile.bottom-tile.top,0,0,n,n,
            art.pixels.data(),&bi,DIB_RGB_COLORS,SRCCOPY);
    }
    for(int i=0;i<6;i++){
        int l=x[i],t=y[i],r=l+wide[i];
        text(dc,labels[i],subtitle,theme.subtle,rect(l,t,r,t+18));
        box(dc,rect(l,t+21,r,t+54),theme.control);
        if(GetFocus()==fields[i])box(dc,rect(l+1,t+52,r-1,t+54),theme.accent,1);
    }
    auto hint=Metadata::localOnly(track)?L"AAC  ·  Изменения сохраняются только в плеере":L"Запись в файл  ·  С резервной копией оригинала";
    text(dc,status.empty()?Str(hint):status,subtitle,failed?RGB(238,105,94):theme.subtle,rect(16,317,452,346));
    EndPaint(h,&ps);
}
inline LRESULT CALLBACK proc(HWND h,UINT m,WPARAM wp,LPARAM lp){
    switch(m){
    case WM_CLOSE:if(!busy)ShowWindow(h,SW_HIDE);return 0;
    case WM_APP+37:finish();return 0;
    case WM_PAINT:paint(h);return 0;
    case WM_ERASEBKGND:return 1;
    case WM_CTLCOLOREDIT:{
        auto dc=(HDC)wp;
        SetTextColor(dc,theme.ink);SetBkColor(dc,theme.control);
        SetDCBrushColor(dc,theme.control);return (LRESULT)GetStockObject(DC_BRUSH);
    }
    case WM_DRAWITEM:{
        auto& d=*(DRAWITEMSTRUCT*)lp;auto r=d.rcItem;
        FillRect(d.hDC,&r,bg);
        bool primary=d.CtlID==23;
        auto c=primary?theme.accent:theme.control;
        if(d.itemState&ODS_SELECTED)c=mix(theme.ink,c,12);
        box(d.hDC,r,c);
        text(d.hDC,textOf(d.hwndItem),body,primary?theme.surface:theme.ink,r,DT_CENTER);
        if(d.itemState&ODS_FOCUS){InflateRect(&r,-3,-3);DrawFocusRect(d.hDC,&r);}
        return TRUE;
    }
    case WM_COMMAND:
        if(HIWORD(wp)==EN_SETFOCUS || HIWORD(wp)==EN_KILLFOCUS)InvalidateRect(h,nullptr,FALSE);
        if(busy)return 0;
        switch(LOWORD(wp)){
            case 20:choose();break;
            case 21:working.image.clear();art={};setStatus(L"Обложка будет удалена при сохранении.");break;
            case 22:ShowWindow(h,SW_HIDE);break;
            case 23:saveChanges();break;
        }
        return 0;
    }
    return DefWindowProc(h,m,wp,lp);
}
inline void create(){
    WNDCLASS wc{};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandle(nullptr);
    wc.lpszClassName=L"RayTrackEdit";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    RegisterClass(&wc);
    win=CreateWindowEx(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,wc.lpszClassName,L"Теги трека",
        WS_POPUP|WS_CLIPCHILDREN,0,0,px(468),px(398),widget,nullptr,wc.hInstance,nullptr);
    auto face=[](int n,int weight){return CreateFont(-px(n),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI Variable Text");};
    body=face(14,400);subtitle=face(12,400);heading=face(17,600);
    for(int i=0;i<6;i++){
        fields[i]=CreateWindow(L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,
            px(x[i]+8),px(y[i]+28),px(wide[i]-16),px(20),win,(HMENU)(INT_PTR)(10+i),wc.hInstance,nullptr);
        SendMessage(fields[i],WM_SETFONT,(WPARAM)body,0);
        SendMessage(fields[i],EM_SETLIMITTEXT,2048,0);
    }
    constexpr LPCWSTR names[]{L"Обложка…",L"Убрать",L"Отмена",L"Сохранить"};
    constexpr int left[]{16,127,239,340},widths[]{104,91,94,112};
    for(int i=0;i<4;i++)buttons[i]=CreateWindow(L"BUTTON",names[i],WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
        px(left[i]),px(350),px(widths[i]),px(32),win,(HMENU)(INT_PTR)(20+i),wc.hInstance,nullptr);
}
inline void openImpl(fs::path file,bool visible){
    if(file.empty() || !localTrack(root,file))return;
    if(!win)create();
    if(IsWindowVisible(win)){
        SetForegroundWindow(win);
        if(!busy && track!=file)setStatus(L"Заверши редактирование открытого трека.",true);
        return;
    }
    track=file;opened=timestamp(file);art={};initial={};
    BOOL dark=!theme.light;int rounded=2;
    DwmSetWindowAttribute(win,20,&dark,sizeof dark);DwmSetWindowAttribute(win,33,&rounded,sizeof rounded);
    bool valid=Metadata::read(file,initial);
    working=initial;thumbnail(working.image,art);
    for(int i=0;i<6;i++)SetWindowText(fields[i],initial.fields[i].c_str());
    EnableWindow(buttons[3],valid);
    setStatus(valid?L"":L"Не удалось прочитать теги.",!valid);
    if(!visible)return;
    RECT area;SystemParametersInfo(SPI_GETWORKAREA,0,&area,0);
    POINT point;GetCursorPos(&point);
    auto mon=MonitorFromPoint(point,MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    if(GetMonitorInfo(mon,&mi))area=mi.rcWork;
    int left=std::clamp(int(point.x)-px(75),int(area.left)+px(8),std::max(int(area.left)+px(8),int(area.right)-px(476)));
    int top=std::clamp(int(point.y)-px(190),int(area.top)+px(8),std::max(int(area.top)+px(8),int(area.bottom)-px(406)));
    SetWindowPos(win,HWND_TOPMOST,left,top,0,0,SWP_SHOWWINDOW|SWP_NOSIZE);
    SetForegroundWindow(win);SetFocus(fields[0]);SendMessage(fields[0],EM_SETSEL,0,-1);
}
inline void open(fs::path file){openImpl(file,true);}
inline bool key(MSG& m){
    if(!win || !IsWindowVisible(win) || (m.hwnd!=win && !IsChild(win,m.hwnd)))return false;
    if(m.message==WM_KEYDOWN){
        if(m.wParam==VK_ESCAPE){SendMessage(win,WM_CLOSE,0,0);return true;}
        if(m.wParam==VK_RETURN){
            int id=GetDlgCtrlID(GetFocus());
            if(id>=20 && id<=23)SendMessage(win,WM_COMMAND,id,0);
            else if(IsWindowEnabled(buttons[3]))saveChanges();
            return true;
        }
    }
    return IsDialogMessage(win,&m);
}
inline void stop(){
    if(worker.joinable())finish();
    if(win)DestroyWindow(win);
    for(auto f:{body,subtitle,heading})if(f)DeleteObject(f);
}
}
