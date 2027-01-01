// Lay out the driver's paint, number and boost display UV islands from the
// 1500 x 1049 cockpit colour studies. Only the local GLB authoring step needs libpng.
#include <png.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {
struct RGB {
  unsigned char r, g, b;
};
static_assert(sizeof(RGB) == 3);
using Image = std::vector<RGB>;

bool read_study(const char* path, Image& dest) {
  png_image image{};
  image.version = PNG_IMAGE_VERSION;
  bool ok = png_image_begin_read_from_file(&image, path) && image.width == 1500 && image.height == 1049;
  if (ok) {
    image.format = PNG_FORMAT_RGB;
    dest.resize(image.width * image.height);
    ok = png_image_finish_read(&image, nullptr, dest.data(), 0, nullptr);
  }
  if (!ok) std::fprintf(stderr, "%s: expected a 1500 x 1049 PNG. %s\n", path, image.message);
  png_image_free(&image);
  return ok;
}

// These are diffuse colours only. Reflections, shadows, light pipes and
// surface relief are evaluated on the mesh, never copied from the studies.
constexpr RGB cobalt{22, 72, 196}, ivory{233, 239, 247}, gold{255, 170, 29};

RGB mix(RGB a, RGB b, float t) {
  t = std::clamp(t,0.0f,1.0f);
  auto channel = [=](int x,int y) { return static_cast<unsigned char>(std::lround(x+(y-x)*t)); };
  return {channel(a.r,b.r),channel(a.g,b.g),channel(a.b,b.b)};
}

RGB fascia(float u, float y) {
  float x = std::min(u,1500-u);
  // A tapered double gold stripe above each instrument socket.
  float top = 803 - .18f*x - .000017f*x*x + .37f*std::max(0.f, 52-x);
  float thickness = std::clamp((565-x)*.052f,0.f,26.f);
  float d = y-top;
  float line = std::clamp(1.7f-std::abs(d),0.f,1.f);
  float band = std::clamp(std::min(d-3.f,3.8f+thickness-d),0.f,1.f);
  return mix(cobalt,gold,std::max(band,line)*std::clamp((565-x)*.08f,0.f,1.f));
}

RGB yoke(const Image& src,int u,int y) {
  int x = std::min(u,1499-u);
  RGB pixel = src[y*1500+u];
  if (x >= 705 && y >= 882 && y <= 923) {
    return mix(cobalt,ivory,(pixel.r-58.f)/140.f);  // printed 07 mask
  }
  if (x < 435 && y >= 800 && y < 945) {
    float d = y - 824 - (x-393)*1.12f;
    if (d>=0 && d<76) return (int(d/19)&1) ? ivory : RGB{229,25,48};
  }
  if (x >= 562 && y >= 798 && y <= 874) {
    // Retain only the luminous graphics under the instrument glass, with
    // enough margin for their soft emission. No photographed hardware.
    float edge = std::min(float(x-582)+.39f*(y-809),float(y-799));
    float glow = std::clamp(edge*.17f,0.f,1.f);
    float lettering = std::clamp(std::min(float(x-621),float(870-y))*.2f,0.f,1.f);
    return mix({6,10,19},pixel,y<831 ? glow : lettering);
  }
  return cobalt;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc != 4) {
    std::fprintf(stderr, "Usage: %s ready.png locked.png atlas.png\n", argv[0]);
    return 2;
  }
  Image ready, locked;
  if (!read_study(argv[1],ready) || !read_study(argv[2],locked)) return 1;
  Image atlas(2048*1024,{255,255,255});
  for (int y=0;y<425;++y)
    for (int x=0;x<1510;++x) atlas[y*2048+x]=fascia(std::min(x,1499)+.5f,y+640.5f);

  for (int y=0;y<336;++y)
    for (int x=0;x<800;++x) {
      atlas[(y+440)*2048+x]=yoke(ready,x+350,y+704);
      atlas[(y+440)*2048+832+x]=yoke(locked,x+350,y+704);
    }
  png_image image{};
  image.version = PNG_IMAGE_VERSION;
  image.width = 2048;
  image.height = 1024;
  image.format = PNG_FORMAT_RGB;
  if (!png_image_write_to_file(&image, argv[3], 0, atlas.data(), 0, nullptr)) {
    std::fprintf(stderr, "%s: %s\n", argv[3], image.message);
    return 1;
  }
  return 0;
}
