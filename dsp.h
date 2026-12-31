#pragma once
#include <cmath>
#include <cstring>
#include <cstdint>

constexpr int levels[]{5,30,50,150,500,1000};
constexpr LPCWSTR levelNames[]{L"0.5%",L"3%",L"5%",L"15%",L"50%",L"100%"};
struct Preferences {
    int volume=1;
    bool newest=true,metadata=true,spectrum=false;
    void load(const fs::path& path) {
        auto read=[&](LPCWSTR k,int def){return int(GetPrivateProfileInt(L"Player",k,def,path.c_str()));};
        volume=std::clamp(read(L"VolumePreset",1),0,5);
        newest=read(L"NewestFirst",1);
        metadata=read(L"Metadata",1);
        spectrum=read(L"Spectrum",0);
    }
    void save(const fs::path& path)const {
        auto write=[&](LPCWSTR k,int v){WritePrivateProfileString(L"Player",k,std::to_wstring(v).c_str(),path.c_str());};
        write(L"VolumePreset",volume);
        write(L"NewestFirst",newest);
        write(L"Metadata",metadata);
        write(L"Spectrum",spectrum);
    }
};
Preferences prefs;
inline int32_t pcm(const char* p,int bytes) {
    if(bytes==1)return int((unsigned char)*p)-128;
    uint32_t raw=0;
    memcpy(&raw,p,bytes);
    int shift=32-bytes*8;
    return int32_t(raw<<shift)>>shift;
}
// Linear gain applied to our own signed PCM only, before queuing it to waveOut.
inline void attenuate(std::vector<char>& data,int bytes,int gain) {
    if(gain==1000)return;
    for(size_t i=0;i+bytes<=data.size();i+=bytes){
        auto p=data.data()+i;
        int v=int(int64_t(pcm(p,bytes))*gain/1000);
        if(bytes==1)v+=128;
        memcpy(p,&v,bytes);
    }
}
struct Meter {
    static constexpr int bands=7;
    std::array<float,bands> values{};
    ULONGLONG next=0;
    // Seven logarithmically spaced Goertzel bins, capped at 20 analyses/s.
    void sample(const std::vector<char>& data,int bytes,int channels,int rate){
        if(!prefs.spectrum || GetTickCount64()<next)return;
        next=GetTickCount64()+50;
        int stride=bytes*channels;
        int n=std::min(1024,int(data.size()/stride));
        if(n<16)return;
        float mono[1024],scale=std::ldexp(1.f,1-bytes*8);
        for(int i=0;i<n;i++)mono[i]=pcm(&data[i*stride],bytes)*scale;
        constexpr float hz[]{75,160,330,700,1500,3400,7600};
        for(int k=0;k<bands;k++){
            float coeff=2*std::cos(6.2831853f*hz[k]/rate),a=0,b=0;
            for(int i=0;i<n;i++){
                float y=mono[i]+coeff*a-b;
                b=a;a=y;
            }
            float power=std::max(0.f,a*a+b*b-coeff*a*b);
            float v=std::clamp(std::log1p(220*std::sqrt(power)/n)/3.4f,0.f,1.f);
            values[k]=std::max(v,values[k]*.79f);
        }
    }
};
