// The far end of High Street and the walk upriver. These parts join the
// town before it is grouped into geometry blocks. Only the clock hands and
// spray below the falls need fresh poses.
#pragma once
#include "model.h"

namespace bb { namespace {
constexpr double dialY=8.05, dialZ=5.27;
void clockChurch() {
  const Colour stone="ffdaaa", roof="476379", slate="33435b", teal="246068";
  groupObject(churchX,churchZ,8.2,8.7,14,[&] {
    block(churchX,churchZ,7.8,6.6,0,7,stone);
    block(churchX,churchZ+3.2,3.8,2,0,10,stone);
    at(churchX,0,churchZ,0,[&] {
      soft(stone,0,2.76,0,7.8,5.54,6.6);
      soft("cb875c",0,.31,0,8,.62,6.75);
      for(int i=0;i<12;i++) box(stone,0,5.5+i*.21,0,7.8-i*.64,.23,6.58);
      for(int s:{-1,1}){
        box(roof,s*2.12,6.65,0,5.12,.36,7.38,-s*.57);
        soft(cream,s*2.12,6.65,3.69,5.2,.28,.24,-s*.57);
        for(double z:{-2.94,0.,2.94}) soft(cream,s*3.9,2.66,z,.51,5.32,.53);
        // Stained glass lancets with coloured panes and stone tracery.
        auto lancet=[&] {
          soft(cream,0,2.94,0,1.47,3.13,.21);
          tube(cream,0,4.38,0,1.47,.22,1.47,0,PI/2);
          tube(teal,0,4.38,.09,1.12,.11,1.12,0,PI/2);
          box(teal,0,2.89,.095,1.12,2.98,.1);
          for(int j:{-1,1})for(int i=0;i<3;i++)
            box(i==1?"ee805d":j==s?"50aabc":"efa441",.248*j,2.02+.88*i,.16,.407,.78,.06,0,0,0,1.5,5);
          tube(brass,0,4.43,.18,.64,.08,.64,0,PI/2,0,1,5);
          soft(cream,0,1.36,.12,1.63,.22,.38);
        };
        at(s*2.87,0,3.32,0,lancet);
        for(double z:{-1.5,1.5})at(s*3.9,0,z,s*PI/2,lancet);
      }
      // A square clock tower with a copper cap, finial and cross.
      soft(stone,0,4.88,3.02,3.62,9.76,2.43);
      for(int s:{-1,1})soft(cream,1.69*s,4.76,4.18,.32,9.53,.32);
      for(double y:{.36,5.95,9.62})soft(cream,0,y,3.05,3.99,.36,2.84);
      soft(slate,0,9.95,3.06,4.19,.34,3.04);
      part("cone",teal,0,11.55,3.06,4.35,3.08,3.26,0,0,PI/8);
      ball(brass,0,13.14,3.06,.43,.44,.43);
      pole(brass,0,13.64,3.06,.12,1.08,.12);
      box(brass,0,13.8,3.06,.77,.13,.13);
      for(int i=0;i<3;i++){
        double w=2.93-i*.26;
        tube(i==0?slate:i==1?brass:cream,0,dialY,4.27+i*.09,w,.17,w,0,PI/2,0,i==2?.42:0);
      }
      for(int i=0;i<12;i++){
        double a=i*PI/6;
        box(slate,sin(a),dialY+cos(a),4.56,.105,i%3?.16:.3,.055,-a);
      }
      tube(cream,0,2.46,4.25,2.85,.23,2.85,0,PI/2);
      tube(teal,0,2.46,4.4,2.34,.16,2.34,0,PI/2);
      for(int s:{-1,1}) {
        soft(cream,s*1.29,1.35,4.32,.28,2.71,.34);
        box(teal,s*.58,1.4,4.4,1.14,2.58,.19);
        for(double y:{.92,1.95})soft(iron,s*.58,y,4.51,.84,.83,.09);
        ball(brass,s*.17,1.34,4.62,.17,.17,.15);
        floral(s*2.8,0,4.01,12,1.12);
      }
      for(int j=0;j<3;j++)soft("d6ae83",0,.24-.097*j,4.52+j*.4,3+j*.41,.18,.73);
    });
  },"chapel");
  for(int s:{-1,1}) lamp(churchX+s*2.9,6.46);
  for(int j=0;j<8;j++)soft(cream,-32.5-j,.06,7.56,.94,.09,.22);
  tree(-40.7,12,1.11,true);
}

void hillScenery() {
  clockChurch();
  // Replace the road-end portal with a stand of trees.
  tree(26,9,1.26,true);
  tree(26,12,1.1);
  // A continuous slope, with a level landing at each end. Keep the
  // brook lower than the path. Its banks rise all the way to the spring.
  double grade=atan(ascentRise/ascentLength);
  auto strip=[&](double x,double w,double start,double end,double top,const Colour &c,int fx=0,double bend=0){
    double mid=-(start+end)/2;
    double pitch=start>=ascentStart && end<=ascentStart+ascentLength ? grade : 0;
    double h=trailHeight(mid)+top;
    double thick=.2;
    // Shear along the length so the two ends meet adjacent strips.
    auto &slab=box(c,x,h-thick*.5/cos(pitch),mid,w,thick,(end-start)/cos(pitch)+.018,0,pitch,0,0,fx);
    slab.m[8]+=bend;
  };
  auto path=[](double north) {
    double t=clamp((north-26)/30);
    return -5-.94*sin(t*TAU*2)*sin(t*PI);
  };
  strip(1,6,26,50,-.21,"258f9b",1);
  strip(1,6,50,72,-.21,"258f9b",1);
  for(int k=0;k<8;k++) {
    double a=26+6*k;
    for(int s:{-1,1}) {
      strip(1+12*s,18,a,a+6,.001,"95c653");
      strip(1+3.04*s,.23,a,a+6,-.064,"bd915d");
    }

    if(k<6) {
      for(int j=0;j<3;j++) {
        double from=a+j*2, x0=path(from), x1=path(from+2);
        strip((x0+x1)*.5,3.54,from,from+2,.027,"eac08d",0,x0-x1);
        strip((x0+x1)*.5,3.08,from,from+2,.049,"bd915d",0,x0-x1);
      }
    }
  }
  strip(-4.1,2.36,13.36,21,.035,"eac08d",3);
  strip(-4.52,2.98,21,26,.035,"eac08d",3);
  for(int j=0;j<40;j++) {
    double z=-18.7-j;
    double cx=z<-26?path(-z):-4.05;
    double h=trailHeight(z),pitch=z<-26&&z>-50?grade:0;
    for(int s:{-1,1}){
      double x=cx+s*(.67+.25*sin(7.7*j+s));
      bud(j%2?"ebc393":"d7a878",x,h+.05,z,.37,.053,.23,.04,pitch);
      double wide=.56+.49*cos(j*5.24+s);
      if ((j+s)%5) bud(j%3?"958975":"dac5a0",1+s*(2.8+.34*sin(j*7.9)),h-.024,z,wide+.31,wide,.87);
      if ((j+s)%4==0) for(int k=-1;k<=1;k++)
        bud(k?"599e46":"a4cd43",1+s*3.17,h+.17,z+.15*k,.16,.68+.31*sin(j+k),.21,k*.46);
      if (j>8 && j%4==0) {
        double bush=cx+s*2.17;
        for(int k=-1;k<=1;k++)
          bud(k?"72a745":"96bc53",bush+.23*k,h+.09,z+.25*k,.73,.53,.82);
        for(int k=0;k<4;k++)bud(k%2?"ffbf49":"fff9e3",bush+.25*cos(k*4),h+.31,z+.19*k,.18,.18,.18);
      }
    }
  }
  // Mark the turning off the bridge and repeat the crystal at the fork.
  for(double z:{-13.6,-34.}){
    double x=z<-25?-7.4:-5.37,h=trailHeight(z);
    block(x,z,.24,.24,h,1.83,wood);
    pole(wood,x,h+1,z,.21,2.1,.21);
    soft(darkWood,x,h+1.71,z,1.2,.86,.16);
    for(int side:{-1,1})box(cream,x+.15*side,h+1.75,z+.104,.43,.107,.05,-side*.75);
    jewel(x,h+2.32,z,.49,"bd86ff",1.31);
  }
  // Conifers with a lighter growth layer at the top.
  auto pine=[](double x,double z,double scale){
    double base=trailHeight(z);
    groupObject(x,z,2.9*scale,2.9*scale,base+5.7*scale,[&]{
      block(x,z,.64*scale,.64*scale,base,3*scale,wood);
      block(x,z,2.32*scale,2.32*scale,base+scale,3.6*scale,iron,.75,false);
      at(x,base,z,0,[&]{
        pole(wood,0,.85,0,.44,1.9,.44);
        for(int j=0;j<3;j++)
          part("cone",j==0?"23756a":j==1?"32905d":"74b34e",0,2.03+j*1.08,0,3-.53*j,2.65,3-.53*j,0,0,j*.37);
      },0,0,scale);
    });
  };
  for(int i=0;i<12;i++){
    double z=-27-i*3;
    for(int s:{-1,1}){
      double x=1+s*(10.2+1.5*sin(i*4.+s));
      if(s>0 || i<10) pine(x,z,1.08+.23*cos(9*i+s));
      if(i%2)pine(x+s*3,z+1.3,1.4);
      bud(i<6?"73ab56":"657285",1+s*16,trailHeight(z),z,10,11+5*sin(i),9);
    }
    if(i%3==1) {
      double x=-7.3;
      at(x,trailHeight(z),z,0,[&]{floral(0,0,0,10,1.1);});
    }
  }
  for(int j=0;j<4;j++) {
    double z=-22.-j*9,x=j%2?-2.64:-6.95;
    double h=trailHeight(z);
    block(x,z,.36,.36,h,2,wood);
    pole(wood,x,h+.92,z,.21,1.87,.21);
    soft(iron,x,h+1.76,z,.69,.17,.66);
    soft("ffb54f",x,h+2.08,z,.44,.57,.44,0,0,0,2.6,5);
    part("cone",iron,x,h+2.54,z,.78,.45,.78);
    world->lights.push_back({x,h+2,z,2.6});
  }
  // Water spills out through a cleft next to the amethyst arch.
  for(int s:{-1,1})for(int i=0;i<5;i++) {
    double x=1+s*(3.1+i*1.79),h=7+3*sin(i*3.78+s);
    double z=-62.8-.56*i;
    bud(i%2?"564e71":"696282",x,ascentRise+h*.32,z,5.4,h*1.63,5.44);
    block(x,z,2.2,3,ascentRise,h,"564e71",1,false);
  }
  puff("43395d",1,8.5,-64,7.5,8.2,4.53);
  block(1,-64,6,4,ascentRise,7,"43395d",1,false);
  box("258f9b",1,8.7,-61.63,4.46,7.44,.71,0,0,0,0,1);
  for(int i=-3;i<=3;i++)
    soft(i%2?"86dee0":"57c6d3",1+i*.54,8.84,-61.14-.08*cos(i),.54,7.32+.21*sin(i),.36,0,0,0,.25);
}

void hillDetails() {
  if(dist(hero,Point{churchX,churchZ})<40) {
    groupID="chapel";
    for(int i=0;i<2;i++){
      double a=hour*TAU/(i?1:12),len=i?.91:.65;
      box("33435b",churchX+.5*len*sin(a),dialY+.5*len*cos(a),dialZ+.36+.06*i,
          i?.105:.171,len,.066,-a);
    }
    ball(brass,churchX,dialY,dialZ+.45,.24,.24,.15);
    groupID=noGroup;
  }
  if(hero.z<-22){
    for(int i=0;i<16;i++){
      double x=1+1.82*sin(i*2.39),p=mod(t*1.06+i*.71,1.);
      bud("d7fbf5",x,ascentRise+.08+.19*sin(t*5+i),-60.55+.49*cos(i),1.1,.72,.94);
      tiny("d7fbf5",x,ascentRise+7*(1-p),-60.87+p*.45,.13,.68,.12,0,0,0,.53);
    }
  }
}
} }
