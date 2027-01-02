// Red Canyon's falling boulders. Refine the isolated unit mesh in model
// space and reuse it for each instance without modifying the course.
#include "gx_internal.h"

#include <algorithm>
#include <cmath>

#include "texdecode.h"

namespace fzgx::render::gx {
namespace {

StaticMesh boulder;
uint64_t source_hash = 0;

GpuVertex halfway(const GpuVertex& a, const GpuVertex& b) {
  GpuVertex m = a;
  for (int i = 0; i < 3; ++i) {
    m.pos[i] = (a.pos[i] + b.pos[i]) * .5f;
    m.nrm[i] = (a.nrm[i] + b.nrm[i]) * .5f;
    m.bin[i] = (a.bin[i] + b.bin[i]) * .5f;
    m.tan[i] = (a.tan[i] + b.tan[i]) * .5f;
  }
  for (int i = 0; i < 4; ++i) {
    m.col0[i] = (a.col0[i] + b.col0[i] + 1) / 2;
    m.col1[i] = (a.col1[i] + b.col1[i] + 1) / 2;
  }
  for (int i = 0; i < 8; ++i)
    for (int j = 0; j < 2; ++j) m.tex[i][j] = (a.tex[i][j] + b.tex[i][j]) * .5f;
  return m;
}

// Distances to split faces and smaller chips in the unit IWA model.
// The same point on either side of a UV seam must get the same radius.
float radius(float x, float y, float z) {
  float face = std::max({std::abs(.83f * x + .55f * y), std::abs(.51f * x - .77f * y + .38f * z),
                         std::abs(.22f * x - .32f * y - .92f * z), std::abs(.60f * x + .79f * z),
                         std::abs(.29f * x - .88f * y - .37f * z), std::abs(.82f * x - .20f * y - .54f * z)});
  float ridge = std::abs(std::sin(7 * x + 4 * y - 2 * z) * std::sin(8 * y + 5 * z));
  return std::min(1.038f, .923f / std::max(.1f, face)) - .052f * ridge + .016f * std::sin(19 * z + 8 * x);
}

void shape_rock(GpuVertex& v) {
  float x = v.pos[0], y = v.pos[1], z = v.pos[2];
  float len = std::sqrt(x * x + y * y + z * z);
  if (len < .001f) return;
  x /= len;
  y /= len;
  z /= len;
  float r = radius(x, y, z);
  v.pos[0] = r * x;
  v.pos[1] = r * y;
  v.pos[2] = r * z;
  // Project the radius gradient onto the tangent plane for diffuse lighting.
  constexpr float d = .027f;
  float dx = (radius(x + d, y, z) - radius(x - d, y, z)) / (2 * d);
  float dy = (radius(x, y + d, z) - radius(x, y - d, z)) / (2 * d);
  float dz = (radius(x, y, z + d) - radius(x, y, z - d)) / (2 * d);
  float radial = r + x * dx + y * dy + z * dz;
  v.nrm[0] = radial * x - dx;
  v.nrm[1] = radial * y - dy;
  v.nrm[2] = radial * z - dz;
}

void subdivide(StaticMesh& mesh, const DrawCall& dc) {
  auto& v = mesh.vertices;
  auto& idx = mesh.indices;
  v.reserve(dc.vertex_count + dc.index_count);
  v.assign(dc.vertices, dc.vertices + dc.vertex_count);
  idx.clear();
  idx.reserve(dc.index_count * 4);
  for (uint32_t i = 0; i < dc.index_count; i += 3) {
    uint32_t a = dc.indices[i], b = dc.indices[i + 1], c = dc.indices[i + 2];
    uint32_t m = static_cast<uint32_t>(v.size());
    v.push_back(halfway(v[a], v[b]));
    v.push_back(halfway(v[b], v[c]));
    v.push_back(halfway(v[c], v[a]));
    idx.insert(idx.end(), {a, m, m + 2, m, b, m + 1, m + 2, m + 1, c, m, m + 1, m + 2});
  }
  for (auto& vertex : v) shape_rock(vertex);
}

}  // namespace

void refine_boulder(Backend& be, DrawCall& dc) {
  // All IWA instances share one display list. Leave other layouts untouched
  // if a replacement model or a different batch is bound.
  if (dc.vu->counts[1] != 1 || dc.vertex_count != 360 || dc.index_count != 960) return;
  uint64_t key = tex::hash_bytes(dc.vertices, dc.vertex_count * sizeof(GpuVertex));
  key = tex::hash_bytes(dc.indices, dc.index_count * sizeof(uint32_t), key);
  if (boulder.vertices.empty()) {
    subdivide(boulder, dc);
    boulder.upload(be);
    source_hash = key;
  } else if (key != source_hash) {
    return;
  }
  dc.vertices = boulder.vertices.data();
  dc.indices = boulder.indices.data();
  dc.vertex_count = static_cast<uint32_t>(boulder.vertices.size());
  dc.index_count = static_cast<uint32_t>(boulder.indices.size());
  dc.buf = boulder.buffer;
  dc.buf_first_index = dc.vertex_count * (sizeof(GpuVertex) / sizeof(uint32_t));
}

void release_canyon(Backend* be) {
  if (be && boulder.buffer) be->destroy_static_buffer(boulder.buffer);
  boulder = {};
  source_hash = 0;
}

}  // namespace fzgx::render::gx
