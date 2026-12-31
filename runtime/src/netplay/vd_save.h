#pragma once
#include <chrono>
#include <filesystem>
#include <fstream>
#include <vector>
#include <cstdint>
#include <string>
namespace VDSave {
namespace fs=std::filesystem;
struct File {
    bool exists=false;
    std::vector<char> data;
    bool operator==(const File& other)const{return exists==other.exists && data==other.data;}
};
inline bool read(const fs::path& path, File& out) {
    std::error_code ec;
    auto st=fs::symlink_status(path,ec);
    if(st.type()==fs::file_type::not_found){out={};return true;}
    if(ec || !fs::is_regular_file(st))return false;
    auto n=fs::file_size(path,ec);
    if(ec || n==0 || n>8u*1024*1024)return false;
    std::ifstream f(path,std::ios::binary);
    File temp{true,std::vector<char>(size_t(n))};
    if(!f.read(temp.data.data(),std::streamsize(n)) || f.peek()!=std::char_traits<char>::eof() || f.bad())return false;
    out=std::move(temp);
    return true;
}
inline bool uniqueDir(const fs::path& root,fs::path& dir){
    std::error_code ec;
    fs::create_directories(root,ec);
    if(ec)return false;
    auto stamp=std::chrono::system_clock::now().time_since_epoch().count();
    for(unsigned i=0;i<32;++i){
        dir=root/("session-"+std::to_string(stamp)+"-"+std::to_string(i));
        if(fs::create_directory(dir,ec))return true;
        if(ec)return false;
    }
    return false;
}
// A crash is not a successful end-of-session vote. Never interpret a destination
// path from a marker, including one left by an older version.
inline bool quarantine(const fs::path& nand){
    std::error_code ec;
    if(!fs::exists(nand/".host",ec))return !ec;
    fs::path recovery;
    if(!uniqueDir(nand.parent_path()/"Recovery",recovery))return false;
    fs::rename(nand,recovery/"SessionNAND",ec);
    return !ec;
}
inline bool stage(const fs::path& path,const File& value){
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    out.write(value.data.data(),std::streamsize(value.data.size()));
    out.close();
    File check;
    return out && read(path,check) && check==value;
}
template<class Check> bool commit(const fs::path& played,const fs::path& mine,const File& baseline,Check ready){
    File next,local;
    if(!ready() || !read(played,next) || !next.exists || !read(mine,local) || !(local==baseline))return false;
    if(next==local)return true;
    if(local.exists && next.data.size()!=local.data.size())return false;
    fs::path dir;
    if(!uniqueDir(mine.parent_path()/".vd-backups",dir))return false;
    if(local.exists && !stage(dir/"previous.bin",local))return false;
    if(!stage(dir/"pending.bin",next))return false;
    File verify;
    if(!read(mine,verify)||!(verify==local)||!read(played,verify)||!(verify==next)||!ready())return false;
    // Same filesystem. Failure leaves the old destination and the staged file.
    std::error_code ec;
    fs::rename(dir/"pending.bin",mine,ec);
    return !ec;
}
}
