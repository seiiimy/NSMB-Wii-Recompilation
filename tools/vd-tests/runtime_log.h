#pragma once
#include <filesystem>
#include <string>
#include <cstdio>
#define RT_LOGF(tag,...) fprintf(stderr,__VA_ARGS__)
namespace RuntimeConfigFile { inline auto ApplicationDataDirectory(){return std::filesystem::current_path();} }
namespace RuntimeNandPath { inline auto DiscoverNandRootPath(){return std::filesystem::current_path();} }
namespace RuntimeProduct { struct Product{std::string saveFile="test.bin";}; inline Product& Active(){static Product p;return p;} }
inline size_t XXH3_64bits(const void*p,size_t n){return std::hash<std::string_view>{}({(const char*)p,n});}
#include <map>
namespace RuntimeNandPath {
inline auto ResolveNandRootPath(){return std::filesystem::current_path();}
inline auto& NandRootOverride(){static std::filesystem::path p;return p;}
}
namespace RuntimeConfigFile {
inline auto PathToUtf8(std::filesystem::path p){return p.string();}
}
