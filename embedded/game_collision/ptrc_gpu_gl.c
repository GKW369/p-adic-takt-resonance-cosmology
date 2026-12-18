// ==============================================================================
// pTRC Framework - Discrete 1-Bit Integer Physics Engine
// Copyright (c) 2026 Kurt Guido Wirminghaus
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Affero General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU Affero General Public License for more details.
//
// You should have received a copy of the GNU Affero General Public License
// along with this program (see the LICENSE file in the root directory).
// If not, see <https://gnu.org>.
// ==============================================================================

#define _POSIX_C_SOURCE 200809L
#include "ptrc_game_collision.h"
#include <dlfcn.h>
#include <stddef.h>
#include <string.h>
typedef unsigned int GLenum; typedef unsigned int GLuint; typedef int GLint; typedef int GLsizei; typedef ptrdiff_t GLsizeiptr; typedef char GLchar; typedef float GLfloat;
typedef struct { void *vis; unsigned long vid; int scr,dep,cls; unsigned long rm,gm,bm; int cms,bpr; } xvis_t;
typedef struct { int bp; unsigned long bgp,bdp,bpx; int bg,wg,bs; unsigned long bpl,bpx2; int su; long em,dnpm; int or; unsigned long cm,cur; } xswa_t;
static void *gl=NULL,*x11=NULL,*ctx=NULL; static unsigned long cwin=0UL; static int mapped=0; static GLuint prog=0,vao=0,vbo=0;
typedef struct { int16_t x,y,z; uint8_t st,pad; } vtx_t;
static vtx_t VBUF[PTRC_WIND_AGENTS*7U+655360U+32U]; static int16_t SRAW[655360U*3U]; static uint32_t scnt=0U;
static const char *VS="#version 330 core\nlayout(location=0) in ivec3 pos;\nlayout(location=1) in uint st;\nuniform ivec4 cam;\nout vec3 col;\nvoid main(){\n int x=pos.x-640,y=pos.y-540,z=pos.z-540;\n if(cam.y!=0){int rx=(x*cam.x-z*cam.y)>>10,rz=(x*cam.y+z*cam.x)>>10;x=rx;z=rz;}\n if(cam.w!=0){int ry=(y*cam.z-z*cam.w)>>10,rz=(y*cam.w+z*cam.z)>>10;y=ry;z=rz;}\n float wz=float(z+540),p=max(100.0,1080.0+wz);\n gl_Position=vec4((float(x+640)*1080.0+wz*960.0)/(p*960.0)-1.0,1.0-(float(y+540)*1080.0+wz*540.0)/(p*540.0),clamp(wz/1200.0,-0.99,0.99),1.0);\n float td=clamp(1.0-wz/1150.0,0.14,1.0),h=((st&0x80u)!=0u)?0.72:1.15; uint m=(st>>5u)&3u;\n if(st==0xFFu)col=vec3(0.22,0.52,0.82)*td;\n else if(st==0xFEu)col=vec3(0.88,0.56,0.12)*td;\n else if(st>=0xF0u&&st<=0xFDu)col=vec3(0.46,0.50,0.57)*td*(0.20+0.80*float(st-0xF0u)/13.0);\n else if(m==0u)col=vec3(1.0,0.04,0.68+0.20*td)*td*h;\n else col=vec3(0.24,0.68,0.98)*td*h;\n}";
static const char *FS="#version 330 core\nin vec3 col;out vec4 frag;\nvoid main(){frag=vec4(col,1.0);}";
void ptrc_gpu_gl_set_visible(void *dpy,int v){static int (*pM)(void*,unsigned long)=NULL,(*pU)(void*,unsigned long)=NULL,(*pF)(void*)=NULL;if(!dpy||!cwin||(!x11&&!(x11=dlopen("libX11.so.6",1))))return;if(!pM)*(void**)(&pM)=dlsym(x11,"XMapWindow");if(!pU)*(void**)(&pU)=dlsym(x11,"XUnmapWindow");if(!pF)*(void**)(&pF)=dlsym(x11,"XFlush");if(v&&!mapped&&pM){pM(dpy,cwin);mapped=1;}if(!v&&mapped&&pU){pU(dpy,cwin);mapped=0;}if(pF)pF(dpy);}
int ptrc_gpu_gl_render(void *dpy,unsigned long pw,ptrc_gc_world_t *w,uint32_t width,uint32_t height,int32_t yu,int32_t yv,int32_t pu,int32_t pv,int32_t ru,int32_t rv){
 static void *(*pGP)(const char*)=NULL,**(*pCFB)(void*,int,const int*,int*)=NULL,*(*pNC)(void*,void*,int,void*,int)=NULL;
 static int (*pMC)(void*,unsigned long,void*)=NULL,(*pMW)(void*,unsigned long)=NULL; static void (*pSW)(void*,unsigned long)=NULL,(*pCL)(GLenum)=NULL,(*pEN)(GLenum)=NULL,(*pVP)(GLint,GLint,GLsizei,GLsizei)=NULL,(*pGB)(GLsizei,GLuint*)=NULL,(*pBB)(GLenum,GLuint)=NULL,(*pBD)(GLenum,GLsizeiptr,const void*,GLenum)=NULL,(*pGV)(GLsizei,GLuint*)=NULL,(*pBV)(GLuint)=NULL,(*pVI)(GLuint,GLint,GLenum,GLsizei,const void*)=NULL,(*pEV)(GLuint)=NULL,(*pSS)(GLuint,GLsizei,const GLchar*const*,const GLint*)=NULL,(*pCS)(GLuint)=NULL,(*pAS)(GLuint,GLuint)=NULL,(*pLP)(GLuint)=NULL,(*pUP)(GLuint)=NULL,(*pU4)(GLint,GLint,GLint,GLint,GLint)=NULL,(*pDA)(GLenum,GLint,GLsizei)=NULL,(*pPS)(GLfloat)=NULL;
 static GLuint (*pCrS)(GLenum)=NULL,(*pCrP)(void)=NULL; static GLint (*pUL)(GLuint,const GLchar*)=NULL;
 static xvis_t *(*pGVF)(void*,void*)=NULL; static unsigned long (*pCC)(void*,unsigned long,void*,int)=NULL,(*pCW)(void*,unsigned long,int,int,unsigned int,unsigned int,unsigned int,int,unsigned int,void*,unsigned long,xswa_t*)=NULL;
 (void)ru;(void)rv; if(!dpy||!pw||!w)return 0; uint32_t sh=(height>44U)?(height-44U):height;
 if(!gl){gl=dlopen("libGL.so.1",1);x11=dlopen("libX11.so.6",1);if(!gl||!x11)return 0;*(void**)(&pGP)=dlsym(gl,"glXGetProcAddressARB");*(void**)(&pMC)=dlsym(gl,"glXMakeCurrent");*(void**)(&pSW)=dlsym(gl,"glXSwapBuffers");*(void**)(&pCFB)=dlsym(gl,"glXChooseFBConfig");*(void**)(&pGVF)=dlsym(gl,"glXGetVisualFromFBConfig");*(void**)(&pNC)=dlsym(gl,"glXCreateNewContext");*(void**)(&pCC)=dlsym(x11,"XCreateColormap");*(void**)(&pCW)=dlsym(x11,"XCreateWindow");*(void**)(&pMW)=dlsym(x11,"XMapWindow");int nfb=0;const int att[]={0x8010,1,0x8011,1,0x8012,1,12,16,5,1,0};void **fbs=pCFB(dpy,0,att,&nfb);xvis_t *vi=(fbs&&nfb>0)?pGVF(dpy,fbs[0]):NULL;if(!vi)return 0;xswa_t swa;memset(&swa,0,sizeof(swa));swa.cm=pCC(dpy,pw,vi->vis,0);swa.bgp=0x010101UL;cwin=pCW(dpy,pw,0,44,width,sh,0U,vi->dep,1U,vi->vis,(1UL<<1)|(1UL<<3)|(1UL<<13),&swa);if(!cwin)return 0;pMW(dpy,cwin);mapped=1;ctx=pNC(dpy,fbs[0],0x8014,NULL,1);if(!ctx||!pMC(dpy,cwin,ctx))return 0;*(void**)(&pCL)=pGP("glClear");*(void**)(&pEN)=pGP("glEnable");*(void**)(&pVP)=pGP("glViewport");*(void**)(&pGB)=pGP("glGenBuffers");*(void**)(&pBB)=pGP("glBindBuffer");*(void**)(&pBD)=pGP("glBufferData");*(void**)(&pGV)=pGP("glGenVertexArrays");*(void**)(&pBV)=pGP("glBindVertexArray");*(void**)(&pVI)=pGP("glVertexAttribIPointer");*(void**)(&pEV)=pGP("glEnableVertexAttribArray");*(void**)(&pCrS)=pGP("glCreateShader");*(void**)(&pSS)=pGP("glShaderSource");*(void**)(&pCS)=pGP("glCompileShader");*(void**)(&pCrP)=pGP("glCreateProgram");*(void**)(&pAS)=pGP("glAttachShader");*(void**)(&pLP)=pGP("glLinkProgram");*(void**)(&pUP)=pGP("glUseProgram");*(void**)(&pUL)=pGP("glGetUniformLocation");*(void**)(&pU4)=pGP("glUniform4i");*(void**)(&pDA)=pGP("glDrawArrays");*(void**)(&pPS)=pGP("glPointSize");GLuint vs=pCrS(0x8B31),fs=pCrS(0x8B30);pSS(vs,1,&VS,NULL);pCS(vs);pSS(fs,1,&FS,NULL);pCS(fs);prog=pCrP();pAS(prog,vs);pAS(prog,fs);pLP(prog);pGV(1,&vao);pBV(vao);pGB(1,&vbo);pBB(0x8892,vbo);pEV(0);pVI(0,3,0x1402,8,(void*)0);pEV(1);pVI(1,1,0x1401,8,(void*)6);pEN(0x0B71);
  for(int32_t dz=-215;dz<=215;dz++)for(int32_t dy=-215;dy<=215;dy++)for(int32_t dx=-215;dx<=215;dx++){if((dx+dy+dz)&1)continue;int32_t q=dx*dx+dy*dy+dz*dz;if(q>=45582&&q<=46225&&scnt<655350U){SRAW[scnt*3U]=(int16_t)dx;SRAW[scnt*3U+1U]=(int16_t)dy;SRAW[scnt*3U+2U]=(int16_t)dz;scnt++;}}
 }
 if(!ctx||!cwin)return 0;
 ptrc_gpu_gl_set_visible(dpy,1); pMC(dpy,cwin,ctx); pVP(0,0,(GLsizei)width,(GLsizei)sh); pCL(0x4100); pUP(prog); pU4(pUL(prog,"cam"),yu,yv,pu,pv);
 static const int16_t BE[24][3]={{1,1,1},{1919,1,1},{1,1079,1},{1919,1079,1},{1,1,1079},{1919,1,1079},{1,1079,1079},{1919,1079,1079},{1,1,1},{1,1079,1},{1919,1,1},{1919,1079,1},{1,1,1079},{1,1079,1079},{1919,1,1079},{1919,1079,1079},{1,1,1},{1,1,1079},{1919,1,1},{1919,1,1079},{1,1079,1},{1,1079,1079},{1919,1079,1},{1919,1079,1079}};
 uint32_t vn=0U; for(uint32_t e=0U;e<24U;e++)VBUF[vn++]=(vtx_t){BE[e][0],BE[e][1],BE[e][2],0xFFU,0U};
 int32_t bx=(-yv*pu)>>10,by=-pv,bz=(-yu*pu)>>10; uint32_t ps=vn; static const int8_t H[6][3]={{1,1,0},{-1,-1,0},{1,0,1},{-1,0,-1},{0,1,1},{0,-1,-1}};
 for(uint32_t a=0U;a<PTRC_WIND_AGENTS;a++)if(w->sim.agents[a].impulse){int16_t cx=w->sim.agents[a].x,cy=w->sim.agents[a].y,cz=w->sim.agents[a].z;int32_t ox=(int32_t)cx-640,oy=(int32_t)cy-540,oz=(int32_t)cz-540,dd=(ox*bx+oy*by+oz*bz)>>10;if(dd<-20){int32_t px=ox-((dd*bx)>>10),py=oy-((dd*by)>>10),pz=oz-((dd*bz)>>10);if(px*px+py*py+pz*pz<42000)continue;}uint8_t sb=(uint8_t)(w->sim.agents[a].state_byte&0x7FU);VBUF[vn++]=(vtx_t){cx,cy,cz,sb,0U};uint32_t km=(dd>240)?6U:((dd>-60)?3U:0U);for(uint32_t k=0U;k<km;k++)VBUF[vn++]=(vtx_t){(int16_t)(cx+H[k][0]),(int16_t)(cy+H[k][1]),(int16_t)(cz+H[k][2]),(uint8_t)(sb|0x80U),0U};}
 uint32_t sp_start=vn; static const uint8_t G[6][7]={{0x1E,0x21,0x20,0x27,0x21,0x21,0x1E},{0x22,0x24,0x28,0x30,0x28,0x24,0x22},{0x22,0x22,0x22,0x2A,0x2A,0x36,0x22},{0x1E,0x21,0x01,0x0E,0x01,0x21,0x1E},{0x1E,0x20,0x20,0x3E,0x21,0x21,0x1E},{0x1E,0x21,0x21,0x1F,0x01,0x01,0x1E}};
 static const int16_t Q[65]={1024,1024,1023,1021,1019,1016,1013,1009,1004,999,993,987,980,972,964,955,946,936,926,915,903,891,878,865,851,837,822,807,792,775,759,742,724,706,688,669,650,630,610,590,569,548,526,505,483,460,438,415,392,369,345,321,297,273,249,224,200,175,150,125,100,75,50,25,0};
 uint32_t fn=(uint32_t)((2048ULL-(w->sim.takt_counter&2047ULL))&2047ULL),a0=fn>>3U,a1=(a0+1U)&255U,q0=a0>>6U,i0=a0&63U,q1=a1>>6U,i1=a1&63U;int32_t fr=(int32_t)(fn&7U),c0=Q[i0],s0=Q[64U-i0],c1=Q[i1],s1=Q[64U-i1];int32_t u0=(q0==0U)?c0:(q0==1U)?-s0:(q0==2U)?-c0:s0,v0=(q0==0U)?s0:(q0==1U)?c0:(q0==2U)?-s0:-c0,u1=(q1==0U)?c1:(q1==1U)?-s1:(q1==2U)?-c1:s1,v1=(q1==0U)?s1:(q1==1U)?c1:(q1==2U)?-s1:-c1;int32_t su=u0+(((u1-u0)*fr)>>3),sv=v0+(((v1-v0)*fr)>>3);
 for(uint32_t s=0U;s<scnt;s++){int32_t dx=SRAW[s*3U],dy=SRAW[s*3U+1U],dz=SRAW[s*3U+2U];int32_t lit=7+((-dx*165-dy*145-dz*205)>>13);lit=(lit<1)?1:((lit>13)?13:lit);uint8_t st=(uint8_t)(0xF0U+(uint8_t)lit);int32_t rx=(dx*su+dz*sv)>>10,rz=(-dx*sv+dz*su)>>10,rx2=rx*rx,tx=((rx*(4622500-31*rx2))/(4622500-64*rx2))+126;if(rz<-75&&dy>=-21&&dy<21&&tx>=0&&tx<252){int32_t ux=tx/6,row=(dy+21)/6,ch=ux/7,col=ux%7;if(ch>=0&&ch<6&&col<6&&(G[ch][row]&(1U<<(5-col))))st=0xFEU;}VBUF[vn++]=(vtx_t){(int16_t)(640+dx),(int16_t)(540+dy),(int16_t)(540+dz),st,0U};}
 pBV(vao);pBB(0x8892,vbo);pBD(0x8892,(GLsizeiptr)(vn*sizeof(vtx_t)),VBUF,0x88E0);pPS(1.0f);pDA(0x0001,0,24);pDA(0x0000,(GLint)ps,(GLsizei)(sp_start-ps));pPS(2.0f);pDA(0x0000,(GLint)sp_start,(GLsizei)(vn-sp_start));pSW(dpy,cwin);return 1;
}
