#pragma once
#include "Simulation.h"
#include "Sprite.h"
#include "Gfx.h"
#include <algorithm>
#include <ArduinoJson.h>
namespace platformer {
class Game {
 public:
  Simulation sim;
  void reset(uint32_t now){sim.reset();lastTime=now;lastInput=now;move=0;lastJump=0;painted=false;paints=0;paintUs=terrainUs=objectsUs=transferUs=yieldUs=0;paintWindowStart=now;paintWindowCount=0;paintFps=0;}
  void input(int direction,uint32_t jumpSequence,uint32_t now){
    move=direction;lastInput=now;
    if(jumpSequence!=lastJump){lastJump=jumpSequence;sim.jump();}
  }
  uint32_t jumpSequence() const { return lastJump; }
  int inputDirection() const { return move; }
  uint32_t inputAge(uint32_t now) const { return now-lastInput; }
  void release(){move=0;}
  void update(uint32_t now){
    uint32_t elapsed=now-lastTime;lastTime=now;
    if(now-lastInput>500)move=0;
    if(elapsed>100)elapsed=100;
    while(elapsed){uint32_t t=elapsed>8?8:elapsed;sim.step(t/1000.f,move);elapsed-=t;}
  }
  void invalidate(){painted=false;}
  float sceneFps() const { return paintFps; }
  void profile(JsonObject out) const {
    out["scenePaints"]=paints;out["sceneFps"]=paintFps;out["paintUs"]=double(paintUs);
    out["terrainUs"]=double(terrainUs);out["objectsUs"]=double(objectsUs);
    out["transferUs"]=double(transferUs);out["yieldUs"]=double(yieldUs);
  }
  void draw(){
    const uint32_t now=millis(),windowMs=now-paintWindowStart;
    if(windowMs>=1000){paintFps=paintWindowCount*1000.f/windowMs;paintWindowCount=0;paintWindowStart=now;}
    const int camera=int(fmaxf(0,sim.x-84));
    const int px=int(sim.x)-camera,py=int(sim.y);
    const int frame=sim.grounded&&fabsf(sim.vx)>8?int(sim.walk/7)%2:0;
    if(painted&&px==previousX&&py==previousY&&camera==previousCamera&&frame==previousFrame)return;
    const uint32_t paintStarted=micros();
    // Four rows at a time: 1,920 bytes, no full framebuffer and no black erase flicker.
    static uint16_t band[240*4];
    uint32_t t=micros();
    // Correct each palette colour once, not once for every pixel.
    const uint16_t sky=gfxTint(0x0843),ridge=gfxTint(0x10e7),grass=gfxTint(0x76a8);
    const uint16_t dirt0=gfxTint(0x31a7),dirt1=gfxTint(0x39c8),star=gfxTint(0x6bb2);
    uint16_t palette[128]={};
    for(char c : {'H','S','E','B','D','K'})palette[int(c)]=gfxTint(colour(c));
    // The ridge depends on x/camera, never on the row. Previously its divisions
    // were repeated 170 times per column, even in the flat sky and ground.
    uint8_t ridgeTop[240];
    for(int sx=0;sx<240;++sx)ridgeTop[sx]=190-abs(((sx+camera/2)%96)-48)/3;
    terrainUs+=micros()-t;
    t=micros();gfxBlitRegionBegin(0,50,240,170);transferUs+=micros()-t;
    for(int top=50;top<220;top+=4){
      int rows=(220-top<4)?220-top:4;
      for(int r=0;r<rows;++r){
        int sy=top+r;uint16_t* row=band+r*240;
        t=micros();
        if(sy<174)std::fill_n(row,240,sky);
        else if(sy<190){for(int sx=0;sx<240;++sx)row[sx]=sy>=ridgeTop[sx]?ridge:sky;}
        else if(sy<Simulation::ground)std::fill_n(row,240,ridge);
        else if(sy<Simulation::ground+4)std::fill_n(row,240,grass);
        else {
          // Fill checkerboard runs; integer division once per row/run, not pixel.
          int sx=0,wx=camera;const int parity=(sy-Simulation::ground)/6;
          while(sx<240){int run=std::min(12-wx%12,240-sx);
            std::fill_n(row+sx,run,((wx/12+parity)&1)?dirt1:dirt0);sx+=run;wx+=run;}
        }
        terrainUs+=micros()-t;t=micros();
        // Composite sparse objects onto the row, rather than testing all objects per pixel.
        for(int cell=camera/4/24;cell<=(239+camera/4)/24;++cell){
          int starX=cell*24+((cell*17+7)%21)-camera/4,starY=61+((cell*37+19)%99);
          if(abs(sy-starY)<=1)for(int dx=-1;dx<=1;++dx)
            if((dx==0||sy==starY)&&starX+dx>=0&&starX+dx<240)row[starX+dx]=star;
        }
        for(const auto& p:platforms)if(sy>=p.y&&sy<p.y+7){
          int left=p.x-camera,right=left+p.w;
          if(left<0)left=0;
          if(right>240)right=240;
          for(int sx=left;sx<right;++sx)row[sx]=(sy<p.y+3?grass:dirt0);
        }
        int hy=sy-py;
        if(hy>=0&&hy<32)for(int hx=0;hx<24;++hx){
          int sx=px+hx;if(sx<0||sx>=240)continue;
          int sourceX=hx/2;
          if(hy>=24&&frame){if(sourceX<6)--sourceX;else ++sourceX;}
          if(sourceX>=0&&sourceX<12){char v=pgm_read_byte(&hero[hy/2][sourceX]);if(v!='.')row[sx]=palette[int(v)];}
        }
        objectsUs+=micros()-t;
      }
      t=micros();gfxBlitRow(band,rows*240);transferUs+=micros()-t;
      t=micros();yield();yieldUs+=micros()-t;
    }
    t=micros();gfxBlitEnd();transferUs+=micros()-t;paintUs+=micros()-paintStarted;++paints;++paintWindowCount;painted=true;previousX=px;previousY=py;previousCamera=camera;previousFrame=frame;
  }
 private:
  int move=0,previousX=-1,previousY=-1,previousCamera=-1,previousFrame=-1;
  uint32_t lastInput=0,lastTime=0,lastJump=0;
  uint32_t paints=0,paintWindowStart=0,paintWindowCount=0;
  float paintFps=0;
  uint64_t paintUs=0,terrainUs=0,objectsUs=0,transferUs=0,yieldUs=0;
  bool painted=false;
};
}
