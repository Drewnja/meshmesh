// Keep modal presentation separate from chat history and read receipts.
void shadeSettings(Page target);
bool shadeMute(const ChatMessage&,unsigned);
bool shadeOpenChat(const ChatMessage&);
#include "UiM9QuickPanel.inc"
#include "UiM9Banner.inc"
#include "UiM9Shade.inc"

namespace alertLink {
#if MM_M9_EXTERNAL_OBJECTS
ChatMessage& anchor=m9Storage<ChatMessage>();
#else
ChatMessage anchor;
#endif
bool pending=false;
uint64_t chat(const ChatMessage& m){return channels::isChannel(m.destination)?m.destination:m.source;}
bool available(uint64_t id){
 if(channels::isChannel(id))return meshRadio.channel(id)!=nullptr;
 if(meshRadio.findContact(id)||nodebook::find(id))return true;
 // A DM remains readable from history even if its contact has been evicted
 // from RAM or the SD catalogue is still loading.
 for(unsigned i=0;i<meshRadio.historyCount;i++){
  const auto& m=meshRadio.history[i];
  if(!m.outgoing&&m.source==id&&belongs(m,id))return true;
 }
 return false;
}
// The badge is based on the live history, including records loaded before
// uiBegin(). Rebuild once, oldest first. Never re-emit radio events, light the
// display or undo a dismissal on the next visit to the shade.
void restoreUnread(){
 threads();
 for(unsigned i=0;i<meshRadio.historyCount;i++){
  const auto& m=meshRadio.history[i];uint64_t id=chat(m);
  if(!id||m.outgoing)continue;
  unsigned j=0;while(j<conversationCount&&conversations[j]!=id)++j;
  if(j==conversationCount||!unreadMessage(m,id,readAt(id),true))continue;
  shade::incoming(m,notifications::mentioned(m.text,config.name,config.notifyWords),true);
 }
}
void prune(){
 // Channel membership can also change through the companion or USB.
 if(banner::shown&&!available(chat(banner::message())))banner::reset();
 for(unsigned i=0;i<shade::total;){
  auto id=chat(shade::items[shade::order[i]].m);
  if(!available(id))shade::forget(id);else ++i;
 }
}
bool locate(bool sd){
 auto& v=archive::view;
 int offset=0;
 for(int i=int(sd?v.size():meshRadio.historyCount)-1;i>=0;--i){
  auto& m=sd?v.at(i):meshRadio.history[i];
  if(!belongs(m,recipient))continue;
  if(archive::same(m,anchor)){
   chatScroll::reset();inbox::window=chatOffset=offset;inbox::browsing=sd||offset>0;
   return true;
  }
  ++offset;
 }
 return false;
}
void finish(){
 pending=false;
 if(locate(true))return;
 if(liveChatRows()||!archive::view.size())archive::view.close();
 chatScroll::reset();inbox::browsing=false;chatOffset=0;
 notice(t("Read error","Ошибка чтения"),warn);
}
}
void closeAlerts(){
 banner::reset();
 if(shade::visible())shade::reset();
}
void shadeSettings(Page target){
 if(page==target){closeAlerts();return;}
 appFolder=-1;change(target);
}
bool shadeMute(const ChatMessage& m,unsigned hours){
 // Match the chat card's 8-hour preset. Temporary rules remember the previous mode.
 return inbox::save(alertLink::chat(m),hours?6:int(inbox::Silent));
}
bool shadeOpenChat(const ChatMessage& m){
 if(!alertLink::available(alertLink::chat(m))){notice(t("Unavailable","Недоступен"),warn);return false;}
 alertLink::anchor=m; // navigation may release the selected card
 if(page==Chat)rememberComposer();
 recipient=alertLink::chat(m);chatReturn=Threads;returns::count=0;appFolder=-1;
 change(Chat);
 if(!alertLink::locate(false)){
  alertLink::pending=archive::ready()&&archive::view.open(recipient,&alertLink::anchor);
  inbox::browsing=alertLink::pending;
  if(!alertLink::pending)notice(t("Read error","Ошибка чтения"),warn);
 }
 return true;
}
