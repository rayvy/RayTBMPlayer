#pragma once
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <mmsystem.h>
#include <array>
#include <vector>
#include <filesystem>
#include <fstream>
#include <shlobj.h>
#include <algorithm>
using Microsoft::WRL::ComPtr;
namespace fs=std::filesystem;
using Str=std::wstring;

inline bool supported(fs::path p) {
    Str ext=p.extension();
    for(auto e:{L".wav",L".mp3",L".mp4",L".m4a",L".aac",L".flac"})
        if (!_wcsicmp(ext.c_str(),e)) return true;
    return false;
}
inline bool localTrack(const fs::path& root,const fs::path& path) {
    if(root.empty() || !supported(path)) return false;
    auto rel=path.lexically_relative(root);
    if(rel.empty() || rel.is_absolute()) return false;
    auto cur=root;
    for(auto component:rel) {
        if(component==L".." || component==L"." || component.native().find(L':')!=Str::npos) return false;
        cur/=component;
        auto attr=GetFileAttributesW(cur.c_str());
        if(attr==INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    }
    return !(GetFileAttributesW(cur.c_str()) & FILE_ATTRIBUTE_DIRECTORY);
}
#include "dsp.h"
struct Audio {
    Meter meter;
    int bytes=2,channels=2;
    ComPtr<IMFSourceReader> reader;
    HWAVEOUT out=nullptr;
    struct Block { WAVEHDR hdr{}; std::vector<char> data; uint64_t first=0; int gain=30; };
    std::array<Block,10> blocks;
    int duration=0,pos=0;
    bool paused=false,eof=false,failed=false;
    DWORD rate=0;
    uint64_t written=0,played=0;
    int base=0;
    void spectrum(){
        if(!out || paused || !prefs.spectrum)return;
        std::array<float,Meter::N> mono{};
        const size_t stride=bytes*channels;
        // Keep the samples in waveOut's existing buffers. Recover the pre-volume level.
        for(auto& b:blocks){
            if(!(b.hdr.dwFlags & WHDR_INQUEUE))continue;
            uint64_t begin=std::max(played,b.first);
            uint64_t end=std::min(played+Meter::N,b.first+b.data.size()/stride);
            const float gain=std::ldexp(1000.f/b.gain,1-bytes*8);
            for(auto i=begin;i<end;i++){
                auto p=b.data.data()+(i-b.first)*stride;
                float v=pcm(p,bytes)*gain;
                if(channels>=2)v=.55f*v+.45f*pcm(p+bytes,bytes)*gain;
                mono[i-played]=v;
            }
        }
        meter.analyze(mono,rate);
    }
    static constexpr DWORD stream=MF_SOURCE_READER_FIRST_AUDIO_STREAM;
    void flush() {
        written=played=0;meter={};
        if (!out) return;
        waveOutReset(out);
        for(auto& b:blocks) {
            if(b.hdr.dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(out,&b.hdr,sizeof b.hdr);
            b.hdr={};
        }
    }
    void close() {
        flush();
        if(out) waveOutClose(out);
        out=nullptr;
        reader.Reset();
        paused=eof=failed=false;meter={};
        pos=base=duration=0;
    }
    ~Audio(){close();}
    bool open(const fs::path& file,bool decodeOnly=false) {
        close();
        ComPtr<IMFMediaType> type,actual;
        if(FAILED(MFCreateSourceReaderFromURL(file.c_str(),nullptr,&reader)) ||
           FAILED(reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE)) ||
           FAILED(reader->SetStreamSelection(stream,TRUE)) ||
           FAILED(MFCreateMediaType(&type)) ||
           FAILED(type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio)) ||
           FAILED(type->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_PCM)) ||
           FAILED(reader->SetCurrentMediaType(stream,nullptr,type.Get())) ||
           FAILED(reader->GetCurrentMediaType(stream,&actual))) return false;
        PROPVARIANT v{};
        if(SUCCEEDED(reader->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE,MF_PD_DURATION,&v))
           && v.vt==VT_UI8) duration=int(v.uhVal.QuadPart/10000);
        PropVariantClear(&v);
        WAVEFORMATEX* fmt=nullptr;
        UINT32 size=0;
        if(FAILED(MFCreateWaveFormatExFromMFMediaType(actual.Get(),&fmt,&size))) return false;
        rate=fmt->nSamplesPerSec;
        bytes=fmt->wBitsPerSample/8;
        channels=fmt->nChannels;
        if(bytes<1 || bytes>4 || !channels || !rate || bytes*channels!=fmt->nBlockAlign){
            CoTaskMemFree(fmt);
            return false;
        }
        bool ok=decodeOnly || waveOutOpen(&out,WAVE_MAPPER,fmt,0,0,CALLBACK_NULL)==MMSYSERR_NOERROR;
        CoTaskMemFree(fmt);
        return ok;
    }
    bool decode(Block& b) {
        DWORD flags=0;
        ComPtr<IMFSample> sample;
        if(FAILED(reader->ReadSample(stream,0,nullptr,&flags,nullptr,&sample)) ||
           flags & (MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)) {
            failed=eof=true;
            return false;
        }
        eof=flags & MF_SOURCE_READERF_ENDOFSTREAM;
        if(!sample) return false;
        ComPtr<IMFMediaBuffer> buf;
        BYTE* p=nullptr;
        DWORD n=0;
        if(FAILED(sample->ConvertToContiguousBuffer(&buf)) || FAILED(buf->Lock(&p,nullptr,&n))) {
            failed=eof=true;
            return false;
        }
        b.data.assign(p,p+n);
        buf->Unlock();
        return n!=0;
    }
    bool tick() {
        if(!out || paused) return false;
        int pending=0;
        for(auto& b:blocks) {
            auto& h=b.hdr;
            if(h.dwFlags & WHDR_INQUEUE){++pending;continue;}
            if(h.dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(out,&h,sizeof h);
            h={};
            if(eof || !decode(b)) continue;
            b.first=written;b.gain=levels[prefs.volume];
            written+=b.data.size()/(bytes*channels);
            attenuate(b.data,bytes,levels[prefs.volume]);
            h.lpData=b.data.data();
            h.dwBufferLength=DWORD(b.data.size());
            if(waveOutPrepareHeader(out,&h,sizeof h) || waveOutWrite(out,&h,sizeof h)) {
                failed=eof=true;
                break;
            }
            ++pending;
        }
        MMTIME t{};
        t.wType=TIME_SAMPLES;
        if(!waveOutGetPosition(out,&t,sizeof t) && rate){
            if(t.wType==TIME_SAMPLES)played=t.u.sample;
            else if(t.wType==TIME_BYTES)played=t.u.cb/(bytes*channels);
            else if(t.wType==TIME_MS)played=uint64_t(t.u.ms)*rate/1000;
            pos=base+int(1000ULL*played/rate);
        }
        return eof && !pending;
    }
    void seek(int ms) {
        if(!out || duration<=0) return;
        PROPVARIANT v{};
        v.vt=VT_I8;
        v.hVal.QuadPart=10000LL*ms;
        if(SUCCEEDED(reader->SetCurrentPosition(GUID_NULL,v))) {
            flush();
            base=pos=ms;
            eof=false;
        }
    }
    void toggle() {
        if(out && !(paused?waveOutRestart(out):waveOutPause(out))) paused=!paused;
    }
};
