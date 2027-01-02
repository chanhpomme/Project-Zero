// Offline TPL to race materials. Use the same tiled GX decoder as the game.
#include "texdecode.h"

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
  if (argc != 6) return 1;
  std::ifstream in(argv[1], std::ios::binary);
  Bytes data((std::istreambuf_iterator<char>(in)), {});
  auto word = [&](size_t p) { return unsigned(data.at(p)) * 256 + data.at(p+1); };
  unsigned index = std::stoul(argv[2]), p = 4 + 16 * index;
  if (data.size() < p + 16 || index >= word(2)) return 2;
  unsigned off = (word(p+4) << 16) | word(p+6), fmt = word(p+2) & 31;
  int w = word(p+8), h = word(p+10), scale = std::stoi(argv[3]);
  if (!w || !h || w > 1024 || h > 1024 || scale < 1 || scale > 4) return 3;
  auto size = fzgx::render::tex::level_bytes(fmt, w, h);
  Bytes src(w*h*4);
  if (!size || off > data.size() || size > data.size()-off ||
      !fzgx::render::tex::decode(fmt, data.data()+off, w, h, src.data())) return 4;
  const int width = w*scale, height = h*scale;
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
    // Keep the baked edge falloff but let the venue lights shape the faces.
    const bool triangles = index == 53 || index == 55;
    const bool dark = index == 54 || index == 55;
    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        float u = (x+.5f)/width, v = (y+.5f)/height;
        float a = std::min(u,1-u), b = std::min(v,1-v);
        float edge = std::min(a,b);
        if (triangles) edge = std::min(edge,std::abs(u-v)*.7071f);
        float seam = std::abs(edge-.039f);
        float bolt = std::hypot(a-.087f,b-.087f);
        int i = 4*(x+y*width);
        float panel = (dark ? 57.f : 135.f)+.44f*rgb[i];
        if (edge < .039f) panel *= .85f;
        if (seam < .0045f) panel = 30;
        else if (seam < .009f) panel *= 1.15f;
        if (bolt < .015f && edge > .056f) {
          panel = bolt > .012f || bolt < .005f ? 31 : 184;
        }
        rgb[i] = rgb[i+1] = rgb[i+2] = byte(panel + grain(x,y)*5 + grain(x,y/12)*3);
      }
    }
  }
  // Restrict deep relief to dark grooves between body panels. Printed graphics beneath
  // the clear coat get a much shallower normal. Fine abrasion follows the direction of travel.
  auto groove = [&](int x, int y) {
    auto* a = &rgb[4*(std::clamp(x,0,width-1)+width*std::clamp(y,0,height-1))];
    return std::clamp(1.f - std::max({a[0],a[1],a[2]})/74.f, 0.f, 1.f);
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
        float shoulder = (groove(x-2,y)+groove(x+2,y)+groove(x,y-2)+groove(x,y+2))*.25f;
        float bevel = std::clamp(shoulder-pit,0.f,.5f);
        float scratch = std::max(brush-0.46f,0.f)*24.f;
        float dx = 0.42f*(groove(x+1,y)-groove(x-1,y)) + 0.038f*brush + 0.023f*speck + .018f*fleck;
        float dy = 0.42f*(groove(x,y-1)-groove(x,y+1)) + 0.026f*grain(y,x);
        float nz = 1.f/std::sqrt(1+dx*dx+dy*dy);
        normal[i] = byte(127.5f*(1+dx*nz));
        normal[i+1] = byte(127.5f*(1+dy*nz));
        normal[i+2] = byte(127.5f*(1+nz));
        orm[i] = byte(255-62*pit-14*shoulder);
        orm[i+1] = byte(74+80*pit+15*speck+9*brush+35*scratch+8*fleck-24*bevel);
        orm[i+2] = byte(205-87*pit+14*speck+46*bevel);
        normal[i+3] = orm[i+3] = 255;
      }
    }
  }
  std::ofstream out(argv[5], std::ios::binary);
  auto write = [&](const Bytes& bytes) { out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size()); };
  write(rgb);
  if (relief) {
    write(normal);
    write(orm);
  }
  return out ? 0 : 5;
}
