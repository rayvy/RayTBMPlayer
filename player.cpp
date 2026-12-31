#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include "audio.h"
#include <set>
#include <map>
#include <cstring>
constexpr auto name=L"RayTBMPlayer";
Str title=name,artist;
int state=0,pos=0,duration=0,width=316,height=32,hover=-1;
double scale=1;
int px(int x){return int(x*scale+.5);}
#include "draw.h"

Audio audio;
fs::path root,store,current;
std::vector<fs::path> library,queue,rows;
std::map<Str,std::set<Str>> lists;
Str active,playingList,error;
HWND widget,panel,search,combo,listbox;
HFONT font;
HBRUSH bg;
constexpr auto all=L"Вся музыка";
constexpr auto fav=L"Избранное";

Str textOf(HWND w){
    Str s(GetWindowTextLength(w)+1,0);
    s.resize(GetWindowText(w,s.data(),int(s.size())));
    return s;
}
void save(){
    fs::path tmp=store; tmp+=L".tmp";
    std::ofstream file(tmp,std::ios::binary);
    auto line=[&](Str s){s+=L"\n";file.write((char*)s.data(),s.size()*2);};
    for(auto& [key,items]:lists){
        line(L"#"+key);
        for(auto& item:items)line(L">"+item);
    }
    file.close();
    if(!file || !MoveFileEx(tmp.c_str(),store.c_str(),MOVEFILE_REPLACE_EXISTING)) error=L"Не удалось сохранить";
}
void load(){
    lists[fav];
    std::ifstream file(store,std::ios::binary);
    Str key,s;
    wchar_t ch;
    while(file.read((char*)&ch,2)){
        if(ch!=10){s+=ch;continue;}
        if(s.starts_with(L"#")) key=s.substr(1);
        if(!key.empty()){
            lists[key];
            if(s.starts_with(L">"))lists[key].insert(s.substr(1));
        }
        s.clear();
    }
}
void scan(){
    library.clear();
    std::error_code ec;
    if(root.empty() || GetFileAttributes(root.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)return;
    fs::recursive_directory_iterator it(root,fs::directory_options::skip_permission_denied,ec),end;
    while(!ec && it!=end){
        auto p=it->path();
        if(GetFileAttributes(p.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)it.disable_recursion_pending();
        else if(localTrack(root,p))library.push_back(p);
        it.increment(ec);
    }
    std::sort(library.begin(),library.end());
}
void refill(){
    Str filter=textOf(search);
    rows.clear();
    SendMessage(listbox,WM_SETREDRAW,FALSE,0);
    SendMessage(listbox,LB_RESETCONTENT,0,0);
    for(auto& p:library){
        if(!active.empty() && !lists[active].contains(p.lexically_relative(root).native()))continue;
        auto s=p.stem().wstring();
        if(!filter.empty() && FindStringOrdinal(FIND_FROMSTART,s.c_str(),-1,filter.c_str(),-1,TRUE)<0)continue;
        SendMessage(listbox,LB_ADDSTRING,0,(LPARAM)s.c_str());
        if(p==current) SendMessage(listbox,LB_SETCURSEL,rows.size(),0);
        rows.push_back(p);
    }
    SendMessage(listbox,WM_SETREDRAW,TRUE,0);
    InvalidateRect(listbox,nullptr,TRUE);
}
void choices(){
    SendMessage(combo,CB_RESETCONTENT,0,0);
    SendMessage(combo,CB_ADDSTRING,0,(LPARAM)all);
    int index=0;
    for(auto& [k,v]:lists){
        int i=int(SendMessage(combo,CB_ADDSTRING,0,(LPARAM)k.c_str()));
        if(k==active)index=i;
    }
    SendMessage(combo,CB_SETCURSEL,index,0);
    refill();
}
void play(fs::path file){
    current=file;
    error.clear();
    audio.close();
    if(!localTrack(root,file) || !audio.open(file)){
        audio.close();
        error=L"Не удалось открыть трек";
    }
}
void advance(int step){
    if(queue.empty())queue=library;
    if(queue.empty())return;
    auto i=std::find(queue.begin(),queue.end(),current);
    int n=int(queue.size());
    int idx=i==queue.end()?(step<0?n-1:0):(int(i-queue.begin())+step+n)%n;
    play(queue[idx]);
}
void control(int id){
    if(id==1){
        if(audio.out) audio.toggle();
        else if(!current.empty())play(current);
        else advance(1);
    } else if(id==3)audio.close();
    else advance(id==0?-1:1);
}
void selected(){
    int i=int(SendMessage(listbox,LB_GETCURSEL,0,0));
    if(i<0 || i>=int(rows.size()))return;
    queue=rows;
    playingList=active;
    play(rows[i]);
}
void addMenu(){
    int i=int(SendMessage(listbox,LB_GETCURSEL,0,0));
    if(i<0 || i>=int(rows.size()))return;
    auto item=rows[i].lexically_relative(root).wstring();
    HMENU menu=CreatePopupMenu();
    unsigned id=0;
    for(auto& [k,v]:lists) AppendMenu(menu,MF_STRING|(v.contains(item)?MF_CHECKED:0),++id,k.c_str());
    POINT pt;
    GetCursorPos(&pt);
    int pick=TrackPopupMenu(menu,TPM_RETURNCMD,pt.x,pt.y,0,panel,nullptr);
    DestroyMenu(menu);
    if(!pick)return;
    auto& target=*std::next(lists.begin(),pick-1);
    auto& items=target.second;
    if(!items.erase(item))items.insert(item);
    save();
    refill();
    if(!playingList.empty() && playingList==target.first){
        queue.clear();
        for(auto& p:library)if(items.contains(p.lexically_relative(root).native()))queue.push_back(p);
        if(queue.empty()){audio.close();current.clear();playingList.clear();}
    }
}
#include "theme.h"
LRESULT CALLBACK fly(HWND w,UINT m,WPARAM wp,LPARAM lp){
    if(m==WM_ERASEBKGND){RECT r;GetClientRect(w,&r);FillRect((HDC)wp,&r,bg);return 1;}
    if(m==WM_DRAWITEM){paintItem(*(DRAWITEMSTRUCT*)lp);return TRUE;}
    if(m==WM_MEASUREITEM){((MEASUREITEMSTRUCT*)lp)->itemHeight=px(24);return TRUE;}
    if(m==WM_ACTIVATE && LOWORD(wp)==WA_INACTIVE){ShowWindow(w,SW_HIDE);return 0;}
    if(m==WM_CLOSE){ShowWindow(w,SW_HIDE);return 0;}
    if(m==WM_CTLCOLORLISTBOX || m==WM_CTLCOLOREDIT){
        SetTextColor((HDC)wp,theme.ink);
        SetBkColor((HDC)wp,theme.surface);
        return (LRESULT)bg;
    }
    if(m==WM_COMMAND){
        switch(LOWORD(wp)){
        case 10:if(HIWORD(wp)==EN_CHANGE && listbox)refill();break;
        case 11:if(HIWORD(wp)==CBN_SELCHANGE){
            active=textOf(combo); if(active==all)active.clear();
            SetWindowText(search,L"");refill();
        }break;
        case 12:if(HIWORD(wp)==LBN_DBLCLK)selected();break;
        case 13:{
            Str key=textOf(search);
            if(key.empty() || key==all){SetFocus(search);break;}
            lists[key];active=key;save();SetWindowText(search,L"");choices();
        }break;
        case 14:addMenu();break;
        case 15:scan();refill();break;
        case 16:selected();break;
        }
        return 0;
    }
    return DefWindowProc(w,m,wp,lp);
}
void showPanel(){
    RECT r;GetWindowRect(widget,&r);
    if(!panel){
        WNDCLASS wc{};
        wc.hInstance=GetModuleHandle(nullptr);wc.lpfnWndProc=fly;
        wc.lpszClassName=L"RayTBMPanel";
        wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
        wc.hbrBackground=nullptr;
        RegisterClass(&wc);
        panel=CreateWindowEx(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,wc.lpszClassName,L"",WS_POPUP,
            0,0,px(366),px(338),widget,nullptr,wc.hInstance,nullptr);
        font=CreateFont(-px(14),0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,5,0,L"Segoe UI");
        auto make=[&](LPCWSTR c,LPCWSTR t,int id,DWORD style,int x,int y,int dx,int dy){
            HWND h=CreateWindow(c,t,WS_VISIBLE|WS_CHILD|style|(id>=13?BS_OWNERDRAW:0),px(x),px(y),px(dx),px(dy),
                panel,(HMENU)(INT_PTR)id,wc.hInstance,nullptr);
            SendMessage(h,WM_SETFONT,(WPARAM)font,TRUE);
            return h;
        };
        combo=make(L"COMBOBOX",L"",11,CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_VSCROLL,10,10,244,200);
        make(L"BUTTON",L"Обновить",15,0,260,10,96,25);
        search=make(L"EDIT",L"",10,ES_AUTOHSCROLL|WS_BORDER,10,43,244,26);
        SendMessage(search,EM_SETLIMITTEXT,80,0);
        SendMessage(search,0x1501,TRUE,(LPARAM)L"Поиск или имя плейлиста");
        make(L"BUTTON",L"+ Плейлист",13,0,260,43,96,26);
        listbox=make(L"LISTBOX",L"",12,LBS_NOTIFY|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|WS_VSCROLL|LBS_NOINTEGRALHEIGHT,10,78,346,212);
        make(L"BUTTON",L"Играть",16,0,10,299,120,29);
        make(L"BUTTON",L"Добавить / убрать из списка",14,0,136,299,220,29);
    }
    if(bg){DeleteObject(bg);bg=nullptr;}syncTheme();choices();
    SetWindowPos(panel,HWND_TOPMOST,r.left,r.top-px(345),0,0,SWP_NOSIZE|SWP_SHOWWINDOW);
    SetForegroundWindow(panel);
    SetFocus(search);
}
void initMedia(HWND);
void updateMedia(const std::wstring&,int);
void stopMedia();
void bindKeys(){
    static DWORD mask=0;
    int keys[]={VK_MEDIA_PREV_TRACK,VK_MEDIA_PLAY_PAUSE,VK_MEDIA_NEXT_TRACK,VK_MEDIA_STOP};
    for(int i=0;i<4;i++)if(!(mask&(1<<i)) && RegisterHotKey(widget,i,MOD_NOREPEAT,keys[i]))mask|=1<<i;
    SetProp(widget,L"MediaKeys",(HANDLE)(UINT_PTR)mask);
}
LRESULT CALLBACK proc(HWND w,UINT m,WPARAM wp,LPARAM lp){
    int x=GET_X_LPARAM(lp),y=GET_Y_LPARAM(lp);
    switch(m){
    case WM_CLOSE: PostQuitMessage(0);return 0;
    case WM_PAINT:ValidateRect(w,nullptr);draw(w);return 0;
    case WM_THEMECHANGED:case WM_SETTINGCHANGE:case WM_DWMCOLORIZATIONCOLORCHANGED:
        syncTheme();return 0;
    case WM_MOUSEMOVE:{
        TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,w,0};TrackMouseEvent(&t);
        hover=hit(x,y);InvalidateRect(w,nullptr,FALSE);return 0;
    }
    case WM_MOUSELEAVE:hover=-1;InvalidateRect(w,nullptr,FALSE);return 0;
    case WM_RBUTTONUP:showPanel();return 0;
    case WM_LBUTTONUP:{
        int a=hit(x,y);
        if(a==3 && audio.duration)audio.seek(MulDiv(std::clamp(x-px(33),0,px(169)),audio.duration,px(169)));
        else if(x<px(208))showPanel();
        else control(a);
        return 0;
    }
    case WM_APP+2:
        if(wp<4)control(int(wp));
        else if((wp==4 && (!audio.out || audio.paused)) || (wp==5 && audio.out && !audio.paused))control(1);
        return 0;
    case WM_HOTKEY:control(int(wp));return 0;
    case WM_APPCOMMAND:
        switch(GET_APPCOMMAND_LPARAM(lp)){
        case APPCOMMAND_MEDIA_PLAY_PAUSE:control(1);return TRUE;
        case APPCOMMAND_MEDIA_NEXTTRACK:control(2);return TRUE;
        case APPCOMMAND_MEDIA_PREVIOUSTRACK:control(0);return TRUE;
        case APPCOMMAND_MEDIA_STOP:control(3);return TRUE;
        }break;
    case WM_TIMER:
        if(wp==1){
            if(audio.tick()){
                if(audio.failed){audio.close();error=L"Ошибка декодирования";}
                else advance(1);
            }
        }else{
            state=audio.out && !audio.paused?2:0;
            pos=audio.pos;duration=audio.duration;
            title=current.empty()?name:current.stem().wstring();
            artist=!error.empty()?error:current.empty()?L"Music  ·  "+std::to_wstring(library.size()):
               (playingList.empty()?L"Music":playingList)+L"  ·  "+std::to_wstring(pos/60000)+
               (pos/1000%60<10?L":0":L":")+std::to_wstring(pos/1000%60);
            static int ticks=0;if(ticks++%4==0){syncTheme();bindKeys();}updateMedia(title,audio.out?(audio.paused?1:2):0);refresh(w);
        }
        return 0;
    }
    return DefWindowProc(w,m,wp,lp);
}
#ifndef TESTING
int WINAPI WinMain(HINSTANCE h,HINSTANCE,LPSTR,int){
    HANDLE mutex=CreateMutex(nullptr,FALSE,L"Local\\RayTBMPlayer02");
    if(!mutex || GetLastError()==ERROR_ALREADY_EXISTS)return 1;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if(FAILED(MFStartup(MF_VERSION)))return 2;
    PWSTR dir=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_Music,0,nullptr,&dir)))return 3;
    root=dir;CoTaskMemFree(dir);
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&dir)))return 4;
    store=fs::path(dir)/L"RayTBMPlayer";CoTaskMemFree(dir);
    fs::create_directories(store);store/=L"playlists.dat";
    WNDCLASS wc{};
    wc.lpfnWndProc=proc;wc.hInstance=h;wc.lpszClassName=name;
    wc.hCursor=LoadCursor(nullptr,IDC_HAND);
    RegisterClass(&wc);
    widget=CreateWindowEx(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,name,name,WS_POPUP,
        0,0,0,0,nullptr,nullptr,h,nullptr);
    if(!widget)return 5;
    syncTheme();load();scan();
    initMedia(widget);bindKeys();
    SetProp(widget,L"MusicCount",(HANDLE)(UINT_PTR)library.size());
    SetTimer(widget,1,16,nullptr);SetTimer(widget,2,250,nullptr);
    MSG msg{};
    while(GetMessage(&msg,nullptr,0,0)>0){
        if(msg.message==WM_KEYDOWN && IsWindowVisible(panel)){
            if(msg.wParam==VK_ESCAPE){ShowWindow(panel,SW_HIDE);continue;}
            if(msg.wParam==VK_RETURN){selected();continue;}
        }
        TranslateMessage(&msg);DispatchMessage(&msg);
    }
    audio.close();
    stopMedia();DestroyWindow(widget);
    DeleteObject(font);DeleteObject(bg);
    MFShutdown();CoUninitialize();CloseHandle(mutex);
    return 0;
}
#endif


