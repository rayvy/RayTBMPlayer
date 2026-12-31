#pragma once
// A 24-unit design grid with 4x coverage sampling, shared by tabs and rows.
namespace badges {
COLORREF color(int j){
    constexpr COLORREF night[]={0,RGB(190,142,255),RGB(255,220,85),RGB(255,93,100),RGB(255,159,72),RGB(255,117,184)};
    constexpr COLORREF day[]={0,RGB(124,54,209),RGB(167,126,0),RGB(207,32,57),RGB(201,88,0),RGB(209,32,123)};
    return (theme.light?day:night)[j];
}
struct Pt {float x,y;};
template<size_t N> bool poly(float x,float y,const Pt (&v)[N]){
    bool inside=false;
    for(size_t i=0,k=N-1;i<N;k=i++){
        Pt a=v[k],b=v[i];
        if((a.y>y)!=(b.y>y) && x<(b.x-a.x)*(y-a.y)/(b.y-a.y)+a.x)inside=!inside;
    }
    return inside;
}
bool shape(int id,float x,float y){
    auto ball=[](float x,float y,float r){return x*x+y*y<=r*r;};
    switch(id){
    case 1:{
        constexpr Pt bolt[]={{12,1},{20,1},{14,9.5f},{22,9.5f},{5,23.5f},{10,14},{2,14}};
        return poly(x,y,bolt);
    }
    case 2:return ball(x-12,y-12,10.6f) && !ball(x-16.8f,y-7.1f,9.2f);
    case 3:{
        // The guide bar, chain teeth, motor body, front guard and rear grip.
        float u=(x-10)*.80f-(y-14)*.60f;
        float v=(x-10)*.60f+(y-14)*.80f;
        bool blade=(u>=1 && u<=12 && std::abs(v)<2.65f)||ball(u-12,v,2.65f);
        bool teeth=u>3 && u<12 && std::abs(v)<3.55f && std::fmod(u,2.8f)<1.35f;
        bool guard=u>1 && u<2.9f && v>-6.9f && v<3.4f;
        bool motor=x>3.5f && x<13.2f && y>11.5f && y<20.4f;
        bool loop=x>1 && x<7 && y>13 && y<21.5f && !(x>2.5f && x<5.4f && y>14.7f && y<19.6f);
        bool handle=x>5 && x<11 && y>8 && y<13 && !(x>6.6f && x<9.5f && y>9.5f && y<12);
        return blade||teeth||guard||motor||loop||handle;
    }
    case 4:{
        // A pair of notes for Pop. The solid heads and beam fill on selection.
        bool heads=ball((x-5.6f)*.85f,y-18.1f,3.75f)||ball((x-16.25f)*.85f,y-15.75f,3.75f);
        bool stems=(x>=8.2f && x<=10 && y>=5 && y<=18.2f)||
                   (x>=18.9f && x<=20.7f && y>=3 && y<=15.8f);
        float line=6.8f-.23f*x;
        return heads||stems||(x>=8.2f && x<=20.7f && y>=line && y<=line+5.1f);
    }
    case 5:{
        float d=std::abs(x-12);
        return ball(d-4.85f,y-8.55f,5.75f) || (y>=8.5f && y<=21.8f && d<=(21.8f-y)*.91f && d<=10.6f);
    }
    }
    return false;
}
struct Mask{
    int n=0;
    std::vector<BYTE> alpha;
    void build(int id,bool filled,int size){
        n=size;alpha.assign(n*n,0);
        const float step=24.f/(4*n);
        for(int y=0;y<n*4;y++)for(int x=0;x<n*4;x++){
            float u=(x+.5f)*step,v=(y+.5f)*step;
            if(!shape(id,u,v))continue;
            bool mark=filled;
            static constexpr float r=1.7f,d=1.2f;
            if(!filled)mark=!shape(id,u+r,v)||!shape(id,u-r,v)||!shape(id,u,v+r)||!shape(id,u,v-r)||
                !shape(id,u+d,v+d)||!shape(id,u-d,v+d)||!shape(id,u+d,v-d)||!shape(id,u-d,v-d);
            if(id==3 && filled && std::abs(u-8)<2.9f && v>14 && v<15.5f)mark=false;
            if(mark)alpha[y/4*n+x/4]++;
        }
    }
};
void paint(HDC dc,RECT rect,int id,bool filled,COLORREF background){
    static Mask masks[6][2];
    auto& m=masks[id][filled];
    int n=px(id==3?21:18);
    if(m.n!=n)m.build(id,filled,n);
    COLORREF c=color(id);
    DWORD lut[17];
    for(int i=0;i<=16;i++){
        COLORREF t=mix(c,background,(filled?100:87)*i/16);
        lut[i]=RGB(GetBValue(t),GetGValue(t),GetRValue(t));
    }
    static std::vector<DWORD> raster;
    raster.resize(n*n);
    for(int i=0;i<n*n;i++)raster[i]=lut[m.alpha[i]];
    BITMAPINFO bi{};bi.bmiHeader={sizeof(BITMAPINFOHEADER),n,-n,1,32,BI_RGB};
    SetDIBitsToDevice(dc,(rect.left+rect.right-n)/2,(rect.top+rect.bottom-n)/2,n,n,0,0,0,n,raster.data(),&bi,DIB_RGB_COLORS);
}
}
