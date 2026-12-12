#pragma once
#include "Simulation.h"
#include "Sprite.h"
#include "Gfx.h"
namespace platformer {
class Game {
 public:
  Simulation sim;
  void reset(uint32_t now){sim.reset();lastTime=now;lastInput=now;move=0;lastJump=0;painted=false;}
  void input(int direction,uint32_t jumpSequence,uint32_t now){
    move=direction;lastInput=now;
    if(jumpSequence!=lastJump){lastJump=jumpSequence;sim.jump();}
  }
  uint32_t jumpSequence() const { return lastJump; }
  void release(){move=0;}
  void update(uint32_t now){
    uint32_t elapsed=now-lastTime;lastTime=now;
    if(now-lastInput>500)move=0;
    if(elapsed>100)elapsed=100;
    while(elapsed){uint32_t t=elapsed>8?8:elapsed;sim.step(t/1000.f,move);elapsed-=t;}
  }
  void invalidate(){painted=false;}
  void draw(){
    const int camera=int(fmaxf(0,sim.x-84));
    const int px=int(sim.x)-camera,py=int(sim.y);
    const int frame=sim.grounded&&fabsf(sim.vx)>8?int(sim.walk/7)%2:0;
    if(painted&&px==previousX&&py==previousY&&camera==previousCamera&&frame==previousFrame)return;
    // Four rows at a time: 1,920 bytes, no full framebuffer and no black erase flicker.
    static uint16_t band[240*4];
    gfxBlitRegionBegin(0,50,240,170);
    for(int top=50;top<220;top+=4){
      int rows=(220-top<4)?220-top:4;
      for(int r=0;r<rows;++r){
        int sy=top+r;uint16_t* row=band+r*240;
        for(int sx=0;sx<240;++sx){
          int wx=sx+camera;
          int ridge=190-abs(((sx+camera/2)%96)-48)/3;
          uint16_t c=sy>=ridge?0x10e7:0x0843;
          if(sy>=Simulation::ground)c=sy<Simulation::ground+4?0x76a8:((wx/12+(sy-208)/6)%2?0x39c8:0x31a7);
          row[sx]=gfxTint(c);
        }
        // Composite sparse objects onto the row, rather than testing all objects per pixel.
        for(int cell=camera/4/24;cell<=(239+camera/4)/24;++cell){
          int starX=cell*24+((cell*17+7)%21)-camera/4,starY=61+((cell*37+19)%99);
          if(abs(sy-starY)<=1)for(int dx=-1;dx<=1;++dx)
            if((dx==0||sy==starY)&&starX+dx>=0&&starX+dx<240)row[starX+dx]=gfxTint(0x6bb2);
        }
        for(const auto& p:platforms)if(sy>=p.y&&sy<p.y+7){
          int left=p.x-camera,right=left+p.w;
          if(left<0)left=0;
          if(right>240)right=240;
          for(int sx=left;sx<right;++sx)row[sx]=gfxTint(sy<p.y+3?0x76a8:0x31a7);
        }
        int hy=sy-py;
        if(hy>=0&&hy<32)for(int hx=0;hx<24;++hx){
          int sx=px+hx;if(sx<0||sx>=240)continue;
          int sourceX=hx/2;
          if(hy>=24&&frame){if(sourceX<6)--sourceX;else ++sourceX;}
          if(sourceX>=0&&sourceX<12){char v=pgm_read_byte(&hero[hy/2][sourceX]);if(v!='.')row[sx]=gfxTint(colour(v));}
        }
      }
      gfxBlitRow(band,rows*240);
      yield();
    }
    gfxBlitEnd();painted=true;previousX=px;previousY=py;previousCamera=camera;previousFrame=frame;
  }
 private:
  int move=0,previousX=-1,previousY=-1,previousCamera=-1,previousFrame=-1;
  uint32_t lastInput=0,lastTime=0,lastJump=0;
  bool painted=false;
};
}
