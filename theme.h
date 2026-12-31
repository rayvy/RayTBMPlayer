void syncTheme(){
    Theme next=systemTheme();
    if(next==theme && bg)return;
    theme=next;
    if(bg)DeleteObject(bg);
    bg=CreateSolidBrush(theme.surface);
    if(panel){
        BOOL dark=!theme.light;int corner=2;
        DwmSetWindowAttribute(panel,20,&dark,sizeof dark);
        DwmSetWindowAttribute(panel,33,&corner,sizeof corner);
        for(int i=10;i<=16;i++)SetWindowTheme(GetDlgItem(panel,i),dark?L"DarkMode_Explorer":L"Explorer",nullptr);
        RedrawWindow(panel,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    draw(widget);
}
void paintItem(DRAWITEMSTRUCT& d){
    bool button=d.CtlType==ODT_BUTTON;
    bool selected=d.itemState&ODS_SELECTED;
    auto dc=d.hDC;
    RECT r=d.rcItem;
    FillRect(dc,&r,bg);
    COLORREF color=selected?mix(theme.accent,theme.surface,19):theme.control;
    if(button || selected || d.CtlType==ODT_COMBOBOX){
        auto b=CreateSolidBrush(color);
        auto old=SelectObject(dc,b),pen=SelectObject(dc,GetStockObject(NULL_PEN));
        RoundRect(dc,r.left,r.top,r.right,r.bottom,px(9),px(9));
        SelectObject(dc,old);SelectObject(dc,pen);DeleteObject(b);
    }
    Str s;
    if(button)s=textOf(d.hwndItem);
    else if(d.itemID!=UINT(-1)){
        auto query=d.CtlType==ODT_LISTBOX?LB_GETTEXT:CB_GETLBTEXT;
        s.resize(32768);
        auto n=SendMessage(d.hwndItem,query,d.itemID,(LPARAM)s.data());
        s.resize(n>0?n:0);
    }
    auto old=SelectObject(dc,font);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,d.CtlID==16?theme.accent:theme.ink);
    r.left+=px(7);r.right-=px(7);
    DrawText(dc,s.c_str(),-1,&r,DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX|(button?DT_CENTER:0));
    SelectObject(dc,old);
}
