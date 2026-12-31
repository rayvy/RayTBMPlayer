#pragma once
#include <thread>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <propkey.h>
#include <propvarutil.h>
#include <wincodec.h>
#include <shobjidl.h>
struct Tags { Str title,artist; };
struct Artwork {
    static constexpr int side=112;
    std::vector<DWORD> pixels;
};
using Wave=std::array<unsigned char,512>;
struct Preview { Artwork art; Wave wave{}; bool ready=false; };
struct Stamp {
    uint64_t time=0,size=0;
    Str date;
};
std::map<fs::path,Stamp> dates;
Stamp timestamp(const fs::path& file){
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if(!GetFileAttributesEx(file.c_str(),GetFileExInfoStandard,&a))return {};
    FILETIME local{};SYSTEMTIME st{};
    FileTimeToLocalFileTime(&a.ftLastWriteTime,&local);
    FileTimeToSystemTime(&local,&st);
    wchar_t s[32]{};
    swprintf(s,32,L"%02d.%02d.%02d",st.wDay,st.wMonth,st.wYear%100);
    return {(uint64_t(a.ftLastWriteTime.dwHighDateTime)<<32)|a.ftLastWriteTime.dwLowDateTime,
        (uint64_t(a.nFileSizeHigh)<<32)|a.nFileSizeLow,s};
}
void sortByDate(std::vector<fs::path>& files){
    std::sort(files.begin(),files.end(),[](auto& a,auto& b){
        auto ta=dates.at(a).time,tb=dates.at(b).time;
        return ta==tb?a<b:(prefs.newest?ta>tb:ta<tb);
    });
}
Tags readTags(const fs::path& p, Artwork* art=nullptr){
    ComPtr<IPropertyStore> props;
    if(FAILED(SHGetPropertyStoreFromParsingName(p.c_str(),nullptr,GPS_HANDLERPROPERTIESONLY,IID_PPV_ARGS(&props))))return {};
    auto read=[&](const PROPERTYKEY& key){
        PROPVARIANT v{};PWSTR str=nullptr;Str s;
        if(SUCCEEDED(props->GetValue(key,&v)) && SUCCEEDED(PropVariantToStringAlloc(v,&str)) && str)s=str;
        CoTaskMemFree(str);PropVariantClear(&v);
        return s;
    };
    Tags t{read(PKEY_Title),read(PKEY_Music_Artist)};
    if(!art)return t;
    PROPVARIANT v{};
    if(SUCCEEDED(props->GetValue(PKEY_ThumbnailStream,&v)) && v.vt==VT_STREAM && v.pStream){
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICBitmapScaler> scaler;
        ComPtr<IWICFormatConverter> converter;
        constexpr int n=Artwork::side;
        if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) &&
           SUCCEEDED(factory->CreateDecoderFromStream(v.pStream,nullptr,WICDecodeMetadataCacheOnDemand,&decoder)) &&
           SUCCEEDED(decoder->GetFrame(0,&frame)) && SUCCEEDED(factory->CreateBitmapScaler(&scaler)) &&
           SUCCEEDED(scaler->Initialize(frame.Get(),n,n,WICBitmapInterpolationModeFant)) &&
           SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
           SUCCEEDED(converter->Initialize(scaler.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))){
            art->pixels.resize(n*n);
            if(FAILED(converter->CopyPixels(nullptr,n*4,n*n*4,(BYTE*)art->pixels.data())))art->pixels.clear();
        }
    }
    PropVariantClear(&v);
    return t;
}
struct Analysis {
    std::mutex lock;
    std::condition_variable cv;
    std::thread thread;
    std::atomic<unsigned> generation{0};
    bool ending=false,pending=false;
    fs::path source,root,cache;
    std::vector<fs::path> catalog;
    size_t cursor=0;
    std::map<fs::path,Tags> tags;
    Preview result;
    std::atomic<bool> dirty=false,artDirty=false;
    void start(fs::path dir,fs::path data){
        root=dir;cache=data/L"Waveforms";
        std::error_code ec;fs::create_directories(cache,ec);
        thread=std::thread([this]{run();});
    }
    using Key=std::array<uint64_t,3>;
    std::map<fs::path,Key> keys;
    void cacheTags(){
        std::vector<std::pair<Key,Tags>> copy;
        {
            std::lock_guard guard(lock);
            if(cursor!=catalog.size())return;
            for(auto& [file,t]:tags)if(keys.contains(file))copy.emplace_back(keys.at(file),t);
        }
        auto dir=cache.parent_path();
        auto tmp=dir/L"tags.tmp";
        std::ofstream out(tmp,std::ios::binary);
        for(auto& [key,t]:copy){
            out.write((char*)key.data(),sizeof key);
            for(auto str:{&t.title,&t.artist}){
                uint16_t n=uint16_t(std::min<size_t>(4096,str->size()));
                out.write((char*)&n,2);
                out.write((char*)str->data(),n*2);
            }
        }
        out.close();
        if(out)MoveFileEx(tmp.c_str(),(dir/L"tags.bin").c_str(),MOVEFILE_REPLACE_EXISTING);
    }
    void index(const std::vector<fs::path>& files){
        std::map<Key,Tags> saved;
        std::ifstream in(cache.parent_path()/L"tags.bin",std::ios::binary);
        Key key{};
        while(in && in.tellg()<16*1024*1024 && in.read((char*)key.data(),sizeof key)){
            Tags t;
            for(auto str:{&t.title,&t.artist}){
                uint16_t n=0;
                if(!in.read((char*)&n,2) || n>4096){in.setstate(std::ios::failbit);break;}
                str->resize(n);
                in.read((char*)str->data(),2*n);
            }
            if(in)saved.emplace(key,std::move(t));
        }
        std::lock_guard guard(lock);
        cursor=0;catalog.clear();keys.clear();tags.clear();
        for(auto& f:files){
            auto& stamp=dates.at(f);
            Key k{std::hash<Str>{}(f.native()),stamp.time,stamp.size};
            keys.emplace(f,k);
            auto item=saved.find(k);
            if(item!=saved.end())tags.emplace(f,std::move(item->second));
            else catalog.push_back(f);
        }
        dirty=true;cv.notify_one();
    }
    void select(fs::path f){
        std::lock_guard guard(lock);
        generation++;source=f;result={};pending=!f.empty();cv.notify_one();
    }
    Tags get(const fs::path& p){
        std::lock_guard guard(lock);
        auto i=tags.find(p);return i==tags.end()?Tags{}:i->second;
    }
    void stop(){
        {std::lock_guard guard(lock);ending=true;generation++;cv.notify_one();}
        if(thread.joinable())thread.join();
    }
    bool waveform(const fs::path& file,unsigned id,Wave& wave){
        auto s=timestamp(file);
        auto filename=cache/(L"r2-"+std::to_wstring(std::hash<Str>{}(file.native()))+L"-"+
            std::to_wstring(s.time)+L"-"+std::to_wstring(s.size)+L".bin");
        std::ifstream in(filename,std::ios::binary);
        if(in.read((char*)wave.data(),wave.size()))return true;
        in.close();
        Audio src;
        if(!src.open(file,true) || src.duration<=0 || src.duration>3600000)return false;
        uint64_t total=uint64_t(src.duration)*src.rate/1000,offset=0;
        if(!total)return false;
        std::array<double,512> energy{};
        std::array<unsigned,512> count{};
        Audio::Block block;
        int stride=src.bytes*src.channels;
        float scale=std::ldexp(1.f,1-src.bytes*8);
        int iteration=0;
        while(!src.eof && id==generation){
            if(!src.decode(block))continue;
            size_t n=block.data.size()/stride;
            for(size_t i=0;i<n;i+=12){
                auto k=std::min<uint64_t>(511,(offset+i)*512/total);
                float v=pcm(&block.data[i*stride],src.bytes)*scale;
                energy[k]+=v*v;count[k]++;
            }
            offset+=n;
            if(++iteration%96==0)Sleep(2);
        }
        if(generation!=id || src.failed || !offset)return false;
        double peak=.000001;
        for(int k=0;k<512;k++){
            energy[k]=std::sqrt(energy[k]/std::max(1u,count[k]));
            peak=std::max(peak,energy[k]);
        }
        auto sorted=energy;
        std::sort(sorted.begin(),sorted.end());
        // Map the quiet and loud parts of this recording to the small taskbar scale.
        double ceiling=std::max(peak*.45,sorted[506]);
        double floor=std::min(ceiling*.70,sorted[25]*.84);
        for(int k=0;k<512;k++){
            double z=std::clamp((energy[k]-floor)/(ceiling-floor),0.,1.);
            wave[k]=BYTE(255*(.82*z+.18*std::min(1.,energy[k]/ceiling)));
        }
        std::ofstream(filename,std::ios::binary).write((char*)wave.data(),wave.size());
        return true;
    }
    void run(){
        CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
        for(;;){
            fs::path file;bool selected,finish;unsigned id;
            {
                std::unique_lock guard(lock);
                cv.wait(guard,[&]{return ending || pending || cursor<catalog.size();});
                if(ending)break;
                selected=pending;pending=false;id=generation;
                file=selected?source:catalog[cursor++];
                finish=!selected && cursor==catalog.size();
            }
            if(!localTrack(root,file))continue;
            Artwork cover;
            auto info=readTags(file,selected?&cover:nullptr);
            {
                std::lock_guard guard(lock);
                tags[file]=std::move(info);
                if(selected && generation==id){result.art=std::move(cover);artDirty=true;}
                dirty=true;
            }
            if(selected){
                Wave wave{};
                if(generation==id && waveform(file,id,wave)){
                    std::lock_guard guard(lock);
                    if(generation==id){result.wave=wave;result.ready=true;artDirty=true;}
                }
            }else if(finish)cacheTags();else Sleep(2);
        }
        CoUninitialize();
    }
};
Analysis analysis;
Preview preview;
