// ==WindhawkMod==
// @id              ray-tbm-player
// @name            RayTBMPlayer
// @description     Rayvich's Taskbar Music Player for AIMP
// @version         0.1.0
// @author          rayvich
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lgdi32 -luser32
// ==/WindhawkMod==

#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <algorithm>
#include <string>

namespace {
constexpr auto name = L"RayTBMPlayer";
constexpr auto remote = L"AIMP2_RemoteInfo";
HANDLE stopEvent, worker;
HWND player;
std::wstring title, artist;
int state, pos, duration, width, height, hover = -1;
double scale = 1;
int px(int v) { return int(v * scale + .5); }

int readProp(int id) {
    DWORD_PTR result = 0;
    if (player) SendMessageTimeout(player, WM_USER+0x77, id, 0,
        SMTO_ABORTIFHUNG | SMTO_BLOCK, 60, &result);
    return int(result);
}

void metadata() {
    title = name;
    artist = player ? L"AIMP" : L"AIMP offline";
    if (!player) return;
    HANDLE map = OpenFileMapping(FILE_MAP_READ, FALSE, remote);
    if (!map) return;
    auto view = MapViewOfFile(map, FILE_MAP_READ, 0, 0, 2048);
    CloseHandle(map);
    if (!view) return;
    // AIMP RemoteFileInfo has six packed UTF-16 fields after its header.
    DWORD lengths[6];
    memcpy(lengths, (char*)view+0x28, sizeof lengths);
    auto p = (wchar_t*)((char*)view+0x58);
    size_t left = (2048-0x58)/2;
    for (int i=0; i<6 && lengths[i]<=left; ++i) {
        if (lengths[i] && i==1) artist.assign(p,lengths[i]);
        if (lengths[i] && i==5) title.assign(p,lengths[i]);
        p += lengths[i];
        left -= lengths[i];
    }
    UnmapViewOfFile(view);
}

int hit(int x,int y) {
    if (x < px(208)) return y >= height-px(10) ? 3 : 1;
    return std::min(2,(x-px(208))*3/px(108));
}

void draw(HWND w) {
    PAINTSTRUCT paint{};
    HDC out=BeginPaint(w,&paint), dc=CreateCompatibleDC(out);
    auto bmp=CreateCompatibleBitmap(out,width,height);
    auto old=SelectObject(dc,bmp);
    auto box=[&](int l,int t,int r,int b,COLORREF color) {
        RECT rect{l,t,r,b};
        SetDCBrushColor(dc,color);
        FillRect(dc,&rect,(HBRUSH)GetStockObject(DC_BRUSH));
    };
    const auto mint=RGB(103,239,197), white=RGB(248,250,255);
    box(0,0,width,height,RGB(25,28,36));
    SetBkMode(dc,TRANSPARENT);
    auto label=[&](LPCWSTR s,int l,int t,int r,int b,int sz,COLORREF color,bool icon) {
        HFONT f=CreateFont(-px(sz),0,0,0,icon?400:500,FALSE,FALSE,FALSE,
            DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,icon?L"Segoe Fluent Icons":L"Segoe UI");
        auto prev=SelectObject(dc,f);
        RECT rect{px(l),t,px(r),b};
        SetTextColor(dc,color);
        DrawText(dc,s,-1,&rect,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX|(icon?DT_CENTER:0));
        SelectObject(dc,prev);
        DeleteObject(f);
    };
    label(title.c_str(),12,0,199,height/2+px(2),13,white,false);
    label(artist.c_str(),12,height/2-px(2),199,height-px(3),11,RGB(170,182,203),false);
    int top=height-px(hover==3?5:3);
    box(px(12),top,px(197),height,RGB(64,71,86));
    if (duration>0) box(px(12),top,px(12)+MulDiv(px(185),std::clamp(pos,0,duration),duration),height,mint);
    LPCWSTR icons[]={L"\uE892",state==2?L"\uE769":L"\uE768",L"\uE893"};
    for (int i=0;i<3;i++) {
        int x=208+36*i;
        if (hover==i) box(px(x+1),px(3),px(x+35),height-px(3),RGB(49,59,70));
        label(icons[i],x,0,x+36,height,i==1?19:15,i==1?mint:white,true);
    }
    BitBlt(out,0,0,width,height,dc,0,0,SRCCOPY);
    SelectObject(dc,old);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(w,&paint);
}

void refresh(HWND w) {
    HWND bar=FindWindow(L"Shell_TrayWnd",nullptr);
    RECT r{},f{};
    player=FindWindow(remote,nullptr);
    state=readProp(0x40);
    pos=readProp(0x20);
    duration=readProp(0x30);
    metadata();
    HWND front=GetForegroundWindow();
    bool full=front && front!=bar && front!=GetShellWindow() &&
        GetWindowRect(front,&f) && f.left<=0 && f.top<=0 &&
        f.right>=GetSystemMetrics(SM_CXSCREEN) && f.bottom>=GetSystemMetrics(SM_CYSCREEN);
    if (!bar || !GetWindowRect(bar,&r) || full || r.top>=GetSystemMetrics(SM_CYSCREEN)-2 ||
        r.right-r.left<px(860) || r.bottom-r.top<px(32)) {
        ShowWindow(w,SW_HIDE);
        return;
    }
    scale=GetDpiForWindow(bar)/96.;
    width=px(316);
    height=std::min(px(42),int(r.bottom-r.top)-px(4));
    SetWindowPos(w,HWND_TOPMOST,r.left+px(8),r.top+(r.bottom-r.top-height)/2,
        width,height,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    auto region=CreateRoundRectRgn(0,0,width+1,height+1,px(16),px(16));
    if (!SetWindowRgn(w,region,FALSE)) DeleteObject(region);
    InvalidateRect(w,nullptr,FALSE);
}

LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    int x=GET_X_LPARAM(lp), y=GET_Y_LPARAM(lp);
    switch(msg) {
    case WM_PAINT: draw(w); return 0;
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,w,0};
        TrackMouseEvent(&track);
        hover=hit(x,y);
        InvalidateRect(w,nullptr,FALSE);
        return 0;
    }
    case WM_MOUSELEAVE: hover=-1; InvalidateRect(w,nullptr,FALSE); return 0;
    case WM_LBUTTONUP: {
        if (!player) return 0;
        int action=hit(x,y);
        constexpr int commands[]={18,14,17};
        if (action<3) PostMessage(player,WM_USER+0x75,commands[action],0);
        else if (duration>0) PostMessage(player,WM_USER+0x77,0x21,
            MulDiv(std::clamp(x-px(12),0,px(185)),duration,px(185)));
        return 0;
    }
    case WM_RBUTTONUP: case WM_CLOSE: SetEvent(stopEvent); return 0;
    }
    return DefWindowProc(w,msg,wp,lp);
}

