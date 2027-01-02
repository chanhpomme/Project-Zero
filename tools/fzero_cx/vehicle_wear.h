// Surface wear is drawn once in texture space. Distances are in the original
// paint chart, including when a different mip is baked for a palette swap.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace wear {
using Bytes = std::vector<uint8_t>;

inline uint8_t channel(float v) { return uint8_t(std::clamp(v + .5f, 0.f, 255.f)); }

struct Paint {
  int width, height;
  unsigned seed;
  Bytes cut;

  Paint(int w, int h, unsigned key) : width(w), height(h), seed(key), cut(w*h) {}

  float roll() {
    seed = seed * 1664525u + 1013904223u;
    return float(seed >> 8) * (1.f / 16777216.f);
  }

  // A tapered gouge with a broken edge. Evaluate the same outline at every
  // resolution. Sampling the random stream per pixel would misalign liveries.
  void stroke(float x, float y, float angle, float length, float radius, float pressure) {
    float u = std::cos(angle), v = std::sin(angle);
    float rx = std::abs(u)*length + radius*2 + 1, ry = std::abs(v)*length + radius*2 + 1;
    float phase = roll()*6.28f, taper = roll()*.85f-.425f;
    float tooth = roll()*.35f+.33f;
    for (int j=std::max(0,int(y-ry)); j<=std::min(height-1,int(y+ry)); ++j) {
      for (int i=std::max(0,int(x-rx)); i<=std::min(width-1,int(x+rx)); ++i) {
        float a = i+.5f-x, b = j+.5f-y, t = (a*u+b*v)/length;
        if (std::abs(t) >= 1) continue;
        float offset = .17f*std::sin(5*t+phase)+.055f*std::sin(29*t);
        float d = std::abs(b*u-a*v-radius*offset);
        float edge = 1.f + tooth*(.59f*std::sin(t*16+phase)+.35f*std::sin(t*49-phase)
                                +.25f*std::sin(t*109+phase));
        float r = radius*(1-t*t)*(1+t*taper)*edge;
        float ink = std::clamp(r+.5f-d,0.f,1.f)*std::min(1.f,2*r);
        auto& dst = cut[j*width+i];
        dst = std::max(dst,channel(255.f*ink*pressure));
      }
    }
  }

  // A little bare alloy, several flakes at the lip, then hairline trails
  // cut through the lacquer by the same impact.
  void impact(float x, float y, float a, float size, float strength) {
    float u=std::cos(a), v=std::sin(a);
    float radius = (.12f+.45f*roll())*size;
    float length = (.9f+3.1f*roll())*size;
    stroke(x,y,a,length,radius,strength);
    int count = 3+int(roll()*6);
    for (int i=0; i<count; ++i) {
      float t = (roll()-.5f)*length*3.1f, w = (roll()-.5f)*size*2.7f;
      float r = (.045f+.21f*roll())*size;
      float da = (roll()-.5f)*1.25f;
      float len = r*(1.2f+roll()*3.4f);
      stroke(x+u*t-v*w,y+v*t+u*w,a+da,len,r,strength);
    }
    if (roll()>.61f) return;
    float side = roll()<.5f ? -1.f : 1.f;
    float dir = a+side*(.04f+.28f*roll());
    float extent = (3.f+roll()*9.f)*size;
    int trails = 1+int(roll()*3);
    for (int i=0; i<trails; ++i) {
      float t = (.15f+roll()*.5f)*extent;
      float shift = size*side*(.35f+i*.32f);
      float r = size*(.047f+.062f*roll());
      float len = extent*(.43f+roll()*.55f);
      float da = (roll()-.5f)*.04f;
      stroke(x+std::cos(dir)*t-v*shift,y+std::sin(dir)*t+u*shift,dir+da,len,r,strength*.76f);
    }
  }

