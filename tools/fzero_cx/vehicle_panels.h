// Bake the bulkhead joints and quarter-turn fasteners into the vehicle's
// original UV charts. Stations are specified in hull space, in cm, so one
// panel continues across charts even when adjacent UV islands are rotated.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <vector>

struct Section {
  float x, y, z, u, v;
};

static std::vector<uint8_t> panel_mask(const char* path, int width, int height) {
  std::ifstream in(path);
  std::vector<uint8_t> mask(width*height);
  float rail, rake, station[4];
  if (!(in >> rail >> rake >> station[0] >> station[1] >> station[2] >> station[3])) return {};
  Section a, b, c;
  auto read = [&](Section& p) {
    if (!(in >> p.x >> p.y >> p.z >> p.u >> p.v)) return false;
    p.u *= width;
    p.v *= height;
    return true;
  };
  while (read(a) && read(b) && read(c)) {
    const float du=b.u-a.u, dv=b.v-a.v, eu=c.u-a.u, ev=c.v-a.v;
    const float det=du*ev-dv*eu;
    if (std::abs(det)<2.f) continue;
    const float inv=1.f/det;
    int x0=std::max(0,int(std::min({a.u,b.u,c.u})));
    int x1=std::min(width-1,int(std::max({a.u,b.u,c.u})));
    int y0=std::max(0,int(std::min({a.v,b.v,c.v})));
    int y1=std::min(height-1,int(std::max({a.v,b.v,c.v})));
    for (int j=y0; j<=y1; ++j) {
      for (int i=x0; i<=x1; ++i) {
        float s=((i+.5f-a.u)*ev-(j+.5f-a.v)*eu)*inv;
        float t=((j+.5f-a.v)*du-(i+.5f-a.u)*dv)*inv;
        if (s<0 || t<0 || s+t>1) continue;
        float x=std::abs(a.x+(b.x-a.x)*s+(c.x-a.x)*t);
        float y=a.y+(b.y-a.y)*s+(c.y-a.y)*t;
        float z=a.z+(b.z-a.z)*s+(c.z-a.z)*t;
        float cross=x-rail;
        float jog=std::clamp(cross,-7.f,7.f);
        float u=z-rake*(cross+jog)+.14f*y;
        float joint=std::min({std::abs(u-station[0]),std::abs(u-station[1]),
                              std::abs(u-station[2]),std::abs(u-station[3])});
        // The small return around the longitudinal service hatch leaves
        // space for the captive screws. Keep it off the tips and glazing.
        float d=joint;
        if (u>station[0] && u<station[3]) {
          float inset=std::clamp(12.f-joint,0.f,6.f);
          d=std::min(d,std::abs(cross+inset+.08f*y));
          if (std::abs(cross)<8.f) d=std::min(d,std::abs(joint-3.5f)+std::abs(cross+2.f)*.67f);
        }
        // Mirror-symmetric surfaces can share a chart. Apply the mark
        // once even when both halves write the same texel.
        auto& m=mask[j*width+i];
        uint8_t value=0;
        if (d<.72f) value=uint8_t(std::clamp((.72f-d)*440.f,0.f,204.f));
        else if (d<1.10f) value=207;
        float bolt=std::hypot(joint-3.8f,std::abs(cross+.08f*y)-13.f);
        if (bolt<1.3f) value=(bolt>1.0f || bolt<.49f) ? 254 : 255;
        m=std::max(m,value);
      }
    }
  }
  return mask;
}
