// ==WindhawkMod==
// @id              ray-tbm-player
// @name            RayTBMPlayer
// @description     Rayvich's Taskbar Music Player | Music folder only
// @version         0.2.0
// @author          rayvich
// @include         explorer.exe
// @architecture    x86-64
// ==/WindhawkMod==

#include <windows.h>
static HANDLE child;
BOOL Wh_ModInit() {
    DWORD pid=0;
    GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd",nullptr),&pid);
    Wh_SetIntValue(L"TrayPid",pid);
    if(pid && pid!=GetCurrentProcessId()) return FALSE;
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if(!CreateProcessW(L"C:\\Tools\\RayTBMPlayer\\RayTBMPlayer.exe",nullptr,
        nullptr,nullptr,FALSE,0,nullptr,L"C:\\Tools\\RayTBMPlayer",&si,&pi)) {Wh_SetIntValue(L"LaunchError",GetLastError());return FALSE;}
    CloseHandle(pi.hThread);
    child=pi.hProcess;
    return TRUE;
}
void Wh_ModUninit() {
    if(!child) return;
    if(WaitForSingleObject(child,0)==WAIT_TIMEOUT) {
        HWND w=FindWindowW(L"RayTBMPlayer",nullptr);
        DWORD pid=0;
        GetWindowThreadProcessId(w,&pid);
        if(pid==GetProcessId(child)) PostMessageW(w,WM_CLOSE,0,0);
    }
    CloseHandle(child);
}

