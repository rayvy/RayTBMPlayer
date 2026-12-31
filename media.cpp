#include <windows.h>
#include <systemmediatransportcontrolsinterop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.h>
#include <string>
using namespace winrt::Windows::Media;
static SystemMediaTransportControls session{nullptr};
static winrt::event_token token;
void initMedia(HWND w) try {
    auto factory=winrt::get_activation_factory<SystemMediaTransportControls,ISystemMediaTransportControlsInterop>();
    winrt::check_hresult(factory->GetForWindow(w,winrt::guid_of<SystemMediaTransportControls>(),winrt::put_abi(session)));
    session.IsPlayEnabled(true);
    session.IsPauseEnabled(true);
    session.IsNextEnabled(true);
    session.IsPreviousEnabled(true);
    session.IsStopEnabled(true);
    token=session.ButtonPressed([w](auto const&,SystemMediaTransportControlsButtonPressedEventArgs const& args){
        using B=SystemMediaTransportControlsButton;
        int id=-1;
        switch(args.Button()){
            case B::Previous:id=0;break;
            case B::Next:id=2;break;
            case B::Stop:id=3;break;
            case B::Play:id=4;break;
            case B::Pause:id=5;break;
            default:return;
        }
        PostMessage(w,WM_APP+2,id,0);
    });
    session.IsEnabled(true);
    SetProp(w,L"SystemMedia",(HANDLE)1);
} catch(winrt::hresult_error const& e) {
    SetProp(w,L"MediaError",(HANDLE)(UINT_PTR)(unsigned)e.code().value);
}
void updateMedia(const std::wstring& title,int state) try {
    static std::wstring last;
    static int old=-1;
    if(!session || (old==state && last==title))return;
    using S=MediaPlaybackStatus;
    session.PlaybackStatus(state==2?S::Playing:state==1?S::Paused:S::Stopped);
    auto display=session.DisplayUpdater();
    display.Type(MediaPlaybackType::Music);
    display.MusicProperties().Title(title);
    display.Update();
    old=state;last=title;
} catch(...) {}
void stopMedia() try {
    if(session){session.ButtonPressed(token);session.IsEnabled(false);session=nullptr;}
} catch(...) {}
