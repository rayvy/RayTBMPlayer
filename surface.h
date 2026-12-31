#pragma once
// A child shares the taskbar z-order. Keep its message pump separate from all
// decoding, metadata, menu and file operations, including during Explorer exit.
namespace Surface {
constexpr UINT place=WM_APP+60;
inline HWND owner=nullptr;
inline std::atomic<HWND> child{};
inline std::thread pump;
inline DWORD threadId=0;
inline std::atomic<bool> stopping=false;
inline std::atomic<bool> fault=false;
inline HWND target(HWND fallback){
    HWND h=child.load();
    return h && !fault?h:fallback;
}
inline LRESULT CALLBACK handler(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_NCHITTEST:return HTCLIENT;
    case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
    case WM_SETCURSOR:SetCursor(LoadCursor(nullptr,IDC_HAND));return TRUE;
    case WM_MOUSEMOVE:{
        TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,h,0};TrackMouseEvent(&t);
        PostMessage(owner,msg,wp,lp);return 0;
    }
    case WM_LBUTTONDOWN:SetCapture(h);PostMessage(owner,msg,wp,lp);return 0;
    case WM_LBUTTONUP:if(GetCapture()==h)ReleaseCapture();PostMessage(owner,msg,wp,lp);return 0;
    case WM_RBUTTONUP:case WM_MOUSELEAVE:PostMessage(owner,msg,wp,lp);return 0;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:ValidateRect(h,nullptr);return 0;
    case place:{
        if(fault){ShowWindow(h,SW_HIDE);return 0;}
        int x=LOWORD(wp),y=HIWORD(wp),cx=LOWORD(lp),cy=HIWORD(lp);
        SetWindowPos(h,HWND_TOP,x,y,cx,cy,SWP_NOACTIVATE|SWP_SHOWWINDOW);
        return 0;
    }
    case WM_DESTROY:child=nullptr;PostQuitMessage(0);return 0;
    }
    return DefWindowProc(h,msg,wp,lp);
}
inline void start(HWND controller,HWND bar){
    if(!bar)return;
    owner=controller;
    HANDLE ready=CreateEvent(nullptr,TRUE,FALSE,nullptr);
    pump=std::thread([bar,ready]{
        threadId=GetCurrentThreadId();
        MSG msg{};PeekMessage(&msg,nullptr,0,0,PM_NOREMOVE);
        WNDCLASS wc{};wc.lpfnWndProc=handler;wc.hInstance=GetModuleHandle(nullptr);
        wc.lpszClassName=L"RayTBMSurface";wc.hCursor=LoadCursor(nullptr,IDC_HAND);
        RegisterClass(&wc);
        HWND h=CreateWindowEx(WS_EX_LAYERED|WS_EX_NOACTIVATE|WS_EX_NOPARENTNOTIFY,
            wc.lpszClassName,L"",WS_CHILD|WS_CLIPSIBLINGS,0,0,1,1,bar,nullptr,wc.hInstance,nullptr);
        child=h;
        SetEvent(ready);
        if(!h)return;
        while(!stopping && GetMessage(&msg,nullptr,0,0)>0)DispatchMessage(&msg);
        if(IsWindow(h))DestroyWindow(h);
    });
    WaitForSingleObject(ready,INFINITE);CloseHandle(ready);
}
inline void stop(){
    stopping=true;
    if(pump.joinable()){if(child)PostThreadMessage(threadId,WM_QUIT,0,0);pump.join();}
}
inline bool position(HWND w,HWND bar,int x,int y,int cx,int cy){
    if(w!=child.load() || fault || !w)return false;
    RECT r{};GetWindowRect(w,&r);
    POINT pt{r.left,r.top};ScreenToClient(bar,&pt);
    if(!IsWindowVisible(w)||pt.x!=x||pt.y!=y||r.right-r.left!=cx||r.bottom-r.top!=cy||
       GetTopWindow(bar)!=w)
        PostMessage(w,place,MAKEWPARAM(x,y),MAKELPARAM(cx,cy));
    return true;
}
}
