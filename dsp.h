#pragma once
#include <cmath>
#include <cstring>
#include <cstdint>

constexpr int levels[]{5,30,50,150,500,1000};
constexpr LPCWSTR levelNames[]{L"0.5%",L"3%",L"5%",L"15%",L"50%",L"100%"};
struct Preferences {
    int volume=1;
    bool newest=true,metadata=true,spectrum=false;
    bool shuffle=false;
    int repeat=0; // off, one, all
    void load(const fs::path& path) {
        auto read=[&](LPCWSTR k,int def){return int(GetPrivateProfileInt(L"Player",k,def,path.c_str()));};
        volume=std::clamp(read(L"VolumePreset",1),0,5);
        newest=read(L"NewestFirst",1);
        metadata=read(L"Metadata",1);
        shuffle=read(L"Shuffle",0);
        repeat=std::clamp(read(L"Repeat",0),0,2);
        spectrum=read(L"Spectrum",0);
    }
    void save(const fs::path& path)const {
        auto write=[&](LPCWSTR k,int v){WritePrivateProfileString(L"Player",k,std::to_wstring(v).c_str(),path.c_str());};
        write(L"VolumePreset",volume);
        write(L"NewestFirst",newest);
        write(L"Metadata",metadata);
        write(L"Shuffle",shuffle);
        write(L"Repeat",repeat);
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

#include <complex>
struct Meter {
    static constexpr int bands=40,N=2048;
    using Complex=std::complex<float>;
    std::array<float,bands> values{};
    struct Tables{
        std::array<Complex,N/2> twiddle;
        std::array<float,N> window;
        Tables(){
            for(int i=0;i<N;i++){
                float a=6.2831853f*i/N;
                window[i]=.5f-.5f*std::cos(a);
                if(i<N/2)twiddle[i]={std::cos(a),-std::sin(a)};
            }
        }
    };
    // One Hann-windowed FFT at the device cursor, independent of decoder packet size.
    void analyze(const std::array<float,N>& mono,int rate){
        static const Tables lut;
        std::array<Complex,N> z;
        for(int i=0,j=0;i<N;i++){
            z[j]=mono[i]*lut.window[i];
            int bit=N/2;
            while(bit && (j&bit)){j^=bit;bit>>=1;}
            j|=bit;
        }
        for(int len=2;len<=N;len*=2){
            int half=len/2;
            for(int i=0;i<N;i+=len)for(int j=0;j<half;j++){
                auto t=z[i+j+half]*lut.twiddle[j*(N/len)];
                z[i+j+half]=z[i+j]-t;
                z[i+j]+=t;
            }
        }
        int end=std::clamp(int(16200.f*N/rate),bands+2,N/2);
        int lo=1;
        for(int i=0;i<bands;i++){
            float f=(i+1.f)/bands;
            int hi=std::clamp(int(std::round(std::pow(float(end),f))),lo+1,end);
            float power=0;
            for(int j=lo;j<hi;j++)power=std::max(power,std::norm(z[j]));
            float db=10.f*std::log10(power*(16.f/(N*N))+1e-11f);
            float target=std::clamp((db+58.f+12.f*f)/53.f,0.f,1.f);
            values[i]+=(target-values[i])*(target>values[i]?.92f:.38f);
            lo=hi;
        }
    }
};
