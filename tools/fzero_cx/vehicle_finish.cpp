// Bake the two full-size fairings side by side. Coordinates on each drawing
// are in 1/1024 panel widths, with the nose at y=0. Only the smaller race
// mip is packed, keeping the complete fleet resident during a race.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <vector>
#include "vehicle_wear.h"

struct Surface {
  uint8_t r, g, b, rough, metal, ao;
  int16_t relief;
};
constexpr int W = 4096, H = 1024;

static float noise(unsigned x, unsigned y) {
  unsigned n = (x * 0x9e3779b9u) ^ (y * 0x65d200ceu);
  n = (n ^ (n >> 15)) * 0x85ebca6bu;
  return float((n ^ (n >> 13)) & 255) / 255.f - .5f;
}
static uint8_t channel(float v) { return uint8_t(std::clamp(v + .5f, 0.f, 255.f)); }

int main(int argc, char** argv) {
  if (argc != 5) return 1;
  std::ifstream in(argv[1]);
  int layer, count, r, g, b, rough, metal, ao, height;
  std::vector<Surface> paint(W*H);
  // Scan convert closed vector paths in paint order. The bevel and the
  // reflectance of a feature follow the exact path of its pigment.
  while (in >> layer >> r >> g >> b >> rough >> metal >> ao >> height >> count) {
    if (layer < 0 || layer > 1 || count < 3 || count > 128) return 2;
    Surface finish{channel(r),channel(g),channel(b),channel(rough),channel(metal),channel(ao),int16_t(height)};
    float x[128], y[128], hits[128], lo = H, hi = 0;
    for (int i=0; i<count; ++i) {
      if (!(in >> y[i] >> x[i]) || !std::isfinite(x[i]) || !std::isfinite(y[i])) return 3;
      lo = std::min(lo,y[i]);
      hi = std::max(hi,y[i]);
    }
    for (int row=std::max(0,int(lo)); row<std::min(H,int(hi)+1); ++row) {
      int n = 0;
      float v = row + .5f;
      for (int i=0,j=count-1; i<count; j=i++) {
        if ((y[i]>v) != (y[j]>v)) hits[n++] = x[i]+(v-y[i])*(x[j]-x[i])/(y[j]-y[i]);
      }
      std::sort(hits,hits+n);
      auto start = paint.begin() + row*W + layer*2048;
      for (int k=1; k<n; k+=2) {
        auto edge = [&](float p) { return int(std::clamp(p+.5f, 0.f, 2048.f)); };
        std::fill(start+edge(hits[k-1]), start+edge(hits[k]), finish);
      }
    }
  }
  if (!in.eof()) return 4;
  int scale=std::atoi(argv[3]);
  if (scale!=2 && scale!=4) return 5;
  std::vector<uint8_t> data(12*W*H);
  for (int y=0; y<H; ++y) {
    for (int x=0; x<W; ++x) {
      int index=y*W+x;
      auto& p=paint[index];
      int edge=x/2048*2048;
      auto h=[&](int i,int j) {
        return float(paint[std::clamp(y+j,0,H-1)*W+std::clamp(x+i,edge,edge+2047)].relief);
      };
      // A low, broad shoulder at the edge of a stamping. Clear lacquer
      // over the printed areas is smooth even where the ink is black.
      float dx=(h(-2,0)-h(2,0)+.5f*(h(-4,0)-h(4,0)))*.012f;
      float dy=(h(0,-2)-h(0,2)+.5f*(h(0,-4)-h(0,4)))*.012f;
      float grain=noise(x,y), brush=noise(x/34,y);
      float shade=0.f;
      if (p.rough==128) { // resin over a two-over-two twill
        int a=x+y, b=x-y+2048;
        int thread=(((a/14+b/14)&3)<2 ? a : b)%14;
        float weave=(thread-6.5f)*.15f;
        shade=3-9*weave*weave;
        dy+=weave*.052f;
      } else if (p.metal>165) {
        shade=brush*5.f;
        dy+=brush*.017f;
      }
      float nz=1/std::sqrt(1+dx*dx+dy*dy);
      auto color=data.data()+index*4;
      auto normal=color+W*H*4, orm=normal+W*H*4;
      color[0]=channel(p.r+shade); color[1]=channel(p.g+shade); color[2]=channel(p.b+shade);
      normal[0]=channel(127.5f*(1+dx*nz)); normal[1]=channel(127.5f*(1+dy*nz)); normal[2]=channel(127.5f*(1+nz));
      orm[0]=p.ao; orm[1]=channel(p.rough+grain*5+shade); orm[2]=p.metal;
      color[3]=normal[3]=orm[3]=255;
    }
  }
  // Both fairings are laid sideways. Protect the number, name and fasteners.
  wear::Paint cuts(W,H,std::stoul(argv[4])+700);
  for (int side : {0,2048}) {
    for (int edge : {65,959}) {
      for (int n=0; n<18; ++n) {
        float x=210+cuts.roll()*1610;
        float y=edge+cuts.roll()*9-4;
        float angle=(cuts.roll()-.5f)*.18f;
        cuts.impact(side+x,y,angle,4.7f,.89f);
      }
    }
    for (int n=0; n<9; ++n) {
      float y=225+cuts.roll()*570;
      cuts.impact(side+76,y,1.57f,5.6f,.87f);
    }
  }
  cuts.apply(data.data(), data.data()+4*W*H, data.data()+8*W*H);
  std::ofstream out(argv[2],std::ios::binary);
  out.write(reinterpret_cast<const char*>(data.data()), data.size());
  for (int step=1; step<scale; step*=2) {
    int w=W/step;
    for (int y=0; y<3*H/step; y+=2)
      for (int x=0; x<w; x+=2)
        for (int c=0; c<4; ++c) {
          auto p=&data[4*(y*w+x)+c];
          data[4*((y/2)*(w/2)+x/2)+c]=uint8_t((p[0]+p[4]+p[w*4]+p[w*4+4]+2)/4);
        }
  }
  out.write(reinterpret_cast<const char*>(data.data()), data.size()/(scale*scale));
  return out ? 0 : 6;
}
