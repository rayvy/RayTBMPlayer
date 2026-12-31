#include "theme.h"
bool creating=false;
ULONGLONG openedAt=0;
int flyoutTop=0,flyoutLeft=0;
WNDPROC oldEdit=nullptr;
LRESULT CALLBACK searchProc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    LRESULT rc=CallWindowProc(oldEdit,w,msg,wp,lp);
    if(msg==WM_PAINT && !GetWindowTextLength(w)){
        HDC dc=GetDC(w);RECT r;GetClientRect(w,&r);r.left+=px(3);
        text(dc,creating?L"Имя плейлиста  ·  Enter для создания":L"Поиск по музыке",font,theme.subtle,r);
        ReleaseDC(w,dc);
    }
    return rc;
}
void searchMode(bool create){
    creating=create;
    SetWindowText(search,L"");
    SetFocus(search);
}
void newList(){
    Str key=textOf(search);
    if(!creating || key.empty() || key==all){searchMode(true);return;}
    lists[key];active=key;save();searchMode(false);choices();
}
int panelSeek(int x){return MulDiv(std::clamp(x-px(94),0,px(223)),duration,px(223));}
void scrub(HWND w,int x,bool release){
    dragMs=w==widget?seekAt(x):panelSeek(x);
    if(release){
        dragging=false;
        if(GetCapture()==w)ReleaseCapture();
        audio.seek(dragMs);pos=audio.pos;
    }
    draw(widget);
    if(panel && IsWindowVisible(panel)){auto top=rect(0,0,428,88);InvalidateRect(panel,&top,FALSE);}
}
LRESULT CALLBACK fly(HWND w,UINT m,WPARAM wp,LPARAM lp){
    if(m==WM_TIMER && wp==4){
        double t=std::min(1.,(GetTickCount64()-openedAt)/145.);
        double remain=(1.-t)*(1.-t)*(1.-t);
        SetWindowPos(w,nullptr,flyoutLeft,flyoutTop+int(px(10)*remain),0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        if(t>=1 || !IsWindowVisible(w))KillTimer(w,4);
        return 0;
    }
    if(m==WM_ERASEBKGND)return 1;
    if(m==WM_PAINT){paintPanel(w);return 0;}
    if(m==WM_DRAWITEM){paintItem(*(DRAWITEMSTRUCT*)lp);return TRUE;}
    if(m==WM_MEASUREITEM){((MEASUREITEMSTRUCT*)lp)->itemHeight=px(38);return TRUE;}
    if(m==WM_LBUTTONDOWN && duration){
        auto area=rect(90,52,321,82);
        if(PtInRect(&area,{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)})){
            SetCapture(w);dragging=true;scrub(w,GET_X_LPARAM(lp),false);
        }
        return 0;
    }
    if((m==WM_LBUTTONUP || m==WM_MOUSEMOVE) && dragging && GetCapture()==w){
        scrub(w,GET_X_LPARAM(lp),m==WM_LBUTTONUP);return 0;
    }
    if(m==WM_CAPTURECHANGED)dragging=false;
    if(m==WM_ACTIVATE && LOWORD(wp)==WA_INACTIVE){ShowWindow(w,SW_HIDE);return 0;}
    if(m==WM_CLOSE){ShowWindow(w,SW_HIDE);return 0;}
    if(m==WM_CTLCOLORLISTBOX || m==WM_CTLCOLOREDIT){
        auto dc=(HDC)wp;
        SetTextColor(dc,theme.ink);
        SetBkColor(dc,m==WM_CTLCOLOREDIT?theme.control:theme.surface);
        SetDCBrushColor(dc,m==WM_CTLCOLOREDIT?theme.control:theme.surface);
        return (LRESULT)GetStockObject(DC_BRUSH);
    }
    if(m==WM_COMMAND){
        int id=LOWORD(wp);
        switch(id){
        case 10:
            if(HIWORD(wp)==EN_CHANGE && !creating && listbox)refill();
            if(HIWORD(wp)==EN_SETFOCUS || HIWORD(wp)==EN_KILLFOCUS)InvalidateRect(w,nullptr,FALSE);
            break;
        case 11:if(creating)searchMode(false);pickList();break;
        case 12:if(HIWORD(wp)==LBN_DBLCLK)selected();break;
        case 13:newList();break;
        case 14:addMenu();break;
        case 15:scan();refill();if(!current.empty())analysis.select(current);break;
        case 16:selected();break;
        case 17:
            prefs.newest=!prefs.newest;
            sortByDate(library);
            std::erase_if(queue,[](auto& p){return !dates.contains(p);});
            sortByDate(queue);refill();break;
        case 18:prefs.metadata=!prefs.metadata;refill();break;
        case 19:prefs.spectrum=!prefs.spectrum;audio.meter={};refresh(widget);break;
        default:if(id>=20 && id<26)prefs.volume=id-20;break;
        }
        if(id>=17 && id<=25){
            prefs.save(settings);
            RedrawWindow(w,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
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
        wc.lpszClassName=L"RayTBMPanel";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
        RegisterClass(&wc);
        panel=CreateWindowEx(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,wc.lpszClassName,L"RayTBMPlayer",WS_POPUP|WS_CLIPCHILDREN,
            0,0,px(428),px(512),widget,nullptr,wc.hInstance,nullptr);
        auto face=[](int size,int weight=400,LPCWSTR family=L"Segoe UI Variable Text"){
            return CreateFont(-px(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,5,0,family);
        };
        font=face(13);normal=face(13);bold=face(16,600);smallFont=face(11);icons=face(14,400,L"Segoe Fluent Icons");
        auto make=[&](LPCWSTR c,LPCWSTR t,int id,DWORD style,int x,int y,int dx,int dy){
            HWND h=CreateWindow(c,t,WS_VISIBLE|WS_CHILD|style,px(x),px(y),px(dx),px(dy),
                panel,(HMENU)(INT_PTR)id,wc.hInstance,nullptr);
            SendMessage(h,WM_SETFONT,(WPARAM)font,TRUE);
            return h;
        };
        auto button=[&](LPCWSTR t,int id,int x,int y,int dx){
            return make(L"BUTTON",t,id,BS_OWNERDRAW,x,y,dx,32);
        };
        combo=button(all,11,16,92,171);
        button(L"Сортировка по дате изменения",17,194,92,139);
        button(L"Обновить",15,340,92,32);
        button(L"Создать плейлист",13,380,92,32);
        search=make(L"EDIT",L"",10,ES_AUTOHSCROLL,50,142,350,19);
        oldEdit=(WNDPROC)SetWindowLongPtr(search,GWLP_WNDPROC,(LONG_PTR)searchProc);
        SendMessage(search,EM_SETLIMITTEXT,80,0);
        listbox=make(L"LISTBOX",L"",12,LBS_NOTIFY|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|WS_VSCROLL|LBS_NOINTEGRALHEIGHT,16,175,396,228);
        button(L"Играть",16,16,412,38);
        button(L"В плейлист…",14,61,412,115);
        button(L"Метаданные",18,184,412,117);
        button(L"Спектр",19,309,412,103);
        for(int i=0;i<6;i++)button(levelNames[i],20+i,52+61*i,465,55);
        if(bg){DeleteObject(bg);bg=nullptr;}syncTheme();
    }
    searchMode(false);choices();
    BOOL animate=FALSE;
    SystemParametersInfo(SPI_GETCLIENTAREAANIMATION,0,&animate,0);
    flyoutLeft=r.left;flyoutTop=r.top-px(520);
    SetWindowPos(panel,HWND_TOPMOST,flyoutLeft,flyoutTop+(animate?px(10):0),0,0,SWP_NOSIZE|SWP_SHOWWINDOW);
    if(animate){openedAt=GetTickCount64();SetTimer(panel,4,16,nullptr);}
    SetForegroundWindow(panel);
    SetFocus(search);
}
