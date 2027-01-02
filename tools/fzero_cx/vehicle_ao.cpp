// Bake soft contact shadows into the hull. A short ray against nearby triangles
// avoids darkening a machine's entire underside or the paint below a high wing.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

struct Point { float x, y, z; };
struct Vertex { Point p, n; };
struct Triangle { uint32_t a, b, c; };

static float dot(Point p, Point n) { return p.x*n.x + p.y*n.y + p.z*n.z; }

int main() {
  uint32_t count, faces;
  if (!std::fread(&count, 4, 1, stdin) || !std::fread(&faces, 4, 1, stdin) ||
      !count || count > 1000000 || faces > 1000000) return 1;
  std::vector<Vertex> vertices(count);
  std::vector<Triangle> triangles(faces);
  if (std::fread(vertices.data(), sizeof(Vertex), count, stdin) != count ||
      std::fread(triangles.data(), sizeof(Triangle), faces, stdin) != faces) return 2;
  for (auto t : triangles)
    if (std::max({t.a, t.b, t.c}) >= count) return 3;

  std::vector<Point> projected(count);
  std::vector<float> shade(count), weights(count), nearest(count);
  // Bin projected sample positions, then intersect only triangles covering their cells.
  constexpr int size = 160;
  std::vector<int> head(size*size), next(count);
  auto cell = [](float x) { return std::clamp(int(x*18+size/2), 0, size-1); };
  constexpr int pairs = 24;
  for (int i = 0; i < pairs; ++i) {
    float x = (i+.5f)/pairs, r = std::sqrt(1-x*x);
    float a = std::cos(i*2.39996323f), b = std::sin(i*2.39996323f);
    for (float s : {-x,x}) {
      Point ray{s,r*a,r*b}, u{0,-b,a}, v{r,-s*a,-s*b};
      std::fill(head.begin(),head.end(),-1);
      constexpr float radius = .43f;
      std::fill(nearest.begin(),nearest.end(),radius);
      for (uint32_t j = 0; j < count; ++j) {
        auto [p,n] = vertices[j];
        Point q{dot(p,u),dot(p,v),dot(p,ray)};
        projected[j] = q;
        if (dot(n,ray) <= 0) continue;
        auto& start = head[cell(q.x)+size*cell(q.y)];
        next[j] = start;
        start = int(j);
      }
      for (auto t : triangles) {
        Point p = projected[t.a], q = projected[t.b], h = projected[t.c];
        float dx = q.x-p.x, dy = q.y-p.y, ex = h.x-p.x, ey = h.y-p.y;
        float det = dx*ey-dy*ex;
        if (std::abs(det)<1.e-9f) continue;
        int left = cell(std::min({p.x,q.x,h.x})), right = cell(std::max({p.x,q.x,h.x}));
        int top = cell(std::min({p.y,q.y,h.y})), bottom = cell(std::max({p.y,q.y,h.y}));
        for (int row = top; row <= bottom; ++row)
          for (int col = left; col <= right; ++col)
            for (int j = head[row*size+col]; j >= 0; j = next[j]) {
              Point sample = projected[j];
              float m = sample.x-p.x, n = sample.y-p.y;
              float f = (m*ey-n*ex)/det, g = (n*dx-m*dy)/det;
              if (f < 0 || g < 0 || f+g > 1) continue;
              float d = p.z + f*(q.z-p.z) + g*(h.z-p.z) - sample.z;
              if (d > .005f) nearest[j] = std::min(nearest[j],d);
            }
      }
      for (uint32_t j = 0; j < count; ++j) {
        float w = std::max(0.f,dot(vertices[j].n,ray));
        weights[j] += w;
        shade[j] += w * (1-nearest[j]/radius);
      }
    }
  }
  for (uint32_t j = 0; j < count; ++j)
    shade[j] = 1-.64f*shade[j]/std::max(.01f,weights[j]);
  return std::fwrite(shade.data(),sizeof(float),count,stdout) != count;
}
