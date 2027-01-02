// Animated ROB models and race portraits. The game has already evaluated
// the body, face, hand and accessory motions when their GX batches arrive.
#include <algorithm>
#include <cmath>
#include <numeric>
#include <string_view>

#include "../render.h"
#include "gx_internal.h"

namespace fzgx::render::gx {
namespace {

bool enabled = false;

// Only the base image on map 1 selects a material. Ignore untextured
// effects, texture animations without normals, and unrelated props.
int costume_slot(const DrawCall& dc) {
  if (!dc.tex[1] || !g.texmap[1].image || dc.rs.topology != Topology::Triangles || (dc.pu->stage[0][2] & 255) != 0x10 ||
      dc.vu->counts[1] > 4 || dc.vu->counts[2] || dc.vu->counts[3] || dc.pu->efb[2] != 0)
    return -1;
  for (unsigned i = 0; i < g.pilot->count; ++i) {
    if (g.texmap[1].image == g.pilot->images[i]) return int(i);
  }
  return -1;
}

// Baba's boots have a zero diffuse coefficient and no texture. Do not
// recolour the translucent lenses, face layers or other pilots' silhouettes.
bool boot_leather(const DrawCall& dc) {
  const auto& m = dc.vu->mat[0];
  return g.pilot->black_leather && dc.rs.topology == Topology::Triangles && dc.rs.z_update &&
         dc.pu->misc[0] == 1 && (dc.pu->stage[0][2] & 255) == 0xff && dc.pu->efb[2] == 0 &&
         !dc.vu->counts[1] && !dc.vu->counts[2] && !dc.vu->counts[3] &&
         (dc.vu->chan_ctrl[0] & (kChanLighting | kChanMatVtx)) == kChanLighting &&
         m[0] == 0 && m[1] == 0 && m[2] == 0 && m[3] == 1;
}

float dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
void unit(float* n) {
  float s = 1.f / std::sqrt(std::max(dot(n, n), 1.e-20f));
  for (int k = 0; k < 3; ++k) n[k] *= s;
}

// Resolve each corner's own bone before blending. In particular a midpoint
// across an elbow must not use the position matrix of either endpoint.
GpuVertex pose(const GpuVertex& v, const VertexUniforms& vu) {
  GpuVertex p = v;
  p.mtx[0] = 0;
  unsigned row = std::min<unsigned>(v.mtx[0], 61);
  for (unsigned r = 0; r < 3; ++r) {
    const auto& m = vu.posmtx[row + r];
    p.pos[r] = dot(m, v.pos) + m[3];
    p.nrm[r] = p.bin[r] = p.tan[r] = 0;
    for (unsigned c = 0; c < 3; ++c) {
      unsigned j = ((row & 31) + r) * 3 + c;
      const float scale = vu.nrmmtx[j / 4][j % 4];
      p.nrm[r] += scale * v.nrm[c];
      p.bin[r] += scale * v.bin[c];
      p.tan[r] += scale * v.tan[c];
    }
  }
  unit(p.nrm);
  return p;
}

GpuVertex interpolate(const GpuVertex& a, const GpuVertex& b, float t) {
  GpuVertex p = a;
  for (int i = 0; i < 3; ++i) {
    p.pos[i] = a.pos[i] * (1 - t) + b.pos[i] * t;
    p.nrm[i] = a.nrm[i] * (1 - t) + b.nrm[i] * t;
    p.bin[i] = a.bin[i] * (1 - t) + b.bin[i] * t;
    p.tan[i] = a.tan[i] * (1 - t) + b.tan[i] * t;
  }
  unit(p.nrm);
  for (int i = 0; i < 4; ++i) {
    p.col0[i] = uint8_t(a.col0[i] * (1 - t) + b.col0[i] * t + .5f);
    p.col1[i] = uint8_t(a.col1[i] * (1 - t) + b.col1[i] * t + .5f);
  }
  for (int i = 0; i < 8; ++i)
    for (int j = 0; j < 2; ++j) p.tex[i][j] = a.tex[i][j] * (1 - t) + b.tex[i][j] * t;
  return p;
}

struct Edge {
  uint32_t a, b, corner;
  bool operator<(const Edge& e) const { return a == e.a ? b < e.b : a < e.a; }
};

// Reuse scratch between batches. submit_draw consumes it synchronously.
struct PilotMesh {
  std::vector<GpuVertex> verts;
  std::vector<uint32_t> indices, order, point;
  std::vector<Edge> edges;
  std::vector<float> creases;

