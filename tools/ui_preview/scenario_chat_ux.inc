// qsmits port: observable UI behaviour with a full contact list, reply mentions, mute totals and mark-all.
static void chatUxScenario(){
 auto must=[](bool ok,const char* why){if(!ok){printf("FAIL chat UX %s: %s\n",why,uiStatus().c_str());exit(1);}};
 key(0x82);tile("chats");key(13);key(0x84);must(uiStatus().indexOf("\"unread\":0")>=0,"mark all");
 unsigned count=meshRadio.historyCount,slot=count<64?count:63;ChatMessage saved=meshRadio.history[slot];auto policy=meshRadio.channelList[0].policy;
 auto& m=meshRadio.history[slot];m={};m.source=0xAA00000000000001ULL;m.destination=meshmesh::Broadcast;m.id=0x5EED;m.session=777;m.timestamp=uint32_t(time(nullptr));strcpy(m.name,"Demo Reply");strcpy(m.text,"Reply test");meshRadio.historyCount=min(count+1,64u);
 meshRadio.channelList[0].policy.muted=1;tick();must(uiStatus().indexOf("\"unread\":0")>=0,"muted excluded from total");must(notifications::mode(m,notifications::All,0)==notifications::Off&&notifications::mode(m,notifications::All,1)==notifications::Off&&notifications::mode(m,notifications::All,2)==notifications::Off,"muted effects");shot("chats-muted");
 key(13);key(0x84);must(uiStatus().indexOf("@[Demo Reply] ")>=0,"reply mention");shot("chat-reply");for(int i=0;i<20;i++)key(8);key(0x86);key(0x84);must(uiStatus().indexOf("\"unread\":0")>=0,"read-all action");shot("chats-read-all");
 meshRadio.history[slot]=saved;meshRadio.historyCount=count;meshRadio.channelList[0].policy=policy;
 unsigned peers=meshRadio.peerCount;
 for(unsigned i=peers;i<MAX_CONTACTS;i++){auto& p=meshRadio.peers[i];p={};p.id=0xAA00000000000000ULL+i;p.type=1;snprintf(p.name,sizeof p.name,"Demo %u",i);}
 meshRadio.peerCount=MAX_CONTACTS;tile("nodes");key(13);for(unsigned i=0;i<MAX_CONTACTS&&uiStatus().indexOf(meshRadio.idText(meshRadio.peers[MAX_CONTACTS-1].id))<0;i++)key(0xb6);
 must(uiStatus().indexOf(meshRadio.idText(meshRadio.peers[MAX_CONTACTS-1].id))>=0,"last of 100 nodes");shot("nodes-100");
 // The channel invitation picker used a separate 24-pointer buffer before the startup fix.
 key(0x81);
#if defined(MM_BOARD_M9)
 extern uint64_t previewThread(unsigned);
 for(unsigned i=0;i<65&&!channels::isChannel(previewThread(i));i++)key(0xb6);
#endif
 key(0xb7);must(uiStatus().indexOf("\"page\":\"channel\"")>=0,"channel card with 100 contacts");shot("channel-100-contacts");
 key(0x82);meshRadio.peerCount=peers;printf("chat UX checks passed\n");
}
