#pragma once
#ifndef MM_NRF52
#include "Mm1Packet.h"
#include <stdio.h>
namespace groupmap {
enum Kind : uint8_t { Camp,Water,Danger,Meet,Car,Flag,Route,Zone,Removed };
constexpr unsigned Capacity=64, MaxPoints=12, LabelBytes=16;
constexpr uint32_t Day=86400;
struct Point {int32_t lat,lon;}; // degrees * 100000
struct Object {
 uint64_t channel,id;
 uint32_t writer,stamp;
 uint16_t version;
 uint8_t kind,count;
 Point p[MaxPoints];
 char label[LabelBytes+1];
 bool expired(uint32_t now) const {return uint64_t(stamp)+Day+(kind==Removed?600:0)<=now;}
};
bool append(Object& o,Point p);
bool valid(const Object& o);
bool encode(const Object& o,char (&text)[152]);
bool decode(uint64_t channel,const char* text,Object& out);
struct Store {
 Object items[Capacity];
 unsigned size;
 Object* find(uint64_t channel,uint64_t id);
 bool merge(const Object& o,uint32_t now);
 bool clean(uint32_t now);
};
#ifdef ARDUINO
extern Store* data;
void begin();
void tick();
void receive(uint64_t channel,const char* text);
bool publish(Object& o);
unsigned waitSeconds();
bool request(uint64_t channel);
String command(String args);
#endif
}
#endif
