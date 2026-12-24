// Painted capitals. Each pair gives a pen position on a 6 by 8 grid, with
// a space to lift the pen. Round stroke ends survive oblique views. Only
// the paint coverage is filtered, never the game framebuffer or HUD.
static Target lettering;
static const Kept keptLettering{lettering};
static void makeLettering() {
  static const char *paths[]={
    "083068 1656","080050616352046465675808","61100007185867","08004061674808",
    "60000868 0454","600008 0454","611000071858676434","0008 6068 0464",
    "0060 3038 0868","0060 50571807","0008 600568","000868","0800346068",
    "08006860","100107185867615010","08005061635404","100107185867615010 4568",
    "08005061635404 3468","61100103145465675807","0060 3038","000718586760",
    "003860","0008346860","0068 6008","003460 3438","00600868"
  };
  vector<byte4> pixels(256*256);
  for(int i=0;i<26;i++) {
    int x0=0,y0=0;
    bool pen=false;
    for(auto p=paths[i];*p;){
      if(*p==' '){pen=false;++p;continue;}
      int x1=7+3*(p[0]-'0'),y1=16+4*(p[1]-'0');
      p+=2;
      if(pen) {
        float dx=x1-x0,dy=y1-y0;
        for(int y=10;y<54;y++)for(int x=0;x<32;x++) {
          float u=x+.5f-x0,v=y+.5f-y0;
          float t=clamp((u*dx+v*dy)/(dx*dx+dy*dy),0.f,1.f);
          float d=hypotf(u-dx*t,v-dy*t);
          auto &a=pixels[(i/8*64+y)*256+i%8*32+x][0];
          a=max<int>(a,255*clamp(3.55f-d,0.f,1.f));
        }
      }
      pen=true;x0=x1;y0=y1;
    }
  }
  lettering.create(256,256,false,true,false);
  glTexSubImage2D(GL_TEXTURE_2D,0,0,0,256,256,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
  glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
}
