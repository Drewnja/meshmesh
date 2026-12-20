// M9 legends, centred at (x,y) in a 19 x 15 keycap. The two bubbles
// and the single rectangular bubble are separate physical switches.
bool m9Legend(const char* name,int x,int y,bool paint){
 auto& d=g();
 int code=hintKey(name);
 if(code!=KeyMsg&&code!=KeyAt&&code!=KeyHome&&code!=KeyAdv&&code!=KeyMap&&
    code!=KeyBack&&code!=Enter&&code!=Erase&&code!=KeyMic)return false;
 if(!paint)return true;
 auto stroke=[&](int a,int b,int c,int e){d.drawLine(x+a,y+b,x+c,y+e,ink);};
 switch(code){
 case KeyMsg:
  d.fillRoundRect(x-7,y-5,11,8,3,ink);
  for(int i=-4;i<=0;i+=2)d.drawPixel(x+i,y-2,line);
  d.fillTriangle(x-5,y+2,x-5,y+5,x-2,y+2,ink);
  stroke(5,-2,7,0);stroke(7,0,7,4);stroke(7,4,4,3);stroke(4,3,1,3);break;
 case KeyAt:
  d.drawRoundRect(x-6,y-5,13,9,2,ink);stroke(-3,-2,3,-2);stroke(-3,0,2,0);
  stroke(-3,3,-3,6);stroke(-3,6,0,3);break;
 case KeyHome:
  stroke(-7,0,0,-6);stroke(0,-6,7,0);stroke(-5,-1,-5,5);stroke(5,-1,5,5);
  stroke(-5,5,5,5);d.drawRect(x-1,y+1,3,5,ink);break;
 case KeyBack:
  stroke(-6,-2,3,-2);stroke(-6,-2,-3,-5);stroke(-6,-2,-3,1);
  stroke(3,-2,6,0);stroke(6,0,6,2);stroke(6,2,3,4);stroke(3,4,-4,4);break;
 case KeyAdv:
  d.drawCircle(x,y-2,4,ink);d.fillCircle(x,y-2,1,ink);
  stroke(-3,1,0,5);stroke(3,1,0,5);stroke(-6,5,6,5);break;
 case KeyMap:
  stroke(-7,-4,-7,5);stroke(7,-5,7,4);
  for(int j:{-4,5}){stroke(-7,j,-3,j-1);stroke(7,j-1,3,j);}
  stroke(-3,1,-3,4);stroke(-3,4,3,5);stroke(3,5,3,1);
  d.drawCircle(x,y-3,3,ink);d.drawPixel(x,y-3,ink);stroke(-3,-2,0,3);stroke(3,-2,0,3);break;
 case Enter:
  d.drawRoundRect(x-6,y-6,13,13,4,ink);d.fillRoundRect(x-3,y-3,7,7,2,ink);break;
 case Erase:
  stroke(-6,0,6,0);stroke(-6,0,-3,-3);stroke(-6,0,-3,3);break;
 case KeyMic:
  if(hardware.keyboardAt==0x6d){d.fillTriangle(x-6,y-4,x+6,y-4,x,y+5,ink);break;}
  d.drawRoundRect(x-2,y-6,5,8,2,ink);stroke(-4,-2,-4,1);stroke(4,-2,4,1);
  stroke(-4,1,-2,3);stroke(4,1,2,3);stroke(-2,3,2,3);stroke(0,3,0,5);stroke(-3,5,3,5);break;
 }
 return true;
}
