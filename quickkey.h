#pragma once
// Prefer RegisterHotKey. If Explorer owns Win+M, match only that one physical
// shortcut while the player runs. No registry modifications or key history.
namespace QuickKey {
constexpr UINT open=WM_APP+71;
constexpr int binding=71;
inline bool matches(DWORD vk,bool win,bool ctrl,bool alt,bool shift){
    return vk=='M' && win && !ctrl && !alt && !shift;
}
inline std::thread thread;
inline DWORD tid=0;
inline HWND destination=nullptr;
inline bool held=false;
inline LRESULT CALLBACK shortcut(int code,WPARAM wp,LPARAM lp){
    if(code==HC_ACTION){
        const auto& k=*reinterpret_cast<KBDLLHOOKSTRUCT*>(lp);
        if(k.vkCode=='M' && !(k.flags&LLKHF_INJECTED)){
            bool release=(k.flags&LLKHF_UP)!=0;
            if(held){
                if(release)held=false;
                return 1;
            }
            auto down=[](int key){return (GetAsyncKeyState(key)&0x8000)!=0;};
            if(!release && matches(k.vkCode,down(VK_LWIN)||down(VK_RWIN),
                                   down(VK_CONTROL),down(VK_MENU),down(VK_SHIFT))){
                held=true;
                // Mask the lone Windows-key release so it won't also open Start.
                INPUT mask[2]{};
                for(auto& e:mask){e.type=INPUT_KEYBOARD;e.ki.wVk=0xE8;}
                mask[1].ki.dwFlags=KEYEVENTF_KEYUP;
                SendInput(2,mask,sizeof(INPUT));
                PostMessage(destination,open,0,0);
                return 1;
            }
        }
    }
    return CallNextHookEx(nullptr,code,wp,lp);
}
inline void start(HWND w){
    destination=w;
    if(RegisterHotKey(w,binding,MOD_WIN|MOD_NOREPEAT,'M')){
        SetProp(w,L"QuickKey",(HANDLE)1);return;
    }
    HANDLE ready=CreateEvent(nullptr,TRUE,FALSE,nullptr);
    thread=std::thread([ready]{
        tid=GetCurrentThreadId();
        MSG m{};PeekMessage(&m,nullptr,0,0,PM_NOREMOVE);
        HHOOK h=SetWindowsHookEx(WH_KEYBOARD_LL,shortcut,GetModuleHandle(nullptr),0);
        if(h)SetProp(destination,L"QuickKey",(HANDLE)2);
        SetEvent(ready);
        if(!h)return;
        while(GetMessage(&m,nullptr,0,0)>0)DispatchMessage(&m);
        UnhookWindowsHookEx(h);
    });
    WaitForSingleObject(ready,INFINITE);CloseHandle(ready);
}
inline void stop(){
    if(thread.joinable()){PostThreadMessage(tid,WM_QUIT,0,0);thread.join();}
    else UnregisterHotKey(destination,binding);
}
}