  void bind(DrawCall& dc) const {
    dc.vertices = verts.data();
    dc.indices = indices.data();
    dc.vertex_count = uint32_t(verts.size());
    dc.index_count = uint32_t(indices.size());
  }

  void subdivide(const DrawCall& dc, bool falcon, bool already_posed = false) {
    const uint32_t nv = dc.vertex_count, ni = dc.index_count;
    verts.resize(nv + ni);
    order.resize(nv);
    point.resize(nv);
    edges.resize(ni);
    creases.assign(nv, 0.f);
    indices.clear();
    indices.reserve(ni * 4);
    for (uint32_t i = 0; i < nv; ++i) {
      verts[i] = already_posed ? dc.vertices[i] : pose(dc.vertices[i], *dc.vu);
      if (already_posed) continue;
      verts[i].tex[7][0] = verts[i].tex[7][1] = 0.f;
      if (falcon) {
        // Reserved for the embossed cuff profile and the CX vertex shader.
        std::memset(verts[i].tex + 2, 0, 2 * sizeof(verts[i].tex[0]));
      }
    }

    // GX strips duplicate vertices across UV seams. Match positions first,
    // keeping each face's UVs and shading normals on its own side.
    std::iota(order.begin(), order.end(), 0u);
    auto compare = [&](uint32_t a, uint32_t b) {
      return std::memcmp(verts[a].pos, verts[b].pos, sizeof(verts[a].pos));
    };
    std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return compare(a, b) < 0; });
    for (uint32_t i = 0; i < nv; ++i)
      point[order[i]] = i && !compare(order[i - 1], order[i]) ? point[order[i - 1]] : order[i];

    for (uint32_t i = 0; i < ni; i += 3) {
      const auto* t = dc.indices + i;
      const uint32_t m = nv + i;
      for (uint32_t j = 0; j < 3; ++j) {
        uint32_t a = t[j], b = t[(j + 1) % 3];
        verts[m + j] = interpolate(verts[a], verts[b], .5f);
        edges[i + j] = {std::min(point[a], point[b]), std::max(point[a], point[b]), i + j};
      }
      indices.insert(indices.end(), {t[0], m, m + 2, m, t[1], m + 1, m + 2, m + 1, t[2], m, m + 1, m + 2});
    }

    // Only round internal edges. Open hems, creases, and joins to other
    // batches stay on the original line. Write the same offset to both
    // midpoint copies so a moving joint never exposes a crack.
    std::sort(edges.begin(), edges.end());
    for (uint32_t i = 0, j; i < ni; i = j) {
      const Edge& e = edges[i];
      for (j = i + 1; j < ni && edges[j].a == e.a && edges[j].b == e.b; ++j) {
      }
      if (j - i != 2 || e.a == e.b) continue;
      auto& p = verts[nv + e.corner];
      auto& q = verts[nv + edges[i + 1].corner];
      if (dot(p.nrm, q.nrm) < .985f) continue;
      const auto& a = verts[dc.indices[e.corner]];
      const auto& b = verts[dc.indices[e.corner % 3 == 2 ? e.corner - 2 : e.corner + 1]];
      if (dot(a.nrm, b.nrm) < .15f) continue;
      float d[3];
      for (int k = 0; k < 3; ++k) d[k] = b.pos[k] - a.pos[k];
      // Halfway between the two tangent-plane projections, damped for
      // the long, skinny faces in the hand and mouth animations.
      float length = std::sqrt(dot(d, d));
      float bend = dot(d, b.nrm) - dot(d, a.nrm);
      float lift = std::clamp(.19f * bend, 0.f, .085f * length);
      for (int k = 0; k < 3; ++k) q.pos[k] = p.pos[k] += p.nrm[k] * lift;
      // Occlusion at inward folds follows the pose. Share the strongest
      // crease at a point so the shadow crosses UV seams without a step.
      if (!already_posed && bend < 0.f && length > 1e-8f) {
        float shade = std::min(-bend / length, 1.f);
        creases[e.a] = std::max(creases[e.a], shade);
        creases[e.b] = std::max(creases[e.b], shade);
      }
    }
    if (already_posed) return;  // the second pass interpolated the original crease depths
    for (uint32_t i = 0; i < nv; ++i) verts[i].tex[falcon ? 2 : 6][1] = creases[point[i]];
    for (const Edge& e : edges) {
      verts[nv + e.corner].tex[falcon ? 2 : 6][1] = .5f * (creases[e.a] + creases[e.b]);
    }
  }

