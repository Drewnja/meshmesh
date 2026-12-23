// Emoji reactions in the MeshCore One text format (docs/Reactions.md of github.com/Avi0n/MeshCoreOne):
// a reaction is an ordinary message. Channel: "@[<sender name>]<emoji>\n<hash>" (before MC1 1.4.1 also
// "<emoji>@[<sender name>]\n<hash>"), direct message: "<emoji>\n<hash>". The hash names the target:
// SHA-256(UTF-8 text + little-endian uint32 sender timestamp), first 5 bytes, 8 lowercase Crockford Base32
// characters. The text of a channel message is its body after "<name>: ". Room posts and group datagrams
// use another hash (0x01 + bytes) and are not handled here.
// Plain C++ without Arduino: tests/reactions_test.cpp includes this file directly.
#pragma once
#include <cstdint>
#include <cstring>
#include <cstddef>

namespace reactions {
const size_t HashLen=8,MaxEmoji=32,MaxName=32;

namespace detail {
inline uint32_t codepoint(const char* s,size_t n,size_t& i){
 uint8_t c=uint8_t(s[i]);int extra=c<0x80?0:c>=0xf0?3:c>=0xe0?2:c>=0xc0?1:-1;
 if(extra<0||i+extra>=n){i=n;return 0;}
 uint32_t cp=extra?c&(0x3f>>extra):c;
 for(int k=1;k<=extra;k++){uint8_t b=uint8_t(s[i+k]);if((b&0xc0)!=0x80){i=n;return 0;}cp=cp<<6|(b&0x3f);}
 i+=1+extra;return cp;
}
inline bool pictographic(uint32_t c){
 return (c>=0x1F000&&c<=0x1FAFF)||(c>=0x2600&&c<=0x27BF)||(c>=0x2B00&&c<=0x2BFF)||(c>=0x2190&&c<=0x21FF)||
        (c>=0x2300&&c<=0x23FF)||(c>=0x25A0&&c<=0x25FF)||(c>=0x2900&&c<=0x297F)||(c>=0x3030&&c<=0x303D)||
        c==0x00A9||c==0x00AE||c==0x203C||c==0x2049||c==0x2122||c==0x2139||c==0x3297||c==0x3299;
}
// Crockford value of a hash character, -1 if none; the parser of MC1 also reads O as 0 and I/L as 1.
inline int crockford(char c){
 static const char alphabet[]="0123456789abcdefghjkmnpqrstvwxyz";
 if(c>='A'&&c<='Z')c=char(c-'A'+'a');
 if(c=='o')return 0;
 if(c=='i'||c=='l')return 1;
 const char* p=strchr(alphabet,c);return c&&p?int(p-alphabet):-1;
}
}

// One emoji grapheme: a pictograph (or a keycap, or a flag of two regional indicators) with variation
// selectors, skin tones, tags and ZWJ-joined pictographs. "A remainder that merely starts with an emoji is
// ordinary chat": anything after the grapheme rejects it.
inline bool singleEmoji(const char* s,size_t n){
 if(!n||n>MaxEmoji)return false;
 size_t i=0;uint32_t c=detail::codepoint(s,n,i);
 if(c>=0x1F1E6&&c<=0x1F1FF){if(i>=n)return false;uint32_t d=detail::codepoint(s,n,i);return d>=0x1F1E6&&d<=0x1F1FF&&i==n;}
 if((c>='0'&&c<='9')||c=='#'||c=='*'){ // keycap
  if(i<n&&s[i]=='\xEF'){detail::codepoint(s,n,i);} // FE0F
  return i<n&&detail::codepoint(s,n,i)==0x20E3&&i==n;
 }
 if(!detail::pictographic(c))return false;
 while(i<n){
  uint32_t m=detail::codepoint(s,n,i);
  if(m==0xFE0F||m==0xFE0E||(m>=0x1F3FB&&m<=0x1F3FF)||(m>=0xE0020&&m<=0xE007F)||m==0x20E3)continue;
  if(m==0x200D){if(i>=n||!detail::pictographic(detail::codepoint(s,n,i)))return false;continue;}
  return false;
 }
 return true;
}

// The 8-character hash of a message with text and sender timestamp; out holds 9 bytes.
inline void hash(const char* text,size_t n,uint32_t timestamp,char out[HashLen+1]){
 static const char alphabet[]="0123456789abcdefghjkmnpqrstvwxyz";
 SHA256 s;s.update((const uint8_t*)text,n);
 uint8_t le[4]={uint8_t(timestamp),uint8_t(timestamp>>8),uint8_t(timestamp>>16),uint8_t(timestamp>>24)};s.update(le,4);
 uint8_t d[5];s.finalize(d,sizeof d);
 uint64_t bits=0;for(int i=0;i<5;i++)bits=bits<<8|d[i];
 for(int i=0;i<8;i++)out[i]=alphabet[(bits>>(35-5*i))&31];
 out[8]=0;
}
inline void hash(const char* text,uint32_t timestamp,char out[HashLen+1]){hash(text,strlen(text),timestamp,out);}

// The wire text of a reaction (current MC1 order for a channel); false if it does not fit in size.
inline bool build(const char* emoji,const char* targetSender,const char* targetHash,char* out,size_t size){
 size_t e=strlen(emoji),t=targetSender?strlen(targetSender):0;
 if(!singleEmoji(emoji,e)||strlen(targetHash)!=HashLen)return false;
 size_t need=(targetSender?3+t:0)+e+1+HashLen+1;
 if(need>size||(targetSender&&(!t||memchr(targetSender,']',t))))return false;
 out[0]=0;
 if(targetSender){strcat(out,"@[");strcat(out,targetSender);strcat(out,"]");}
 strcat(out,emoji);strcat(out,"\n");strcat(out,targetHash);
 return true;
}

struct Parsed {char emoji[MaxEmoji+1]={},sender[MaxName+1]={},hash[HashLen+1]={};};
// A reaction in the text of a channel message body (channel=true) or of a direct message. The hash comes
// back normalised to lowercase canonical characters.
inline bool parse(const char* text,bool channel,Parsed& p){
 p=Parsed();
 const char* nl=strrchr(text,'\n');if(!nl)return false;
 const char* h=nl+1;if(strlen(h)!=HashLen)return false;
 static const char alphabet[]="0123456789abcdefghjkmnpqrstvwxyz";
 for(size_t i=0;i<HashLen;i++){int v=detail::crockford(h[i]);if(v<0)return false;p.hash[i]=alphabet[v];}
 size_t head=nl-text;
 const char* at=nullptr;for(size_t i=0;i+1<head;i++)if(text[i]=='@'&&text[i+1]=='['){at=text+i;break;}
 const char *e,*s;size_t en,sn;
 if(!channel){
  if(at)return false;
  e=text;en=head;s=nullptr;sn=0;
 }else{
  if(!at)return false;
  if(at==text){ // @[sender]emoji
   const char* close=(const char*)memchr(at+2,']',nl-(at+2));if(!close)return false;
   s=at+2;sn=close-s;e=close+1;en=nl-e;
  }else{        // emoji@[sender]  (before MC1 1.4.1)
   if(nl[-1]!=']')return false;
   e=text;en=at-text;s=at+2;sn=nl-1-s;
  }
  if(!sn||sn>MaxName)return false;
  memcpy(p.sender,s,sn);p.sender[sn]=0;
 }
 if(!singleEmoji(e,en))return false;
 memcpy(p.emoji,e,en);p.emoji[en]=0;
 return true;
}
}
