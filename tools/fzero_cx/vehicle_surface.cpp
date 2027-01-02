// Offline TPL to race materials. Use the same tiled GX decoder as the game.
#include "texdecode.h"
#include "vehicle_panels.h"
#include "vehicle_wear.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

using Bytes = std::vector<uint8_t>;

static uint8_t byte(float x) { return uint8_t(std::clamp(x + 0.5f, 0.f, 255.f)); }

static float grain(unsigned x, unsigned y) {
  unsigned n = x * 1597334677u + y * 3812015801u;
  n = (n ^ (n >> 16)) * 2246822519u;
  return float((n ^ (n >> 13)) & 255) / 255.f - 0.5f;
}

// Catmull-Rom reconstruction, bounded by the four nearest texels to avoid halos around lettering.
static float cubic(float a, float b, float c, float d, float t) {
  return b + 0.5f * t * (c - a + t * (2*a - 5*b + 4*c - d + t * (3*(b-c) + d-a)));
}

int main(int argc, char** argv) {
  // The reference TPL, when supplied, is always the base livery.
  const bool weather = argc >= 9 && std::string(argv[argc-3]) == "--wear";
  if (weather) argc -= 3;
  if (argc < 6 || argc > 8) return 1;
  std::ifstream in(argv[1], std::ios::binary);
  Bytes data((std::istreambuf_iterator<char>(in)), {});
  auto word = [&](size_t p) { return unsigned(data.at(p)) * 256 + data.at(p+1); };
  unsigned index = std::stoul(argv[2]), p = 4 + 16 * index;
  if (data.size() < p + 16 || index >= word(2)) return 2;
  unsigned off = (word(p+4) << 16) | word(p+6), fmt = word(p+2) & 31;
  int w = word(p+8), h = word(p+10), scale = std::stoi(argv[3]);
  if (!w || !h || w > 1024 || h > 1024 || scale < 1 || std::max(w,h) > 4096/scale) return 3;
  auto size = fzgx::render::tex::level_bytes(fmt, w, h);
  Bytes src(w*h*4);
  if (!size || off > data.size() || size > data.size()-off ||
      !fzgx::render::tex::decode(fmt, data.data()+off, w, h, src.data())) return 4;
  const int width = w*scale, height = h*scale;
  wear::Paint cuts(width,height,weather ? std::stoul(argv[argc+1]) : 0);
  const bool obsidian = cuts.seed/256 == 30;
  if (weather && std::string(argv[argc+2]) != "-") {
    std::ifstream ref(argv[argc+2],std::ios::binary);
    Bytes original((std::istreambuf_iterator<char>(ref)), {});
    if (original.size()<p+16) return 7;
    auto u16 = [&](unsigned i) { return unsigned(original[i])*256+original[i+1]; };
    unsigned start=(u16(p+4)<<16)|u16(p+6);
    unsigned format=u16(p+2)&31;
    auto len=fzgx::render::tex::level_bytes(format,w,h);
    Bytes base(src.size());
    if (u16(p+8)!=unsigned(w) || u16(p+10)!=unsigned(h) || !len || start>original.size()
        || len>original.size()-start || !fzgx::render::tex::decode(format,original.data()+start,w,h,base.data()))
      return 7;
    auto mask=cuts.trace(base,w,h,obsidian);
    wear::Paint::heal(src,mask,w,h);
  }
  const int relief = std::stoi(argv[4]);  // 1: named paint atlas, 2: Garage panel
  Bytes rgb(width*height*4), normal(rgb.size()), orm(rgb.size());
  auto pixel = [&](int x, int y, int c) {
    return float(src[4*(std::clamp(x,0,w-1)+w*std::clamp(y,0,h-1))+c]);
  };
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      float fx = (x+0.5f)/scale-0.5f, fy = (y+0.5f)/scale-0.5f;
      int u = int(std::floor(fx)), v = int(std::floor(fy));
      for (int c = 0; c < 4; ++c) {
        float a[4];
        for (int j = 0; j < 4; ++j) {
          int t = v+j-1;
          a[j] = cubic(pixel(u-1,t,c), pixel(u,t,c), pixel(u+1,t,c), pixel(u+2,t,c), fx-u);
        }
        auto range = std::minmax({pixel(u,v,c), pixel(u+1,v,c), pixel(u,v+1,c), pixel(u+1,v+1,c)});
        rgb[4*(y*width+x)+c] = byte(std::clamp(cubic(a[0],a[1],a[2],a[3],fy-v), range.first, range.second));
      }
    }
  }
  if (relief == 2) {
    // C52/C54 are quad light maps. C53/C55 span two triangular panels.
    // Keep each light map's own white point. Ease its broad baked shadow
    // under the live contact shading and resolve a narrow rolled edge.
    const bool triangles = index == 53 || index == 55;
    int lo=255, hi=0;
    for (int i=0; i<w*h; ++i) {
      lo=std::min(lo,int(src[i*4]));
      hi=std::max(hi,int(src[i*4]));
    }
    float contrast=std::min(1.f,(hi-lo)/48.f);
    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        float u = (x+.5f)/width, v = (y+.5f)/height;
        float a = std::min(u,1-u), b = std::min(v,1-v);
        float edge = std::min(a,b);
        if (triangles) edge = std::min(edge,std::abs(u-v)*.7071f);
        int i = 4*(x+y*width);
        auto ridge = [&](float center,float width) {
          return std::max(0.f,1.f-std::abs(edge-center)/width);
        };
        float bevel = 1.f + contrast*(.11f*ridge(.041f,.008f) - .59f*ridge(.032f,.006f));
        float texture = grain(x,y)*3 + grain(x,y/12)*1.5f;
        for (int c=0;c<3;++c) {
          float pigment=rgb[i+c]+.46f*(hi-rgb[i+c]);
          rgb[i+c]=byte(pigment*bevel+texture);
        }
      }
    }
  }
  // Recover the narrow printed edges on the high resolution paint chart.
  // Clamp locally to avoid light outlines and keep solid paint quiet.
  if (argc >= 7) {
    Bytes ink = rgb;
    int step = std::max(1,scale/2);
    for (int y=step; y<height-step; ++y) {
      for (int x=step; x<width-step; ++x) {
        int i=4*(y*width+x);
        for (int j=i; j<i+3; ++j) {
          int a=ink[j-4*step], b=ink[j+4*step], c=ink[j-4*step*width], d=ink[j+4*step*width];
          float edge=std::min(1.f,(std::abs(a-b)+std::abs(c-d))/80.f);
          int delta=4*ink[j]-a-b-c-d;
          rgb[j]=byte(ink[j]+std::clamp(delta*(edge*.26f-.055f),-19.f,19.f));
        }
      }
    }
  }
  std::vector<uint8_t> panel;
  if (argc>=7) {
    panel = panel_mask(argv[6],width,height);
    if (panel.empty()) return 6;
    for (int j=0; j<width*height; ++j) {
      auto mark=panel[j];
      if (!mark) continue;
      // Keep new joints clear of printed outlines and sharp changes in paint.
      // Dark enamel already has its own restrained joint treatment.
      if (!obsidian) {
        int x=(j%width)/scale, y=(j/width)/scale;
        float contrast=0;
        for (int c=0;c<3;++c)
          for (int d : {-1,1})
            contrast=std::max({contrast,std::abs(pixel(x+d,y,c)-pixel(x,y,c)),
                               std::abs(pixel(x,y+d,c)-pixel(x,y,c))});
        if (contrast>32) {
          panel[j]=0;
          continue;
        }
      }
      for (int c=0; c<3; ++c) {
        auto& v=rgb[j*4+c];
        auto base=v;
        if (mark==255) v=158+c*7;
        else if (mark==254) v=18;
        else if (mark==207) v=byte(v*1.04f+11);
        else v=byte(v+(18.f-v)*(mark/335.f));
        if (!obsidian) v=byte(base+.32f*(v-base));
      }
    }
  }
  // A seam must be darker than the paint on both sides. Brightness
  // alone would indent almost the entire Black Bull.
  auto value = [&](int x, int y) {
    auto* a = &rgb[4*(std::clamp(x,0,width-1)+width*std::clamp(y,0,height-1))];
    return float(std::max({a[0],a[1],a[2]}));
  };
  std::vector<float> depth;
  if (relief) {
    depth.resize(width*height);
    int step = 2*scale;
    for (int y=0; y<height; ++y) {
      for (int x=0; x<width; ++x) {
        float c=value(x,y);
        float surround=std::max(std::min(value(x-step,y),value(x+step,y)),
                                std::min(value(x,y-step),value(x,y+step)));
        depth[y*width+x]=std::clamp((surround-c-12.f)/71.f,0.f,1.f)*std::clamp((105.f-c)/66.f,0.f,1.f);
      }
    }
  }
  auto groove = [&](int x, int y) {
    return depth[std::clamp(x,0,width-1)+width*std::clamp(y,0,height-1)];
  };
  if (relief) {
    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        int i = 4*(x+y*width);
        float pit = groove(x,y), speck = grain(x,y);
        // Vary the brushed clear coat at two scales. Break up long scratches,
        // keeping chips and cavity darkening local to recessed seams.
        float brush = grain(x,(y+int(13*(grain(x,7)+.5f)))/13);
        float fleck = grain(x/3,y/3);
        int span=std::max(1,scale/2);
        float shoulder = (groove(x-span,y)+groove(x+span,y)+groove(x,y-span)+groove(x,y+span))*.25f;
        float bevel = std::clamp(shoulder-pit,0.f,.5f);
        float scratch = std::max(brush-0.46f,0.f)*24.f;
        float dx = 0.26f*(groove(x+span,y)-groove(x-span,y)) + .009f*brush + .006f*speck + .004f*fleck;
        float dy = 0.26f*(groove(x,y-span)-groove(x,y+span)) + .008f*grain(y,x);
        float wear = !panel.empty() && panel[i/4]==255 ? (obsidian ? 1.f : .16f) : 0.f;
        for (int c=0; c<3; ++c) rgb[i+c]=byte(rgb[i+c]+(166+7*c-rgb[i+c])*wear);
        float nz = 1.f/std::sqrt(1+dx*dx+dy*dy);
        normal[i] = byte(127.5f*(1+dx*nz));
        normal[i+1] = byte(127.5f*(1+dy*nz));
        normal[i+2] = byte(127.5f*(1+nz));
        orm[i] = byte(255-62*pit-14*shoulder);
        orm[i+1] = byte(81+72*pit+6*speck+5*brush+12*scratch+4*fleck-19*bevel+32*wear);
        orm[i+2] = byte(205-87*pit+14*speck+46*bevel+47*wear);
        normal[i+3] = orm[i+3] = 255;
      }
    }
  }
  if (weather) {
    if (!panel.empty()) {
      cuts.seams([&](float u,float v,float& angle) {
        int x=int(u*width), y=int(v*height);
        auto mark=panel[x+y*width];
        if (mark<30 || mark>=254) return false;
        // Follow the local joint, including the angled returns by fasteners.
        int r=std::max(3,std::max(width,height)/256);
        float xx=0, xy=0, yy=0;
        for (int j=std::max(y-r,0); j<=std::min(y+r,height-1); ++j) {
          for (int i=std::max(x-r,0); i<=std::min(x+r,width-1); ++i) {
            if (panel[j*width+i]<30) continue;
            xx+=(i-x)*(i-x); xy+=(i-x)*(j-y); yy+=(j-y)*(j-y);
          }
        }
        angle=.5f*std::atan2(2*xy,xx-yy);
        return true;
      },std::max(width,height)*(obsidian ? .0022f : .0015f),obsidian ? 2400 : 950);
    }
    if (relief==2) {
      cuts.seams([&](float u,float v,float& angle) {
        float a=std::abs(std::min(u,1-u)-.055f), b=std::abs(std::min(v,1-v)-.055f);
        angle=a<b ? 1.570796f : 0.f;
        if ((index==53 || index==55) && std::abs(u-v)<.06f) return false;
        return std::min(a,b)<.006f;
      },width*.004f,110);
    }
    cuts.apply(rgb.data(),relief ? normal.data() : nullptr,orm.data());
  }
  std::ofstream out(argv[5], std::ios::binary);
  std::ofstream master;
  if (argc==8) master.open(argv[7],std::ios::binary);
  auto write = [&](Bytes& bytes) {
    if (argc==8) {
      master.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
      const int limit=(&bytes == &rgb) ? 2048 : 1024;
      for (int w=width,h=height; std::max(w,h)>limit; w/=2,h/=2) {
        for (int y=0; y<h; y+=2)
          for (int x=0; x<w; x+=2)
            for (int c=0; c<4; ++c) {
              auto* p=&bytes[4*(y*w+x)+c];
              bytes[4*((y/2)*(w/2)+x/2)+c]=uint8_t((p[0]+p[4]+p[w*4]+p[w*4+4]+2)/4);
            }
        bytes.resize(bytes.size()/4);
      }
    }
    out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
  };
  write(rgb);
  if (relief) {
    write(normal);
    write(orm);
  }
  return out && (argc!=8 || master) ? 0 : 5;
}
