#pragma once
#include <Arduino.h>
enum Role:uint8_t {RoleNormal,RoleRepeater};
struct Config {struct {bool active=false;bool set()const{return active;}} trial;uint8_t role=RoleNormal;};
extern Config config;
