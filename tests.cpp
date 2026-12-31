#define TESTING
#include "player.cpp"
#include <cassert>
#include <cstdio>
#include "regression.h"
int wmain(int argc,wchar_t** argv){
    if(argc==2 && Str(argv[1])==L"--status")return runningStatus();
    assert(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)));
    assert(SUCCEEDED(MFStartup(MF_VERSION)));
    if(argc>=2 && Str(argv[1])==L"--metadata"){
        int failures=testMetadata(argc,argv);
        MFShutdown();CoUninitialize();return failures;
    }
    assert(!supported(L"x.m3u") && supported(L"x.FLAC"));
    assert(!localTrack(L"C:\\Music",L"C:\\Other\\x.mp3"));
    for(int i=0;i<5;i++)assert(hit(225+34*i,12)==i);
    store=fs::temp_directory_path()/(L"RayTBM-test-"+std::to_wstring(GetCurrentProcessId())+L".dat");
    assert(!fs::exists(store));
    load();assert(lists.size()==5);
    for(int i=1;i<6;i++){
        assert(lists[tabs[i]].empty());
        assert(membershipAt(300-136+(i-1)*30,300)==i);
    }
    lists[tabs[1]].insert(L"альбом\\трек.flac");
    lists[tabs[5]].insert(L"альбом\\трек.flac");
    auto original=lists;
    save();lists.clear();load();
    assert(original==lists);
    fs::remove(store);
    queue={L"one",L"two",L"three"};
    current=L"three";
    assert(nextFile(1,true).empty());
    prefs.repeat=1;assert(nextFile(1,true)==current && nextFile(1,false)==L"one");
    prefs.repeat=2;assert(nextFile(1,true)==L"one");
    prefs.shuffle=true;
    orderQueue(current);
    assert(queue.front()==current);
    assert(std::set<fs::path>(queue.begin(),queue.end()).size()==3);
    current=queue.back();assert(nextFile(1,true)!=current);
    queue.clear();current.clear();prefs={};
    assert(!localTrack(L"C:\\Music",L"C:\\Music\\..\\Other\\test.mp3"));
    duration=1000;assert(hit(80,height-1)==5);
    assert(hit(80,10)==5);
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
    Preferences modified{0,false,false,true,true,2};modified.save(store);
    Preferences restored;restored.load(store);fs::remove(store);
    assert(restored.volume==0 && !restored.metadata && restored.spectrum && !restored.newest);
    dates[L"first"].time=100;dates[L"last"].time=101;
    std::vector<fs::path> tracks={L"first",L"last"};
    sortByDate(tracks);assert(tracks.front()==L"last");
    prefs.newest=false;sortByDate(tracks);assert(tracks.front()==L"first");prefs.newest=true;
    height=30;duration=10000;
    assert(hit(65,19)==5 && hit(65,15)==5 && hit(10,28)==5);
    assert(panelSeek(94)==0 && panelSeek(397)==duration);
    prefs.spectrum=true;
    for(int i=0;i<5;i++)assert(hit(393+34*i,10)==i);
    Meter meter;
    std::array<float,Meter::N> samples{};
    auto tone=[&](int hz){
        for(int i=0;i<Meter::N;i++)samples[i]=.85f*std::sin(6.2831853*hz*i/44100.);
        meter.analyze(samples,44100);
        return std::max_element(meter.values.begin(),meter.values.end())-meter.values.begin();
    };
    auto bass=tone(90),treble=tone(9000);
    assert(bass<7 && treble>32 && meter.values[treble]>.8f);
    for(int i=0;i<16;i++)tone(0);
    assert(*std::max_element(meter.values.begin(),meter.values.end())<.005f);
    puts("Repeat, shuffle, membership, bass/treble and silence checks passed");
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
        fs::remove(tmp/L"tags-v2.bin");fs::remove(tmp);
        puts("Tag cache and invalidation passed");
    }
    testQuick();testBadges();testSurface();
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
