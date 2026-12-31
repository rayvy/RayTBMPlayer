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


#include "analysis.h"
Audio audio;
#include "draw.h"
fs::path settings;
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
    library.clear();dates.clear();
    std::error_code ec;
    if(root.empty() || GetFileAttributes(root.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)return;
    fs::recursive_directory_iterator it(root,fs::directory_options::skip_permission_denied,ec),end;
    while(!ec && it!=end){
        auto p=it->path();
        if(GetFileAttributes(p.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)it.disable_recursion_pending();
        else if(localTrack(root,p))library.push_back(p);
        it.increment(ec);
    }
    for(auto& f:library)dates[f]=timestamp(f);
    sortByDate(library);
    analysis.index(library);
    SetProp(widget,L"MusicCount",(HANDLE)(UINT_PTR)library.size());
}
Str displayName(const fs::path& p){
    if(prefs.metadata){
        auto t=analysis.get(p);
        if(!t.title.empty())return t.artist.empty()?t.title:t.artist+L" – "+t.title;
    }
    return p.stem().wstring();
}
void refill(){
    Str filter=textOf(search);
    auto oldIndex=int(SendMessage(listbox,LB_GETCURSEL,0,0));
    fs::path marked=oldIndex>=0 && oldIndex<int(rows.size())?rows[oldIndex]:current;
    rows.clear();
    SendMessage(listbox,WM_SETREDRAW,FALSE,0);
    SendMessage(listbox,LB_RESETCONTENT,0,0);
    for(auto& p:library){
        if(!active.empty() && !lists[active].contains(p.lexically_relative(root).native()))continue;
        auto s=displayName(p);
        if(!filter.empty() && FindStringOrdinal(FIND_FROMSTART,s.c_str(),-1,filter.c_str(),-1,TRUE)<0)continue;
        SendMessage(listbox,LB_ADDSTRING,0,(LPARAM)s.c_str());
        if(p==marked) SendMessage(listbox,LB_SETCURSEL,rows.size(),0);
        rows.push_back(p);
    }
    if(!rows.empty() && SendMessage(listbox,LB_GETCURSEL,0,0)==LB_ERR)SendMessage(listbox,LB_SETCURSEL,0,0);
    SendMessage(listbox,WM_SETREDRAW,TRUE,0);
    InvalidateRect(listbox,nullptr,TRUE);
}
void choices(){
    SetWindowText(combo,active.empty()?all:active.c_str());
    refill();
}
void pickList(){
    HMENU menu=CreatePopupMenu();
    AppendMenu(menu,MF_STRING|(active.empty()?MF_CHECKED:0),1,all);
    unsigned id=1;
    for(auto& [k,v]:lists)AppendMenu(menu,MF_STRING|(active==k?MF_CHECKED:0),++id,k.c_str());
    RECT rect;GetWindowRect(combo,&rect);
    int pick=TrackPopupMenu(menu,TPM_RETURNCMD,rect.left,rect.bottom,0,panel,nullptr);
    DestroyMenu(menu);
    if(!pick)return;
    active=pick==1?L"":std::next(lists.begin(),pick-2)->first;
    SetWindowText(search,L"");choices();
}
void updatePump(){
    if(audio.out && !audio.paused)SetTimer(widget,1,16,nullptr);
    else KillTimer(widget,1);
}
void play(fs::path file){
    current=file;
    if(panel){
        auto i=std::find(rows.begin(),rows.end(),current);
        if(i!=rows.end())SendMessage(listbox,LB_SETCURSEL,i-rows.begin(),0);
        InvalidateRect(listbox,nullptr,FALSE);
    }
    preview={};
    analysis.select(file);
    dragging=false;
    if(GetCapture()==widget)ReleaseCapture();
    error.clear();
    audio.close();
    if(!localTrack(root,file) || !audio.open(file)){
        audio.close();
        error=L"Не удалось открыть трек";
    }
    updatePump();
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
    updatePump();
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
        if(queue.empty()){audio.close();updatePump();current.clear();playingList.clear();analysis.select({});preview={};}
    }
}
#include "panel.h"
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
        if(dragging && GetCapture()==w){scrub(w,x,false);return 0;}
        TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,w,0};TrackMouseEvent(&t);
        pointX=x;
        int next=hit(x,y);
        if(hover!=next){hover=next;SetTimer(w,3,16,nullptr);}
        if(hover==3)draw(w);
        return 0;
    }
    case WM_MOUSELEAVE:hover=-1;SetTimer(w,3,16,nullptr);return 0;
    case WM_RBUTTONUP:showPanel();return 0;
    case WM_LBUTTONDOWN:
        if(hit(x,y)==3 && duration){SetCapture(w);dragging=true;scrub(w,x,false);}
        return 0;
    case WM_CAPTURECHANGED:dragging=false;return 0;
    case WM_LBUTTONUP:{
        if(dragging){scrub(w,x,true);return 0;}
        int a=hit(x,y);
        if(a==4)showPanel();
        else if(a<3)control(a);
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
        if(wp==3){
            bool more=false;
            for(int i=0;i<5;i++){
                float dest=i==hover?1.f:0.f;
                float& value=highlight[i];
                value+=(dest-value)*.38f;
                if(std::abs(value-dest)<.04f)value=dest;else more=true;
            }
            if(!more)KillTimer(w,3);
            draw(w);
        }else if(wp==1){
            if(audio.tick()){
                if(audio.failed){audio.close();updatePump();error=L"Ошибка декодирования";}
                else advance(1);
            }
            static ULONGLONG nextFrame=0;
            if(prefs.spectrum && audio.out && !audio.paused && GetTickCount64()>=nextFrame){
                nextFrame=GetTickCount64()+50;draw(w);
            }
        }else{
            bool changed=analysis.dirty.exchange(false);
            if(analysis.artDirty.exchange(false)){
                std::lock_guard guard(analysis.lock);
                preview=analysis.result;
            }
            state=audio.out && !audio.paused?2:0;
            pos=audio.pos;duration=audio.duration;
            title=current.empty()?name:displayName(current);
            if(panel && IsWindowVisible(panel)){
                auto top=rect(0,0,428,88);InvalidateRect(panel,&top,FALSE);
                if(changed && prefs.metadata){
                    if(textOf(search).empty() || creating)InvalidateRect(listbox,nullptr,FALSE);
                    else refill();
                }
            }
            static int ticks=0;if(ticks++%4==0){syncTheme();bindKeys();}
            updateMedia(title,audio.out?(audio.paused?1:2):0);refresh(w);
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
    settings=store.parent_path()/L"settings.ini";prefs.load(settings);analysis.start(root,store.parent_path());
    syncTheme();load();scan();
    initMedia(widget);bindKeys();
    SetProp(widget,L"MusicCount",(HANDLE)(UINT_PTR)library.size());
    SetTimer(widget,2,250,nullptr);
    MSG msg{};
    while(GetMessage(&msg,nullptr,0,0)>0){
        if(msg.message==WM_KEYDOWN && IsWindowVisible(panel)){
            if(msg.wParam==VK_ESCAPE){ShowWindow(panel,SW_HIDE);continue;}
            if(msg.wParam==VK_RETURN){if(creating)newList();else selected();continue;}
        }
        TranslateMessage(&msg);DispatchMessage(&msg);
    }
    audio.close();
    analysis.stop();stopMedia();DestroyWindow(widget);
    for(auto f:{font,normal,bold,smallFont,icons})DeleteObject(f);DeleteObject(bg);
    MFShutdown();CoUninitialize();CloseHandle(mutex);
    return 0;
}
#endif
