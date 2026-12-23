#pragma once
// The full reader and its fragmentation are exercised by history_host.
namespace archive {
struct ArchiveReply {
 bool begin(const String& args){return args=="chats";}
 const uint8_t* peek(size_t& size){size=3;return (const uint8_t*)"[]\n";}
 void advance(size_t){}
 bool finished()const{return true;}
 bool okay()const{return true;}
};
}