  // Find thin neutral silver paint loss against the original pigment. Exclude
  // white decals and filled areas. Reference the default paint for all variants.
  // Return a repair mask with a small collar for BC1 colour bleed.
  Bytes trace(const Bytes& src, int w, int h, bool obsidian) {
    Bytes core(w*h), repair(w*h);
    auto low = [&](int p) { return std::min({src[4*p],src[4*p+1],src[4*p+2]}); };
    for (int y=0; y<h; ++y) {
      for (int x=0; x<w; ++x) {
        int p=y*w+x;
        int l=low(p), hi=std::max({src[4*p],src[4*p+1],src[4*p+2]});
        if (l<(obsidian?58:86) || hi>233 || hi-l>(obsidian?19:43) || !src[4*p+3]) continue;
        int contrast = 0;
        for (auto [dx,dy] : {std::pair{3,0},{0,3},{2,2},{2,-2}}) {
          auto at = [&](int s) {
            return low(std::clamp(y+s*dy,0,h-1)*w+std::clamp(x+s*dx,0,w-1));
          };
          contrast = std::max(contrast,l-std::max(at(1),at(-1)));
        }
        if (contrast>32 || (obsidian && l>84)) core[p]=1;
      }
    }
    const float scale = float(width)/w;
    for (int y=0; y<h; ++y) {
      for (int x=0; x<w; ++x) {
        if (!core[y*w+x]) continue;
        // Fit a tangent to the worn ridge with the local covariance. The old
        // texels locate a vulnerable edge but never determine the chip shape.
        float xx=0, xy=0, yy=0, sx=0, sy=0;
        int n=0;
        for (int j=std::max(0,y-5); j<=std::min(h-1,y+5); ++j) {
          for (int i=std::max(0,x-5); i<=std::min(w-1,x+5); ++i) {
            if (!core[j*w+i]) continue;
            float dx=i-x, dy=j-y;
            sx+=dx; sy+=dy; xx+=dx*dx; yy+=dy*dy; xy+=dx*dy;
            ++n;
          }
        }
        if (n<3 && !obsidian) continue;
        for (int j=std::max(y-1,0); j<=std::min(y+1,h-1); ++j)
          for (int i=std::max(x-1,0); i<=std::min(x+1,w-1); ++i)
            repair[j*w+i]=1;
        if (roll()*std::max(12,n)>2.12f) continue;
        float a=.5f*std::atan2(2*(xy-sx*sy/n),xx-yy-(sx*sx-sy*sy)/n);
        if (roll()<.5f) a+=3.141593f;
        a+=(roll()-.5f)*.23f;
        float depth = .68f+.32f*roll();
        impact((x+.5f)*scale,(y+.5f)*scale,a,scale,depth);
      }
    }
    return repair;
  }

  // Reconstruct pigment along the nearest unworn part of each UV island.
  // Keep the original alpha, including any cutouts.
  static void heal(Bytes& src, const Bytes& mask, int w, int h) {
    for (int y=0; y<h; ++y) {
      for (int x=0; x<w; ++x) {
        int p=y*w+x;
        if (!mask[p]) continue;
        float rgb[3]={}, weight=0;
        for (int j=std::max(y-6,0); j<=std::min(y+6,h-1); ++j) {
          for (int i=std::max(x-6,0); i<=std::min(x+6,w-1); ++i) {
            int q=j*w+i;
            if (mask[q] || !src[4*q+3]) continue;
            float d=(x-i)*(x-i)+(y-j)*(y-j);
            float k=1.f/(d*d);
            // White gutter texels around the outer island aren't pigment.
            if (std::min({src[4*q],src[4*q+1],src[4*q+2]})>244) k*=.015f;
            for (int c=0; c<3; ++c) rgb[c]+=k*src[4*q+c];
            weight+=k;
          }
        }
        if (weight>0) for (int c=0; c<3; ++c) src[4*p+c]=channel(rgb[c]/weight);
      }
    }
  }

  // Distribute small chips down accessible seams on clean panels, using a
  // fixed sampling grid so each colour variant shares the same chip locations.
  template<class Edge>
  void seams(Edge edge, float size, int attempts) {
    for (int n=0; n<attempts; ++n) {
      float x=roll()*width, y=roll()*height;
      float angle;
      if (edge(x/width,y/height,angle)) {
        float strength=.44f+.49f*roll();
        impact(x,y,angle,size,strength);
      }
    }
  }

  // A dark edge of exposed primer surrounds the bright metal. Differentiate
  // the depth profile for the normal and roughen the fractured rim.
  void apply(uint8_t* color, uint8_t* normal, uint8_t* orm) const {
    int step=std::max(1,std::max(width,height)/1536);
    for (int y=0; y<height; ++y) {
      for (int x=0; x<width; ++x) {
        int p=y*width+x;
        auto at=[&](int i,int j) {
          return cut[std::clamp(j,0,height-1)*width+std::clamp(i,0,width-1)]/255.f;
        };
        float a=cut[p]/255.f;
        float left=at(x-step,y), right=at(x+step,y), top=at(x,y-step), bottom=at(x,y+step);
        float lip=std::max({left,right,top,bottom})-a;
        if (lip<=0 && a==0) continue;
        float rim=std::max(lip,0.f), metal=a*(.7f+.3f*a);
        for (int c=0; c<3; ++c) {
          auto& v=color[4*p+c];
          v=channel(v*(1-.56f*rim)*(1-metal)+(176+8*c)*metal);
        }
        if (!normal) continue;
        auto* n=normal+4*p;
        float dx=(n[0]-127.5f)/127.5f+.54f*(right-left);
        float dy=(n[1]-127.5f)/127.5f+.54f*(top-bottom);
        float z=1/std::sqrt(1+dx*dx+dy*dy);
        n[0]=channel(127.5f*(1+dx*z)); n[1]=channel(127.5f*(1+dy*z)); n[2]=channel(127.5f*(1+z));
        auto* m=orm+4*p;
        m[0]=channel(m[0]*(1-.31f*rim-.09f*a));
        m[1]=channel(m[1]*(1-metal)+metal*63+rim*69);
        m[2]=channel(m[2]*(1-metal)+metal*246);
      }
    }
  }
};
}  // namespace wear
