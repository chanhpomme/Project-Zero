// Apply the shared wear brush to the two high-resolution Race Edition charts.
// libpng is needed only when reauthoring this optional local asset.
#include "vehicle_wear.h"

#include <png.h>
#include <array>
#include <cstdio>

int main(int argc, char** argv) {
  if (argc != 4) return 1;
  std::array<wear::Bytes, 3> maps;
  int w=0, h=0;
  for (int i=0; i<3; ++i) {
    png_image img{};
    img.version=PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_file(&img,argv[i+1])) return 2;
    if (!i) {
      w=int(img.width);
      h=int(img.height);
    }
    if (w!=2048 || (h!=1024 && h!=2048) || int(img.width)!=w || int(img.height)!=h) return 3;
    img.format=PNG_FORMAT_RGBA;
    maps[i].resize(PNG_IMAGE_SIZE(img));
    if (!png_image_finish_read(&img,nullptr,maps[i].data(),0,nullptr)) return 4;
    png_image_free(&img);
  }

  // The original has separate silver, primer and painted regions. Replace
  // the exposed silver and rebuild the fracture profile on the same edges.
  wear::Bytes bare(w*h), guides(w*h/4);
  for (int y=0; y<h; ++y) {
    for (int x=0; x<w; ++x) {
      int p=y*w+x;
      auto c=maps[0].data()+4*p;
      auto m=maps[2].data()+4*p;
      auto [lo,hi]=std::minmax({c[0],c[1],c[2]});
      if (hi-lo>42 || lo<62 || hi>233 || m[1]<83 || m[2]<121) continue;
      bare[p]=1;
      int start=4*((y/4)*(w/4)+x/4);
      std::fill_n(guides.data()+start,4,173);
    }
  }
  const auto original=maps;
  for (auto& map : maps) wear::Paint::heal(map,bare,w,h);
  wear::Paint cuts(w,h,7100+h);
  cuts.trace(guides,w/4,h/4,true);
  cuts.apply(maps[0].data(),maps[1].data(),maps[2].data());
  for (int i=0; i<3; ++i) {
    // Keep both the cut and its shadow inside the hand-painted chip.
    // Intact enamel, numbers and stripes retain the exact source pixels.
    for (int p=0; p<w*h; ++p) {
      for (int j=4*p; j<4*p+3; ++j) {
        int src=original[i][j];
        maps[i][j]=bare[p] ? (src+2*maps[i][j]+1)/3 : src;
      }
    }
    png_image img{};
    img.version=PNG_IMAGE_VERSION;
    img.width=w;
    img.height=h;
    img.format=PNG_FORMAT_RGBA;
    if (!png_image_write_to_file(&img,argv[i+1],0,maps[i].data(),0,nullptr)) return 5;
  }
}
