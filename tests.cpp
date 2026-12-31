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
    assert(prefs.metadata && prefs.newest && prefs.volume==1 && !prefs.spectrum);
    for(int n=1;n<=4;n++){
        for(auto gain:levels){
            std::vector<char> block(n*2);
            int input=1<<(8*n-2);
            int a=input+(n==1?128:0),b=-input+(n==1?128:0);
            memcpy(block.data(),&a,n);memcpy(block.data()+n,&b,n);
            attenuate(block,n,gain);
            int expected=int(int64_t(input)*gain/1000);
            assert(pcm(block.data(),n)==expected && pcm(block.data()+n,n)==-expected);
        }
    }
    Preferences modified{0,false,false,true};modified.save(store);
    Preferences restored;restored.load(store);fs::remove(store);
    assert(restored.volume==0 && !restored.metadata && restored.spectrum && !restored.newest);
    dates[L"first"].time=100;dates[L"last"].time=101;
    std::vector<fs::path> tracks={L"first",L"last"};
    sortByDate(tracks);assert(tracks.front()==L"last");
    prefs.newest=false;sortByDate(tracks);assert(tracks.front()==L"first");prefs.newest=true;
    height=30;duration=10000;
    assert(hit(65,19)==3 && hit(65,15)==4 && hit(10,28)==4);
    assert(seekAt(0)==0 && seekAt(202)==duration && panelSeek(94)==0 && panelSeek(317)==duration);
    prefs.spectrum=true;
    assert(hit(255,10)==0 && hit(295,10)==1 && hit(335,10)==2);
    Meter meter;
    std::vector<char> sound(2048);
    for(int i=0;i<1024;i++){
        int16_t x=int16_t(30000*std::sin(6.2831853*700*i/44100));
        memcpy(&sound[2*i],&x,2);
    }
    meter.sample(sound,2,1,44100);
    assert(meter.values[3]>.8 && meter.values[3]>meter.values[6]);
    prefs.spectrum=false;
    puts("PCM gain, preferences, date, seek targets and spectrum checks passed");
    {
        auto tmp=fs::temp_directory_path()/(L"RayTags-"+std::to_wstring(GetCurrentProcessId()));
        assert(fs::create_directory(tmp));
        Analysis probe;
        probe.cache=tmp/L"Waveforms";
        probe.index(tracks);
        probe.tags[L"first"]={L"Name",L"Artist"};
        probe.tags[L"last"]={L"Title",L"Band"};
        probe.cursor=tracks.size();
        probe.cacheTags();
        probe.index(tracks);
        assert(probe.catalog.empty() && probe.get(L"last").artist==L"Band");
        dates[L"first"].time++;
        probe.index(tracks);
        assert(probe.catalog.size()==1 && probe.catalog.front()==L"first");
        fs::remove(tmp/L"tags.bin");fs::remove(tmp);
        puts("Tag cache and invalidation passed");
    }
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
