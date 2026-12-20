// Run with bash tests/reactions_host.sh
// MeshCore One reaction format (src/UiM9Reactions.inc). Hash vectors: Python hashlib after docs/Reactions.md of
// Avi0n/MeshCoreOne; "Hello"@1704067200 is the "b45pc4ek" of that document's example.
#include <SHA256.h>
#include "../src/UiM9Reactions.inc"
#include <cassert>
#include <cstdio>
using namespace reactions;
static void expectHash(const char* text,uint32_t ts,const char* want){char h[9];hash(text,ts,h);if(strcmp(h,want)){printf("%s@%u: %s != %s\n",text,ts,h,want);assert(false);}}
int main(){
 expectHash("Hello",1704067200,"b45pc4ek");
 expectHash("Привет, как дела? 👋",1766300000,"ymasxr1w");
 expectHash("",0,"vwzp3604");
 {char x[151];memset(x,'x',150);x[150]=0;expectHash(x,4294967295u,"91eaezeh");}
 char h[9],out[80];hash("Hello",1704067200,h);
 // Building: channel (mention first, as MC1 since 1.4.1) and direct.
 assert(build("👍","AlphaNode",h,out,sizeof out)&&!strcmp(out,"@[AlphaNode]👍\nb45pc4ek"));
 assert(build("❤️",nullptr,h,out,sizeof out)&&!strcmp(out,"❤️\nb45pc4ek"));
 assert(!build("👍👍",nullptr,h,out,sizeof out)&&!build("ok",nullptr,h,out,sizeof out));
 assert(!build("👍","A]B",h,out,sizeof out)&&!build("👍","",h,out,sizeof out));
 assert(!build("👍","AlphaNode",h,out,20)); // does not fit
 Parsed p;
 assert(parse("@[AlphaNode]👍\nb45pc4ek",true,p)&&!strcmp(p.emoji,"👍")&&!strcmp(p.sender,"AlphaNode")&&!strcmp(p.hash,"b45pc4ek"));
 assert(parse("👍@[AlphaNode]\nb45pc4ek",true,p)&&!strcmp(p.emoji,"👍")&&!strcmp(p.sender,"AlphaNode")); // before 1.4.1
 assert(parse("@[Node: 2]🔥\nB45PC4EK",true,p)&&!strcmp(p.sender,"Node: 2")&&!strcmp(p.hash,"b45pc4ek"));
 assert(parse("@[x]😂\nOIL45pc4",true,p)&&!strcmp(p.hash,"01145pc4")); // MC1 substitutions
 assert(parse("👍\nb45pc4ek",false,p)&&!strcmp(p.emoji,"👍")&&!p.sender[0]);
 // Composite graphemes.
 assert(parse("👍🏽\nb45pc4ek",false,p));
 assert(parse("👨‍👩‍👧\nb45pc4ek",false,p));
 assert(parse("🇷🇺\nb45pc4ek",false,p));
 assert(parse("1️⃣\nb45pc4ek",false,p));
 assert(parse("☺️\nb45pc4ek",false,p));
 // Ordinary chat stays chat.
 assert(!parse("👍 thanks\nb45pc4ek",false,p));     // starts with an emoji only
 assert(!parse("ok\nb45pc4ek",false,p));
 assert(!parse("👍\nb45pc4e",false,p));             // 7 characters
 assert(!parse("👍\nb45pc4eu",false,p));            // u is not Crockford
 assert(!parse("👍\nb45pc4ek\n",false,p));
 assert(!parse("@[A]👍\nb45pc4ek",false,p));        // channel form in a direct message
 assert(!parse("👍\nb45pc4ek",true,p));             // direct form in a channel
 assert(!parse("@[]👍\nb45pc4ek",true,p));
 assert(!parse("@[A👍\nb45pc4ek",true,p));
 assert(!parse("@[A]\nb45pc4ek",true,p));
 assert(!parse("👍\n",false,p)&&!parse("",false,p)&&!parse("\xF0\x9F\x91\nb45pc4ek",false,p));
 // Round trip.
 assert(build("🔥","Имя узла",h,out,sizeof out)&&parse(out,true,p)&&!strcmp(p.sender,"Имя узла")&&!strcmp(p.emoji,"🔥"));
 puts("reactions: ok");
}
