// "--live LANG [DIR]": the T5 interface as a server for tools/ui_preview/live.py (an interactive browser simulator).
// A command a line on stdin, its answer one JSON line on stdout. The same code as the scenarios: touch goes through
// uiTouch (t5screen::hit on the displayed frame, rotation, the strip and the keyboard), the hardware keys through uiKey.
//   tap X Y | hold X Y        a touch at the panel point (960x540); hold = a long press
//   swipe u|d|l|r             a swipe gesture (the direction the picture moves, as GT911 gestures arrive)
//   key NAME                  BOOT BOOTHOLD SIDE SIDEHOLD BACK HOME MSG MAP ADV AT OK DEL UP DOWN LEFT RIGHT SET LOCK
//   text UTF8                 as typed on the keyboard (uiInsertText)
//   lang CODE | rotate 0|1    interface language, the 180-degree rotation
//   tick MS                   fake time passes (steps of 250 ms: the UI timers and redraws run)
//   frame                     writes DIR/frame.pgm (the composed gray frame) and DIR/panel.pgm (what the panel shows:
//                             PaperFrame 1 bit dither or 16 levels), the answer carries seq, depth, changed, refreshes
//   status | quit
#if defined(MM_BOARD_T5)
static void liveReply(DynamicJsonDocument& d,bool ok,const char* err=nullptr){
 d["ok"]=ok;if(err)d["error"]=err;
 DynamicJsonDocument s(4096);if(deserializeJson(s,uiStatus())==DeserializationError::Ok){const char* p=s["page"];if(p)d["page"]=p;d["ui"]=s.as<JsonVariant>();}
 d["seq"]=t5screen::sequence();d["rotated"]=t5screen::rotated();d["lang"]=langCodes[config.lang<LangCount?config.lang:0];d["ms"]=fakeMillis;
 String out;serializeJson(d,out);printf("%s\n",out.c_str());fflush(stdout);
}
static void liveWrite(const std::string& path,const uint8_t* px,int w,int h){
 std::string tmp=path+".tmp";FILE* f=fopen(tmp.c_str(),"wb");if(!f)return;fprintf(f,"P5 %d %d 255\n",w,h);fwrite(px,1,size_t(w)*h,f);fclose(f);rename(tmp.c_str(),path.c_str());}
static int liveKey(const std::string& n){
 static const struct{const char* name;int key;} k[]={{"OK",13},{"ENTER",13},{"DEL",8},{"BACK",0x86},{"HOME",0x82},{"MSG",0x81},{"MAP",0x85},{"ADV",0x84},{"AT",0x83},{"SET",0x90},{"CTRL",0x90},
  {"LOCK",0x88},{"MIC",0x88},{"SIDE",0x88},{"SIDEHOLD",0xa3},{"HOLD",0xa3},{"BOOT",0x86},{"BOOTHOLD",0x82},{"LEFT",0xb4},{"UP",0xb5},{"DOWN",0xb6},{"RIGHT",0xb7}};
 for(auto& e:k)if(n==e.name)return e.key;return -1;}
static void liveStep(uint32_t ms){fakeMillis+=ms;radar.tick();uiTick();}
static int liveMain(const char* dir){
 auto& frames=*new std::vector<uint8_t>(paperframe::Width*paperframe::Height);static std::vector<uint8_t> last;uint32_t refreshes=0;
 config.autoLock=config.dimAfter=0;uiKey(0x82);liveStep(1000);
 std::string line;
 while(std::getline(std::cin,line)){
  while(!line.empty()&&(line.back()=='\r'||line.back()=='\n'))line.pop_back();
  size_t sp=line.find(' ');std::string cmd=line.substr(0,sp),arg=sp==std::string::npos?"":line.substr(sp+1);
  DynamicJsonDocument d(8192);
  if(cmd=="quit")break;
  else if(cmd=="tap"||cmd=="hold"){int x=0,y=0;if(sscanf(arg.c_str(),"%d %d",&x,&y)!=2||x<0||y<0||x>=t5screen::Width||y>=t5screen::Height){liveReply(d,false,"usage: tap X Y (960x540)");continue;}
   uiTouch(cmd=="tap"?'t':'h',x,y);liveStep(1000);liveReply(d,true);}
  else if(cmd=="swipe"){char c=arg.empty()?0:arg[0];if(!strchr("udlr",c)||!c){liveReply(d,false,"usage: swipe u|d|l|r");continue;}uiTouch(c,t5screen::Width/2,t5screen::Height/2);liveStep(1000);liveReply(d,true);}
  else if(cmd=="key"){std::string n;for(char c:arg)n+=char(toupper(c));int k=liveKey(n);if(k<0&&n.size()==1)k=n[0];if(k<0){liveReply(d,false,"unknown key");continue;}uiKey(k);liveStep(1000);liveReply(d,true);}
  else if(cmd=="text"){bool ok=uiInsertText(String(arg.c_str()));liveStep(1000);liveReply(d,ok,ok?nullptr:"text refused");}
  else if(cmd=="lang"){int l=langFromCode(String(arg.c_str()));if(l<0){liveReply(d,false,"unknown language");continue;}config.lang=Lang(l);uiKey(0);liveStep(1000);liveReply(d,true);}
  else if(cmd=="rotate"){config.rotate180=arg=="1";liveStep(1000);liveReply(d,true);}
  else if(cmd=="tick"){long ms=strtol(arg.c_str(),nullptr,10);if(ms<0||ms>600000)ms=0;while(ms>0){uint32_t s=ms>250?250:uint32_t(ms);liveStep(s);ms-=s;}liveReply(d,true);}
  else if(cmd=="status"){liveReply(d,true);}
  else if(cmd=="frame"){const uint8_t* px=t5screen::frame();if(!px){liveReply(d,false,"no frame yet");continue;}
   bool gray=t5screen::view.grayFrame||paperframe::needsGray(px,t5screen::Width,t5screen::Height);
   paperframe::preview(px,t5screen::Width,t5screen::Height,gray?paperframe::Depth::Gray4:paperframe::Depth::Mono,frames.data());
   bool changed=last.size()!=frames.size()||memcmp(last.data(),frames.data(),frames.size())!=0;if(changed){refreshes++;last=frames;}
   std::string base=dir;liveWrite(base+"/frame.pgm",px,t5screen::Width,t5screen::Height);liveWrite(base+"/panel.pgm",frames.data(),t5screen::Width,t5screen::Height);
   d["changed"]=changed;d["refreshes"]=refreshes;d["depth"]=gray?"gray16":"mono";d["w"]=t5screen::Width;d["h"]=t5screen::Height;liveReply(d,true);}
  else liveReply(d,false,"unknown command");
 }
 return 0;}
#else
static int liveMain(const char*){fprintf(stderr,"--live: only the t5 build\n");return 1;}
#endif
