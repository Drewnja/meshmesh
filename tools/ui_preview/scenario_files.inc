// Runs inside the M9 motion scenario, on the host-only synthetic SD.
tile("files");motionRun("files-open",13,3);at("files");
expect("\"file_share\":false");shot("files");
motionRun("files-space",'s',3);expect("\"files_layer\":7");shot("files-space");
key('r');key(0x86);expect("\"files_layer\":0");
motionRun("files-down",0xb6,3);motionRun("files-actions",'m',3);
expect("\"files_layer\":1");shot("files-menu");
motionRun("files-menu-focus",0xb6,3);key(0xb6);key(13);expect("\"files_layer\":4");shot("files-confirm");
key(0x86);expect("\"files_layer\":1");key(13);expect("\"files_layer\":4");
key(13);expect("\"files_layer\":0"); // default choice cancels
key('n');for(char k:std::string("demo"))key(k);shot("files-new");key(13);
expect("\"files_layer\":0");
key('w');expect("\"files_layer\":5");
if(!portalActive()&&!internet.online()){
 key(13);at("network");key(0x86);at("files");expect("\"files_layer\":5");
 portalToggle();
}
key(13);expect("\"file_share\":true");shot("files-lan");
fakeMillis+=901000;uiTick();expect("\"file_share\":false");
key(0x86);at("files");
// Host directory enumeration order differs across filesystems.
for(int i=0;i<8;i++){
 key(13);
 if(uiStatus().indexOf("\"files_depth\":1")>=0)break;
 key(0x86);key(0xb6);
}
expect("\"files_depth\":1");shot("files-folder");
motionRun("files-parent",0x86,3);expect("\"files_depth\":0");key(0x86);at("home");
// A detour through hardware status must resume the original editor row.
key(0x90);key(13);at("radio");key(0xb6);key(0x83);key(0x83);key('@');at("diagnostics");
key(0x86);at("radio");expect("\"selected\":1");key(0x86);at("settings");

tile("radar");key(13);at("radar");key(0xb7);at("motion");key(0x86);at("radar");key(0x86);at("home");
if(meshRadio.peerCount){
 auto old=meshRadio.peers[0];auto& peer=meshRadio.peers[0];
 peer.position=true;peer.latitude=.001;peer.longitude=.002;peer.heard=true;peer.seen=millis();
 tile("nodes");key(13);at("nodes");key(13);at("node");key('p');at("map");key(0x86);at("node");
 key(0x86);at("nodes");key('p');at("map");key(0x86);at("nodes");key(0x82);peer=old;
}
