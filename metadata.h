#pragma once
#include <fileref.h>
#include <mp4file.h>
#include <tfilestream.h>
#include <tpropertymap.h>
#include <tvariant.h>
#include <tbytevector.h>
namespace Metadata {
constexpr int count=6;
constexpr const char* keys[]{"TITLE","ARTIST","ALBUM","GENRE","DATE","TRACKNUMBER"};
using Fields=std::array<Str,count>;
using Bytes=TagLib::ByteVector;
struct Record {Fields fields{};Bytes image;};
inline fs::path sidecars;
inline bool localOnly(const fs::path& p){return !_wcsicmp(p.extension().c_str(),L".aac");}
inline fs::path sidecar(const fs::path& p){
    auto stamp=timestamp(p);
    return sidecars/(std::to_wstring(std::hash<Str>{}(p.native()))+L"-"+
        std::to_wstring(stamp.time)+L"-"+std::to_wstring(stamp.size)+L".dat");
}
inline bool readSidecar(const fs::path& file,Record& rec,bool image){
    std::ifstream in(file,std::ios::binary);
    rec=Record{};
    for(auto& field:rec.fields){
        uint32_t n=0;
        if(!in.read((char*)&n,4) || n>65536)return false;
        field.resize(n);if(!in.read((char*)field.data(),n*2))return false;
    }
    if(!image)return true;
    uint32_t bytes=0;
    if(!in.read((char*)&bytes,4) || bytes>32*1024*1024)return false;
    rec.image.resize(bytes);
    return !bytes || !!in.read(rec.image.data(),bytes);
}
inline void writeSidecar(const fs::path& file,const Record& rec){
    std::ofstream out(file,std::ios::binary);
    for(auto& field:rec.fields){
        uint32_t n=uint32_t(field.size());
        out.write((char*)&n,4).write((char*)field.data(),n*2);
    }
    uint32_t n=rec.image.size();
    out.write((char*)&n,4);if(n)out.write(rec.image.data(),n);
}
inline bool front(const TagLib::VariantMap& p){return p.value("pictureType").toString()=="Front Cover";}
inline TagLib::FileRef identify(TagLib::FileStream& stream){
    // Some downloaders label an ISO Base Media file as MP3. ID3 would break its header.
    if(TagLib::MP4::File::isSupported(&stream))return TagLib::FileRef(new TagLib::MP4::File(&stream,false));
    return TagLib::FileRef(&stream,false);
}
inline bool read(const fs::path& file,Record& rec,bool image=true)try{
    if(localOnly(file) && !sidecars.empty() && readSidecar(sidecar(file),rec,image))return true;
    TagLib::FileStream stream(file.c_str(),true);
    auto f=identify(stream);
    if(f.isNull() || !f.file()->isValid())return false;
    auto props=f.properties();rec=Record{};
    for(int i=0;i<count;i++)rec.fields[i]=props.value(keys[i]).toString("; ").toWString();
    if(image)for(const auto& p:f.complexProperties("PICTURE")){
        if(rec.image.isEmpty() || front(p))rec.image=p.value("data").toByteVector();
        if(front(p))break;
    }
    return true;
}catch(...){return false;}
inline const char* mime(const Bytes& b){
    if(b.size()>=8 && !memcmp(b.data(),"\x89PNG\r\n\x1a\n",8))return "image/png";
    if(b.size()>=3 && !memcmp(b.data(),"\xff\xd8\xff",3))return "image/jpeg";
    return nullptr;
}
inline bool writeCopy(const fs::path& copy,const Record& before,const Record& after){
    TagLib::FileStream stream(copy.c_str(),false);
    auto f=identify(stream);
    if(f.isNull() || !f.file()->isValid() || f.file()->readOnly())return false;
    auto props=f.properties();bool changed=false;
    for(int i=0;i<count;i++)if(before.fields[i]!=after.fields[i]){
        changed=true;
        if(after.fields[i].empty())props.erase(keys[i]);
        else props.replace(keys[i],TagLib::StringList(TagLib::String(after.fields[i])));
    }
    if(changed)f.setProperties(props);
    if(before.image!=after.image){
        auto pictures=f.complexProperties("PICTURE");
        auto old=std::find_if(pictures.begin(),pictures.end(),front);
        if(old!=pictures.end())pictures.erase(old);
        else if(!pictures.isEmpty())pictures.erase(pictures.begin());
        if(!after.image.isEmpty()){
            auto type=mime(after.image);if(!type)return false;
            TagLib::VariantMap p;
            p["data"]=after.image;p["mimeType"]=type;p["pictureType"]="Front Cover";p["description"]="";
            pictures.prepend(p);
        }
        if(!f.setComplexProperties("PICTURE",pictures))return false;
    }
    return f.save();
}
struct Change {
    fs::path root,file,tmp,backup;
    Stamp original;
    Record before,after;
    bool owns=false;
    ~Change(){if(owns)DeleteFileW(tmp.c_str());}
    bool same()const{
        if(!localTrack(root,file))return false;
        auto now=timestamp(file);
        return now.time==original.time && now.size==original.size;
    }
    Str prepare(const fs::path& backupDir)try{
        if(!same())return L"Файл изменился. Открой редактор заново.";
        GUID id{};wchar_t uid[48]{};
        if(FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id,uid,48))return L"Не удалось создать копию.";
        if(localOnly(file)){
            if(sidecars.empty())return L"Нет папки метаданных.";
            fs::create_directories(sidecars);
            tmp=sidecars/(Str(uid)+L".tmp");owns=true;
            writeSidecar(tmp,after);Record check;
            if(!readSidecar(tmp,check,true) || check.fields!=after.fields || check.image!=after.image)
                return L"Не удалось проверить локальные теги.";
            return {};
        }
        tmp=file.parent_path()/(Str(L".raytbm-")+uid+file.extension().wstring());
        if(!CopyFileW(file.c_str(),tmp.c_str(),TRUE))return L"Не удалось скопировать файл. Проверь доступ и место.";
        owns=true;
        if(!writeCopy(tmp,before,after))return L"Не удалось записать теги. Исходный файл сохранён.";
        Record check;
        if(!read(tmp,check))return L"Не удалось проверить новые теги.";
        for(int i=0;i<count;i++)if(check.fields[i]!=after.fields[i])return L"Формат не сохранил поле "+Str(keys[i],keys[i]+strlen(keys[i]))+L".";
        if((!after.image.isEmpty() && check.image!=after.image) || (after.image.isEmpty() && !before.image.isEmpty() && check.image==before.image))return L"Формат не сохранил обложку.";
        Audio probe;
        if(!probe.open(tmp,true))return L"Windows не открывает копию. Исходник не изменён.";
        Audio::Block block;bool decoded=false;
        for(int i=0;i<16 && !probe.eof;i++)if(probe.decode(block)){decoded=true;break;}
        if(!decoded)return L"Не удалось проверить звук. Исходник не изменён.";
        fs::create_directories(backupDir);
        backup=backupDir/(std::to_wstring(std::hash<Str>{}(file.native()))+L"-"+file.filename().wstring());
        if(!same())return L"Трек изменился во время записи.";
        if(!CopyFileW(file.c_str(),backup.c_str(),FALSE))return L"Не удалось сохранить резервную копию.";
        return {};
    }catch(...){return L"Ошибка записи копии. Исходник не изменён.";}
    bool commit(){
        if(!owns || !same())return false;
        if(localOnly(file)){
            if(!MoveFileExW(tmp.c_str(),sidecar(file).c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return false;
        }else if(!ReplaceFileW(file.c_str(),tmp.c_str(),nullptr,0,nullptr,nullptr))return false;
        owns=false;return true;
    }
};
}
