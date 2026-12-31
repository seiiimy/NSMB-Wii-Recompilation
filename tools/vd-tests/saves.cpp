#include "netplay/vd_save.h"
#include <cassert>
#include <iostream>
int main(int argc,char** argv){
    using namespace VDSave;
    assert(argc==2);
    fs::path root;
    assert(uniqueDir(fs::path(argv[1]),root));
    auto nand=root/"SessionNAND", mine=root/"main.bin", played=nand/"save.bin";
    assert(quarantine(nand)&&fs::create_directory(nand));
    File a{true,{'A','A'}},b{true,{'B','B'}},c{true,{'C','C'}},value;
    auto ok=[] {return true;};
    assert(stage(mine,a)&&stage(played,b));
    assert(!commit(played,mine,a,[]{return false;}));
    assert(read(mine,value)&&value==a);
    int calls=0;
    assert(!commit(played,mine,a,[&]{return ++calls==1;}));
    assert(calls==2&&read(mine,value)&&value==a);
    assert(stage(mine,c)&&!commit(played,mine,a,ok)&&read(mine,value)&&value==c);
    assert(stage(mine,a)&&stage(played,File{true,{'Z'}}));
    assert(!commit(played,mine,a,ok)&&read(mine,value)&&value==a);
    assert(stage(played,b)&&commit(played,mine,a,ok)&&read(mine,value)&&value==b);
    int count=0;
    for(auto& entry:fs::directory_iterator(root/".vd-backups")){
        assert(read(entry.path()/"previous.bin",value)&&value==a);++count;
    }
    assert(count==2);
    assert(stage(played,c));
    std::ofstream(nand/".host")<<"unfinished";
    assert(quarantine(nand)&&!fs::exists(nand)&&read(mine,value)&&value==b);
    auto archived=fs::directory_iterator(root/"Recovery")->path()/"SessionNAND"/"save.bin";
    assert(read(archived,value)&&value==c);
    assert(commit(archived,root/"first.bin",File{},ok));
    assert(read(root/"first.bin",value)&&value==c);
    std::cout<<"OK save isolation, conflict, truncated file, final veto, backup, replacement, crash recovery and new save\n";
}