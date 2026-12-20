#pragma once
// M5Stack CardKB v1.1 (ATmega8A, I2C 0x5F), the SlideKB module of the MeshSlide case: one byte per read, 0 when no
// key waits. Its codes share 13 Enter, 8 Backspace and 0xB4-0xB7 arrows with ours, but Fn+key gives 0x80-0xAF,
// where our virtual keys live (0x82 Home, 0x86 Back, 0xA3 hold): translated here so a Fn key never acts as one.
#include <stdint.h>
namespace cardkb {
constexpr int Fn=0x100;   // Fn+key: Fn|code (0x180-0x1AF), above every byte code; free for layouts (docs/slidekb.md)
constexpr int Tab=0x109;  // Tab: the menu (a hold of the joystick's OK); in the editor the input language (stage 2)
// The key to hand to the interface, 0: nothing (no key, the 0xFF of a floating bus, codes the board does not use).
inline int translate(uint8_t k){
 if(k==0x1b)return 0x86;                 // Esc: back
 if(k==0x08||k==0x7f)return 8;           // Del: erase
 if(k==0x09)return Tab;
 if(k==0x0d||k==0x0a)return 13;          // Enter
 if(k>=0xb4&&k<=0xb7)return k;           // arrows
 if(k>=0x20&&k<0x7f)return k;            // letters, digits, symbols, space
 if(k>=0x80&&k<=0xaf)return Fn|k;
 return 0;
}
inline bool fn(int key){return key>=Fn+0x80&&key<=Fn+0xaf;}
}
