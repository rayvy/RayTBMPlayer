#pragma once
// Read only diagnostic for the installed taskbar surface. No keyboard simulation.
int runningStatus(){
    HWND w=FindWindow(L"RayTBMPlayer",nullptr),bar=FindWindow(L"Shell_TrayWnd",nullptr);
    HWND s=FindWindowEx(bar,nullptr,L"RayTBMSurface",nullptr);
    RECT r{};GetWindowRect(s,&r);
    int hits=0;
    if(s)for(int n=0;n<10;n++){
        POINT p{r.left+(r.right-r.left)*(2*n+1)/20,(r.top+r.bottom)/2};
        if(WindowFromPoint(p)==s)hits++;
    }
    auto prop=[&](LPCWSTR key){return int((UINT_PTR)GetProp(w,key));};
    printf("native=%d visible=%d size=%ldx%ld hit=%d/10 tracks=%d mediaKeys=%d smtc=%d quick=%d\n",
        s && GetParent(s)==bar,IsWindowVisible(s),r.right-r.left,r.bottom-r.top,hits,
        prop(L"MusicCount"),prop(L"MediaKeys"),prop(L"SystemMedia"),prop(L"QuickKey"));
    return !s || !IsWindowVisible(s) || !prop(L"QuickKey");
}
void testQuick(){
    assert(QuickKey::matches('M',true,false,false,false));
    for(int mask=0;mask<16;mask++)
        assert(QuickKey::matches('M',mask&1,mask&2,mask&4,mask&8)==(mask==1));
    assert(!QuickKey::matches('N',true,false,false,false));
    library={L"alpha.mp3",L"second.flac",L"third.wav"};
    analysis.tags[library[1]]={L"Море",L"Someone"};
    Quick::build();Quick::filter(L"someone МОР");
    assert(Quick::matches.size()==1 && Quick::matches.front()==library[1]);
    Quick::filter(L"second FLAC");assert(Quick::matches.size()==1);
    Quick::filter(L"absent");assert(Quick::matches.empty());
    active=playingList=tabs[4];queue={library[0]};
    Quick::selectAllQueue(library[1]);
    assert(queue==library && playingList.empty() && active.empty());
    Quick::filter(L" ");assert(Quick::matches.size()==3);
    syncTheme();
    Quick::show(false);
    assert(Quick::input && Quick::results);
    SetWindowText(Quick::input,L"someone");
    assert(SendMessage(Quick::results,LB_GETCOUNT,0,0)==1);
    assert(SendMessage(Quick::results,LB_GETCURSEL,0,0)==0);
    assert(Quick::matches.front()==library[1]);
    SetWindowText(Quick::input,L"absent");
    assert(SendMessage(Quick::results,LB_GETCOUNT,0,0)==0);
    SetWindowText(Quick::input,L"");
    assert(SendMessage(Quick::results,LB_GETCOUNT,0,0)==3);
    Quick::close();
    library.clear();queue.clear();analysis.tags.clear();Quick::index.clear();Quick::matches.clear();
    puts("Quick search, modifiers and ALL queue passed");
}
void testBadges(){
    std::set<COLORREF> colors;
    for(int j=1;j<=5;j++){
        colors.insert(badges::color(j));
        badges::Mask outline,fill;
        outline.build(j,false,24);fill.build(j,true,24);
        int a=0,b=0;
        for(auto x:outline.alpha)a+=x;
        for(auto x:fill.alpha)b+=x;
        assert(a>100 && b>a);
    }
    assert(colors.size()==5);
    puts("Five distinct icon colors and all fill states passed");
}
void testSurface(){
    // A private off-screen taskbar surrogate moves between normal and topmost
    // bands while the player delivers clicks on a separate message thread.
    std::atomic<HWND> shell{};
    std::thread desktop([&]{
        HWND h=CreateWindowEx(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"STATIC",L"",WS_POPUP,
            -5000,-5000,1280,32,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
        ShowWindow(h,SW_SHOWNOACTIVATE);shell=h;
        MSG m;
        while(GetMessage(&m,nullptr,0,0)>0)DispatchMessage(&m);
        DestroyWindow(h);
    });
    while(!shell)Sleep(1);
    auto bar=shell.load();
    HWND controller=CreateWindow(L"STATIC",L"",WS_POPUP,0,0,0,0,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    Surface::start(controller,bar);
    HWND child=Surface::target(controller);
    assert(child!=controller && GetParent(child)==bar);
    assert(Surface::position(child,bar,8,1,378,30));
    for(int n=0;n<100 && !IsWindowVisible(child);n++)Sleep(2);
    assert(IsWindowVisible(child));
    width=378;height=30;draw(controller);
    assert(!Surface::fault);
    RECT rect;GetWindowRect(child,&rect);
    assert(rect.left==-4992 && rect.top==-4999);
    int clicks=0;
    for(int i=0;i<100;i++){
        SetWindowPos(bar,(i&1)?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOACTIVATE|SWP_NOSIZE|SWP_NOMOVE);
        assert(GetParent(child)==bar && IsWindowVisible(child));
        LPARAM pt=MAKELPARAM(225+34*(i%5),15);
        PostMessage(child,WM_LBUTTONDOWN,MK_LBUTTON,pt);
        PostMessage(child,WM_LBUTTONUP,0,pt);
    }
    ULONGLONG start=GetTickCount64();MSG m;
    while(clicks<100 && GetTickCount64()-start<2000){
        while(PeekMessage(&m,controller,WM_LBUTTONDOWN,WM_LBUTTONUP,PM_REMOVE))
            if(m.message==WM_LBUTTONUP){assert(hit(GET_X_LPARAM(m.lParam),15)==clicks%5);clicks++;}
        Sleep(1);
    }
    assert(clicks==100);
    Surface::stop();
    PostThreadMessage(GetWindowThreadProcessId(bar,nullptr),WM_QUIT,0,0);desktop.join();
    DestroyWindow(controller);
    puts("Off-screen host: 100 stacking transitions and 100/100 click routes passed");
}