DWORD WINAPI run(void*) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (FindWindow(name,nullptr)) return 1;
    WNDCLASS wc{};
    wc.lpfnWndProc=proc;
    wc.hInstance=GetModuleHandle(nullptr);
    wc.lpszClassName=name;
    wc.hCursor=LoadCursor(nullptr,IDC_HAND);
    if (!RegisterClass(&wc)) return 2;
    HWND w=CreateWindowEx(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,name,name,WS_POPUP,
        0,0,0,0,nullptr,nullptr,wc.hInstance,nullptr);
    if (w) {
        ULONGLONG next=0;
        while (MsgWaitForMultipleObjects(1,&stopEvent,FALSE,250,QS_ALLINPUT)!=WAIT_OBJECT_0) {
            MSG m;
            while (PeekMessage(&m,nullptr,0,0,PM_REMOVE)) DispatchMessage(&m);
            if (GetTickCount64()>=next) {
                refresh(w);
                next=GetTickCount64()+500;
            }
        }
        DestroyWindow(w);
    }
    UnregisterClass(name,wc.hInstance);
    return w?0:3;
}
}

#ifdef WH_MOD
BOOL Wh_ModInit() {
    stopEvent=CreateEvent(nullptr,TRUE,FALSE,nullptr);
    if (!stopEvent) return FALSE;
    worker=CreateThread(nullptr,0,run,nullptr,0,nullptr);
    if (!worker) CloseHandle(stopEvent);
    return worker!=nullptr;
}
void Wh_ModUninit() {
    SetEvent(stopEvent);
    WaitForSingleObject(worker,INFINITE);
    CloseHandle(worker);
    CloseHandle(stopEvent);
}
#else
int WINAPI WinMain(HINSTANCE,HINSTANCE,LPSTR,int) {
    stopEvent=CreateEvent(nullptr,TRUE,FALSE,nullptr);
    if (!stopEvent) return 4;
    int result=run(nullptr);
    CloseHandle(stopEvent);
    return result;
}
#endif
