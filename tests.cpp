#define TESTING
#include "player.cpp"
#include <cassert>
#include <cstdio>
int wmain(int argc,wchar_t** argv){
    assert(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)));
    assert(SUCCEEDED(MFStartup(MF_VERSION)));
    assert(!supported(L"x.m3u") && supported(L"x.FLAC"));
    assert(!localTrack(L"C:\\Music",L"C:\\Other\\x.mp3"));
    assert(hit(220,12)==0 && hit(260,12)==1 && hit(300,12)==2);
    store=fs::temp_directory_path()/(L"RayTBM-test-"+std::to_wstring(GetCurrentProcessId())+L".dat");
    assert(!fs::exists(store));
    lists[L"Ночной плейлист"].insert(L"альбом\\трек.flac");
    lists[L"Пустой список"];
    auto original=lists;
    save();lists.clear();load();
    assert(lists.contains(fav));
    lists.erase(fav);
    assert(original==lists);
    fs::remove(store);
    assert(!localTrack(L"C:\\Music",L"C:\\Music\\..\\Other\\test.mp3"));
    duration=1000;assert(hit(80,height-1)==3);
    assert(hit(80,10)==4);
    puts("Playlist persistence, library and widget checks passed");
    int failures=0;
    for(int i=1;i<argc;i++){
        Audio a;
        size_t bytes=0;
        if(fs::path(argv[i]).filename()==L"silence.wav"){
            assert(a.open(argv[i]));
            a.toggle();assert(a.paused);
            a.seek(250);a.toggle();assert(!a.paused);
            auto start=GetTickCount64();
            while(!a.tick() && GetTickCount64()-start<3500) Sleep(10);
            printf("device test pos=%d, eof=%d, failure=%d\n",a.pos,a.eof,a.failed);
            assert(a.eof && !a.failed && a.pos>500);
            continue;
        }
        if(a.open(argv[i],true)){
            Audio::Block b;
            for(int j=0;!a.eof && j<200;j++)if(a.decode(b))bytes+=b.data.size();
        }
        printf("%ls %zu bytes PCM, %d ms, error=%d\n",fs::path(argv[i]).extension().c_str(),bytes,a.duration,a.failed);
        if(!bytes || a.failed)failures++;
    }
    MFShutdown();CoUninitialize();
    return failures;
}


