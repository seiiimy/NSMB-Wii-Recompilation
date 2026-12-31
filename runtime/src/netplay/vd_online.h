#pragma once
#include <string>
#include <cstdint>
#include "netplay/net_socket.h"

namespace VDOnline {
#ifdef _WIN32
bool Open(const std::string& invitation = {});
void Close();
std::string Card(int place);
bool Accept(const std::string& answer);
bool Ready();
bool Online();
bool Active();
bool Prepare(uint64_t id);
bool Resume(uint64_t id,bool host);
bool Send(Netplay::Address to,const void* data,size_t n);
int Receive(Netplay::Address& from,void* data,size_t n,int timeout);
#else
inline bool Active() {return false;}
inline bool Prepare(uint64_t) {return true;}
inline bool Resume(uint64_t,bool) {return false;}
inline void Close() {}
#endif
}