  // Clip a narrow strip from the posed surface at constant texture V.
  // Three connected strips form a solid bevel, lip and return, even on
  // tapered forearms. No assumption about the pilot's orientation or scale.
  void rim(float center, float half_width, float height, size_t count, unsigned finish = 0) {
    const float cuts[] = {center - half_width, center - .58f * half_width, center + .58f * half_width,
                          center + half_width};
    const float rise[] = {-.12f, 1.f, 1.f, -.12f};
    for (size_t i = 0; i < count; i += 3) {
      GpuVertex tri[3] = {verts[indices[i]], verts[indices[i + 1]], verts[indices[i + 2]]};
      const float a = tri[0].tex[0][1], b = tri[1].tex[0][1], c = tri[2].tex[0][1];
      if (std::max({a, b, c}) <= cuts[0] || std::min({a, b, c}) >= cuts[3]) continue;
      for (int s = 0; s < 3; ++s) {
        GpuVertex temp[5], poly[5];
        auto clip = [](const GpuVertex* in, int n, GpuVertex* out, float limit, bool upper) {
          int written = 0;
          for (int k = 0; k < n; ++k) {
            const auto& a = in[k];
            const auto& b = in[(k + 1) % n];
            const float u = a.tex[0][1], v = b.tex[0][1];
            if (upper ? u <= limit : u >= limit) out[written++] = a;
            if ((u < limit && v > limit) || (v < limit && u > limit))
              out[written++] = interpolate(a, b, (limit - u) / (v - u));
          }
          return written;
        };
        int n = clip(tri, 3, temp, cuts[s], false);
        n = clip(temp, n, poly, cuts[s + 1], true);
        if (n < 3) continue;
        auto first = uint32_t(verts.size());
        for (int k = 0; k < n; ++k) {
          auto& v = poly[k];
          float t = (v.tex[0][1] - cuts[s]) / (cuts[s + 1] - cuts[s]);
          float h = height * (rise[s] + (rise[s + 1] - rise[s]) * t);
          for (int r = 0; r < 3; ++r) v.pos[r] += v.nrm[r] * h;
          if (finish) {
            v.tex[7][0] = float(finish);
            v.tex[7][1] = (v.tex[0][1] - center) / half_width;
          } else {
            v.tex[2][0] = float(s + 1);
          }
          verts.push_back(v);
        }
        for (unsigned k = 2; k < unsigned(n); ++k) indices.insert(indices.end(), {first, first + k - 1, first + k});
      }
    }
  }
};
}  // namespace

