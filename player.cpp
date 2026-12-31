#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include "audio.h"
#include <set>
#include <random>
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
HWND widget,panel,search,listbox;
HFONT font;
HBRUSH bg;
constexpr LPCWSTR tabs[]{L"ALL",L"Electronic",L"Chill",L"Agressive",L"Pop",L"Favorites"};
constexpr int panelWidth=508;
int listHeight=456;
int panelHeight(){return 284+listHeight;}
int tabIndex(){
    for(int i=1;i<=5;i++)if(active==tabs[i])return i;
    return 0;
}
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
    for(int i=1;i<=5;i++)lists[tabs[i]];
    std::ifstream file(store,std::ios::binary);
    Str key,s;
    wchar_t ch;
    while(file.read((char*)&ch,2)){
        if(ch!=10){s+=ch;continue;}
        if(s.starts_with(L"#")) {key=s.substr(1);if(key==L"Избранное")key=tabs[5];}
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
        else if(!p.filename().wstring().starts_with(L".raytbm-") && localTrack(root,p))library.push_back(p);
        it.increment(ec);
    }
    for(auto& f:library)dates[f]=timestamp(f);
    sortByDate(library);
    std::erase_if(queue,[](auto& p){return !dates.contains(p);});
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
std::mt19937 generator{std::random_device{}()};
void orderQueue(const fs::path& anchor){
    if(!prefs.shuffle){sortByDate(queue);return;}
    std::shuffle(queue.begin(),queue.end(),generator);
    auto it=std::find(queue.begin(),queue.end(),anchor);
    if(it!=queue.end())std::iter_swap(queue.begin(),it);
}
void mode(int id){
    if(id==0){
        prefs.shuffle=!prefs.shuffle;
        std::erase_if(queue,[](auto& p){return !dates.contains(p);});
        orderQueue(current);
    }else prefs.repeat=(prefs.repeat+1)%3;
    prefs.save(settings);
    draw(widget);
    if(panel)for(int i:{11,14})InvalidateRect(GetDlgItem(panel,i),nullptr,FALSE);
}
void switchTab(int index){
    active=index?tabs[index]:L"";
    SetWindowText(search,L"");
    refill();
    for(int i=0;i<6;i++)InvalidateRect(GetDlgItem(panel,30+i),nullptr,FALSE);
}
void updatePump(){
    if(audio.out && !audio.paused)SetTimer(widget,1,16,nullptr);
    else KillTimer(widget,1);
    state=audio.out && !audio.paused?2:0;
    pos=audio.pos;duration=audio.duration;
    title=current.empty()?name:displayName(current);
    draw(widget);
    if(panel && IsWindowVisible(panel)){RECT r{0,0,px(panelWidth),px(88)};InvalidateRect(panel,&r,FALSE);}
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
fs::path nextFile(int step,bool automatic){
    if(automatic && prefs.repeat==1 && !current.empty())return current;
    if(queue.empty()){
        if(!playingList.empty())return {};
        queue=library;
        if(prefs.shuffle)orderQueue(current);
    }
    if(queue.empty())return {};
    auto i=std::find(queue.begin(),queue.end(),current);
    if(i==queue.end())return step<0?queue.back():queue.front();
    if(step>0 && i+1==queue.end()){
        if(automatic && prefs.repeat==0)return {};
        if(prefs.shuffle && queue.size()>1){
            std::shuffle(queue.begin(),queue.end(),generator);
            if(queue.front()==current)std::swap(queue[0],queue[1]);
        }
        return queue.front();
    }
    if(step<0 && i==queue.begin())return queue.back();
    return *(i+step);
}
void advance(int step,bool automatic=false){
    auto file=nextFile(step,automatic);
    if(file.empty()){audio.close();updatePump();return;}
    play(file);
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
    if(prefs.shuffle)orderQueue(rows[i]);
    playingList=active;
    play(rows[i]);
}
void toggleTrack(const fs::path& file,int tab){
    auto& items=lists[tabs[tab]];
    auto item=file.lexically_relative(root).wstring();
    bool adding=!items.erase(item);
    if(adding)items.insert(item);
    save();
    if(playingList==tabs[tab]){
        if(adding){
            queue.push_back(file);
            if(!prefs.shuffle)sortByDate(queue);
        }else std::erase(queue,file);
    }
    if(active==tabs[tab]){
        auto top=SendMessage(listbox,LB_GETTOPINDEX,0,0);
        refill();
        SendMessage(listbox,LB_SETTOPINDEX,top,0);
    }else InvalidateRect(listbox,nullptr,FALSE);
}
namespace Editor{void open(fs::path file);}
#include "panel.h"
#include "editor.h"
#include "quick.h"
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
        if(Surface::target(w)==w){TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,w,0};TrackMouseEvent(&t);}
        int next=hit(x,y);
        if(hover!=next){hover=next;SetTimer(w,3,16,nullptr);}
        return 0;
    }
    case WM_MOUSELEAVE:hover=-1;SetTimer(w,3,16,nullptr);return 0;
    case WM_RBUTTONUP:if(current.empty())showPanel();else Editor::open(current);return 0;
    case WM_LBUTTONDOWN:
        if(Surface::target(w)==w)SetCapture(w);
        return 0;
    case WM_LBUTTONUP:{
        if(GetCapture()==w)ReleaseCapture();
        if(x<0 || x>=width || y<0 || y>=height)return 0;
        int a=hit(x,y);
        if(a==5)showPanel();
        else if(a==0 || a==4)mode(a);
        else control(a-1);
        return 0;
    }
    case WM_APP+2:
        if(wp<4)control(int(wp));
        else if((wp==4 && (!audio.out || audio.paused)) || (wp==5 && audio.out && !audio.paused))control(1);
        return 0;
    case QuickKey::open:Quick::show();return 0;
    case WM_HOTKEY:
        if(wp==QuickKey::binding)Quick::show();else control(int(wp));
        return 0;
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
            for(int i=0;i<6;i++){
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
                else advance(1,true);
            }
            static ULONGLONG nextFrame=0;
            if(prefs.spectrum && audio.out && !audio.paused && GetTickCount64()>=nextFrame){
                nextFrame=GetTickCount64()+40;audio.spectrum();draw(w);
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
            if(changed && Quick::popup && IsWindowVisible(Quick::popup)){
                Quick::build();Quick::reload();
            }
            if(panel && IsWindowVisible(panel)){
                auto top=rect(0,0,panelWidth,88);InvalidateRect(panel,&top,FALSE);
                if(changed && prefs.metadata){
                    if(textOf(search).empty())InvalidateRect(listbox,nullptr,FALSE);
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
    Surface::start(widget,FindWindow(L"Shell_TrayWnd",nullptr));
    Metadata::sidecars=store.parent_path()/L"AAC";
    settings=store.parent_path()/L"settings.ini";prefs.load(settings);analysis.start(root,store.parent_path());
    syncTheme();load();scan();
    initMedia(widget);bindKeys();QuickKey::start(widget);
    SetProp(widget,L"MusicCount",(HANDLE)(UINT_PTR)library.size());
    SetTimer(widget,2,250,nullptr);
    MSG msg{};
    while(GetMessage(&msg,nullptr,0,0)>0){
        if(Editor::key(msg) || Quick::key(msg))continue;
        if(msg.message==WM_KEYDOWN && IsWindowVisible(panel)){
            if(msg.wParam==VK_ESCAPE){ShowWindow(panel,SW_HIDE);continue;}
            if(msg.wParam==VK_RETURN){selected();continue;}
        }
        TranslateMessage(&msg);DispatchMessage(&msg);
    }
    Editor::stop();audio.close();
    QuickKey::stop();Quick::close();analysis.stop();stopMedia();Surface::stop();DestroyWindow(widget);
    for(auto f:{font,normal,bold,smallFont,icons})DeleteObject(f);DeleteObject(bg);
    MFShutdown();CoUninitialize();CloseHandle(mutex);
    return 0;
}
#endif