bool draw_pilot(Backend& be, DrawCall& dc) {
  int slot = costume_slot(dc);
  const bool boots = slot < 0 && boot_leather(dc);
  if (slot < 0 && !boots) return false;
  // Index order matches cx_costume in cx_material.glsl. Unknown layers
  // (mouth interiors, scrolls and props) retain their authored GX program.
  constexpr std::string_view finishes = "SHCTVLAMPGEDRBK";
  const char code = boots ? 'L' : g.pilot->finishes[slot];
  const bool falcon = code == 'F';
  const size_t finish = finishes.find(code);
  if (!falcon && finish == finishes.npos) return false;
  static PilotMesh mesh, closeup;
  // The _100 rig can be drawn for every driver in a race. Leave skinning
  // on the GPU and use only the costume shader for that set.
  const bool posed = !g.pilot->lowest_detail || falcon;
  // Spend the second level on close-up faces, hair, scales and Falcon's
  // helmet. Preserve the first pass's posed coordinates and crease depths.
  const bool refine = g.pilot->trims && (code == 'S' || code == 'H' || code == 'A' ||
                                        (falcon && (slot == 20 || slot == 21 || slot == 24 || slot == 27)));
  if (posed) {
    mesh.subdivide(dc, falcon);
    if (refine) {
      mesh.bind(dc);
      closeup.subdivide(dc, falcon, true);
    }
  }
  PilotMesh& surface = refine ? closeup : mesh;
  if (falcon && (slot == 1 || slot == 25)) {
    size_t count = surface.indices.size();
    float scale = std::sqrt(dot(g.vu.posmtx[0], g.vu.posmtx[0]));
    if (slot == 1) {
      surface.rim(.18f, .035f, .0028f * scale, count);
      surface.rim(.68f, .024f, .0022f * scale, count);
    } else {
      surface.rim(.57f, .022f, .0026f * scale, count);
      surface.rim(.90f, .026f, .0030f * scale, count);
    }
  } else if (posed && !falcon && g.pilot->trims) {
    const size_t count = surface.indices.size();
    for (unsigned i = 0; i < GX_PORT_PILOT_TRIMS; ++i) {
      const auto& t = g.pilot->trims[i];
      if (t.slot != slot || !t.finish || t.half_width <= 0.f) continue;
      float scale = std::sqrt(dot(dc.vu->posmtx[0], dc.vu->posmtx[0]));
      float height = t.finish == GX_TRIM_WELT ? .0018f : .0032f;
      surface.rim(t.center, t.half_width, height * scale, count, t.finish);
    }
  }
  VertexUniforms vu = *dc.vu;
  // Mode 5 keeps the GX lighting, texture matrices and TEV stages.
  vu.counts[2] = falcon ? 1 : 5;
  vu.counts[3] = 0;
  for (int r = 0; posed && r < 3; ++r) {
    for (int c = 0; c < 4; ++c) vu.posmtx[r][c] = r == c;
    for (int c = 0; c < 3; ++c) {
      int i = r * 3 + c;
      vu.nrmmtx[i / 4][i % 4] = r == c;
    }
  }
  PixelUniforms pu = *dc.pu;
  if (boots) {
    vu.counts[2] = 0;
    vu.mat[0][0] = .15f;
    vu.mat[0][1] = .13f;
    vu.mat[0][2] = .19f;
  } else if (falcon) {
    // The custom vertex path bypasses GX channel evaluation. Ignore light
    // registers left behind by a previous character when LIGHT0 is off.
    constexpr uint32_t key = kChanLighting | (1u << kChanLightShift);
    if ((vu.chan_ctrl[0] & key) != key) std::memset(vu.lights[0], 0, sizeof(vu.lights[0]));
    pu = cx_uniforms(vu.mat[0][3]);
    pu.regs[0][0] = slot;
    pu.efb[2] = 1025.f;
  } else {
    pu.efb[2] = 2048.f;
    pu.efb[3] = float(finish + (g.pilot->portrait ? 16 : 0) + (posed ? 0 : 32));
  }
  dc.vu = &vu;
  dc.pu = &pu;
  dc.vu_version = ++g.vu_version;
  dc.pu_version = ++g.pu_version;
  if (posed) surface.bind(dc);
  submit_draw(&be, dc);
  ++g.vu_version;
  ++g.pu_version;
  return true;
}

extern "C" GXBool GXPortPilotsEnabled() { return enabled; }

extern "C" void GXPortSetPilot(const GXPortPilot* pilot) {
  flush();
  g.pilot = pilot;
}
}  // namespace fzgx::render::gx

void fzgx::render::set_enhanced_pilots(bool value) { gx::enabled = value; }
