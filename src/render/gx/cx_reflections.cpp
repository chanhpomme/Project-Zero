// The cockpit samples the current course before drawing the interior. On
// enhanced circuits the deck mirror captures the venue and emissive rails.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "gx_internal.h"
#include "interp.h"

namespace fzgx::render::gx {
namespace {

using Point = std::array<float, 3>;
float dot(Point a, Point b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Point operator+(Point a, Point b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
Point operator-(Point a, Point b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Point operator*(Point a, float b) { return {a[0] * b, a[1] * b, a[2] * b}; }

struct Surface {
  Point p, n;
};

Surface transform(const VertexUniforms& view, const GpuVertex& v) {
  Surface out;
  for (int i = 0; i < 3; i++) {
    const auto& row = view.posmtx[std::min<int>(v.mtx[0], 61) + i];
    const Point axis{row[0], row[1], row[2]};
    out.p[i] = dot(axis, {v.pos[0], v.pos[1], v.pos[2]}) + row[3];
    out.n[i] = dot(axis, {v.nrm[0], v.nrm[1], v.nrm[2]});
  }
  return out;
}

// Closest point to the eye on each deck triangle, including the boundary.
// Interpolate its smooth vertex normal so a triangle diagonal can't flip the
// mirror camera. The surface frame is entirely in the current view space.
struct Mirror {
  float distance2 = 1e10f;
  Point eye{};
  void consider(Surface a, Surface b, Surface c) {
    Point u = b.p - a.p, v = c.p - a.p;
    float uu = dot(u, u), vv = dot(v, v), uv = dot(u, v);
    float du = -dot(a.p, u), dv = -dot(a.p, v);
    float det = uu * vv - uv * uv;
    if (det <= 1e-8f) return;
    float x = (du * vv - dv * uv) / det;
    float y = (dv * uu - du * uv) / det;
    const auto point = [&](float s, float t) {
      Point p = a.p + u * s + v * t;
      float d = dot(p, p);
      if (d >= distance2) return;
      Point n = a.n * (1.0f - s - t) + b.n * s + c.n * t;
      float length2 = dot(n, n);
      if (!(length2 > 0.01f) || dot(n, p) >= 0.0f) return;
      distance2 = d;
      eye = n * (2.0f * dot(p, n) / length2);
    };
    if (x >= 0 && y >= 0 && x + y <= 1) {
      point(x, y);
    } else {
      point(std::clamp(du / uu, 0.0f, 1.0f), 0);
      point(0, std::clamp(dv / vv, 0.0f, 1.0f));
      Point w = c.p - b.p;
      float t = std::clamp(-dot(b.p, w) / dot(w, w), 0.0f, 1.0f);
      point(1.0f - t, t);
    }
  }
};

bool receiver(uint32_t kind) {
  return kind == GX_PORT_TWIST_DECK || kind == GX_PORT_TWIST_CHARGE || kind == GX_PORT_TWIST_CHARGE_BASE ||
         kind == GX_PORT_TWIST_GRATE || kind == GX_PORT_TWIST_TUNNEL_DECK ||
         kind == GX_PORT_CIRCUIT_DECK || kind == GX_PORT_CIRCUIT_GRATE || kind == GX_PORT_CIRCUIT_CHARGE;
}

struct Batch {
  DrawCall dc;
  VertexUniforms vu;
  PixelUniforms pu;
  size_t first, index;
  uint32_t kind;
  StreamSlice stream;
};

// Window bands alongside or directly above the pilot can leave the forward
// reflection image while still illuminating the cabin. Estimate their solid
// angle from the actual glass triangles. Keep one broad source on each side.
struct Windows {
  std::array<float, 4> side[2]{};

  void add(Point a, Point b, Point c) {
    Point p = (a + b + c) * (1.f / 3.f);
    float d2 = dot(p, p);
    if (!(d2 > 1 && d2 < 240 * 240)) return;
    Point u = b - a, v = c - a;
    Point area{u[1]*v[2] - u[2]*v[1], u[2]*v[0] - u[0]*v[2], u[0]*v[1] - u[1]*v[0]};
    Point dir = p * (1.f / std::sqrt(d2));
    // The deck obscures windows below the road. Fade out at the back
    // of the canopy before the game culls buildings behind the vehicle.
    float visible = std::clamp(1.f + 4.f * dir[1], 0.f, 1.f) * std::clamp(1.f - 2.f * dir[2], 0.f, 1.f);
    float fade = 1.f - d2 / (240 * 240);
    float power = std::abs(dot(area, dir)) * .5f / d2 * visible * fade * fade;
    float right = std::clamp(.5f + 2.f * dir[0], 0.f, 1.f);
    for (int i = 0; i < 2; ++i) {
      float weight = power * (i ? right : 1.f - right);
      for (int j = 0; j < 3; ++j) side[i][j] += dir[j] * weight;
      side[i][3] += weight;
    }
  }
};

struct View {
  GXPortTwistPhase phase = GX_PORT_TWIST_RESOLVE;
  std::vector<Batch> batches;
  std::vector<GpuVertex> verts;
  std::vector<uint32_t> indices;
  Mirror mirror;
  Windows windows;
  TexId image = 0;
  size_t deck = 0;

  void reset() {
    batches.clear();
    verts.clear();
    indices.clear();
    mirror = {};
    windows = {};
    deck = 0;
  }

  void collect(const DrawCall& dc, StreamSlice stream) {
    if (phase == GX_PORT_TWIST_RESOLVE || dc.rs.topology != Topology::Triangles || dc.vu->proj[1][2] != 0.0f ||
        dc.pu->efb[2] != 0.0f || !dc.rs.color_update)
      return;
    if (dc.vu->counts[2] != 0 && dc.vu->counts[2] != 4) return;  // machine, cockpit, effects
    const uint32_t order = dc.pu->stage[0][2];
    const uint32_t kind = (order & 255u) == 0x10u ? ((order >> 25) & 31u) : 0;
    // Even in a manually opened mirror view Red Canyon has no receivers.
    if (kind >= GX_PORT_CIRCUIT_DECK && (dc.pu->stage[1][2] >> 25) == 38) return;
    // The marker lenses and rail backings are untextured vertex-colour
    // geometry in StageDisp. Translucent objects must carry a course tag:
    // effects, HUD elements and unrelated texture bindings never enter here.
    if (!kind && phase != GX_PORT_TWIST_CITY && !(phase == GX_PORT_TWIST_BEGIN && dc.vu->counts[1] == 0)) return;
    if (kind == GX_PORT_TWIST_STEEL || kind == GX_PORT_TWIST_RED || kind == GX_PORT_TWIST_UNDERSIDE) return;
    if (receiver(kind)) {
      if (!dc.rs.z_enable || !dc.rs.z_update || dc.tex[5] || dc.tex[6]) return;
      deck = batches.size();
    }
    if (receiver(kind) || kind == GX_PORT_TWIST_GLASS) {
      for (uint32_t i = 0; i + 2 < dc.index_count; i += 3) {
        const auto vertex = [&](uint32_t j) { return transform(*dc.vu, dc.vertices[dc.indices[i + j]]); };
        auto a = vertex(0), b = vertex(1), c = vertex(2);
        if (kind == GX_PORT_TWIST_TUNNEL_DECK) {
          // The tunnel floor shares its edge normals with the cylindrical
          // wall. Both edges are on one plane across its 80 m width.
          Point u = b.p - a.p, v = c.p - a.p;
          Point n{u[1]*v[2] - u[2]*v[1], u[2]*v[0] - u[0]*v[2], u[0]*v[1] - u[1]*v[0]};
          a.n = b.n = c.n = dot(n, a.n) < 0.f ? n * -1.f : n;
        }
        if (receiver(kind)) mirror.consider(a, b, c);
        else windows.add(a.p, b.p, c.p);
      }
    }
    batches.push_back({dc, *dc.vu, *dc.pu, verts.size(), indices.size(), kind, stream});
    if (!dc.buf) {
      verts.insert(verts.end(), dc.vertices, dc.vertices + dc.vertex_count);
      indices.insert(indices.end(), dc.indices, dc.indices + dc.index_count);
    }
  }

  void render(Backend& be);
};

// Replay may interrupt the main view between the deck and the cockpit.
// Keep the two resolved images independent until their last consumer.
View views[2];
uint64_t version = 1ull << 62;  // outside normal GX counters and interpolation (bit 63)

// The model supplies glass first, then the stationary console, yoke and
// levers. The illuminated readouts finish the assembly. Keep the two static
// mesh draws until then. Both the CX buffers and replay's vertex storage
// outlive the sequence, but the per-draw uniforms are transient.
struct SavedDraw {
  DrawCall dc{};
  VertexUniforms vu{};
  PixelUniforms pu{};
  void save(const DrawCall& source) {
    dc = source;
    vu = *source.vu;
    pu = *source.pu;
    dc.vu = &vu;
    dc.pu = &pu;
  }
};

struct Cabin {
  SavedDraw glass, panel;
  // The scene probe belongs to one view only. Never sample a previous lap,
  // the other render target or a failed reflection capture.
  TexId scene = 0;
  TexId surroundings = 0;
  bool captured = false;
  std::array<float, 4> projection{};
  Point eye{};
  Windows windows;
  void capture(Backend& be, const DrawCall& glass);
  void bind(DrawCall& dc, PixelUniforms& pu) const;
  void finish(Backend& be, const DrawCall& instruments);
};

Cabin cabins[2];
TexId dashboard = 0;
constexpr Rect target{0, 0, 576, 224};

void filtered(DrawCall& dc, unsigned unit, TexId id) {
  dc.tex[unit] = id;
  dc.samp[unit] = {};
  dc.samp[unit].min_filter = GX_LIN_MIP_LIN;
  dc.samp[unit].max_lod = kLodNoClamp;
}

// This draw precedes all interior geometry, race notices and menus. Take
// the same snapshot during interpolation so the lighting follows that view.
void Cabin::capture(Backend& be, const DrawCall& source) {
  captured = false;
  // The below-deck camera can be outside the tunnel lining on Serial
  // Gaps. Use the driver's side of the glass for the whole course, even
  // approaching a portal, so there is no switch in exposure at its edge.
  if (!source.pu->konst[0][1]) scene = 0;
  if (scene && !source.pu->konst[0][3]) return;
  EfbCopy copy;
  copy.src = source.scissor;
  copy.cockpit_light = true;
  int width, height;
  TexId next = be.copy_to_texture(copy, width, height, surroundings);
  if (!next) return;
  if (surroundings && surroundings != next) be.destroy_texture(surroundings);
  surroundings = next;
  captured = true;
}

void Cabin::bind(DrawCall& dc, PixelUniforms& pu) const {
  pu.konst[1][3] = scene != 0;
  if (scene) {
    for (int i = 0; i < 2; ++i)
      std::copy(windows.side[i].begin(), windows.side[i].end(), pu.texsize[2 + i]);
  }
  if (captured) {
    filtered(dc, 6, surroundings);
    pu.konst[1][0] = 2;
    return;
  }
  if (!scene) return;
  filtered(dc, 6, scene);
  std::copy(projection.begin(), projection.end(), pu.texsize[5]);
  std::copy(eye.begin(), eye.end(), pu.texsize[6]);
  pu.konst[1][0] = 1;
}

// Mirror the lit instrument panel itself across each side facet. Render
// both halves into the road pass's scratch target after its image is copied.
// Copy at full size without mipmaps. Building a second, smaller mip chain
// would force the road's scratch image to be reallocated twice a frame.
void Cabin::finish(Backend& be, const DrawCall& instruments) {
  if (!glass.dc.vertex_count) return;
  if (panel.dc.vertex_count && be.begin_pass(2, target, PassKind::Reflection)) {
    const uint8_t black[4] = {};
    be.clear_efb(target, true, true, true, black, 0xffffff);
    for (float side : {-1.f, 1.f}) {
      // dot(n, p) = h, in cockpit metres. Matches the side panes in
      // cockpit_model.py. Reflect the mesh before the driver's head offset.
      const Point n{side * .17f, 1.f, -.28192f};
      const float h = (.65449f + .17f) * .1097f;
      const float scale = 2.f / dot(n, n);
      for (const DrawCall* src : {static_cast<const DrawCall*>(&panel.dc), &instruments}) {
        auto dc = *src;
        VertexUniforms vu = *src->vu;
        // Keep normals and emitters in cockpit space and reflect the
        // shading view vector back into that space in the material.
        PixelUniforms pu = *src->pu;
        pu.konst[1][2] = 1;
        std::copy(n.begin(), n.end(), pu.texsize[4]);
        dc.pu = &pu;
        for (int i = 0; i < 3; ++i) {
          for (int j = 0; j < 3; ++j) vu.posmtx[i][j] -= scale * n[i] * n[j];
          vu.posmtx[i][3] += scale * n[i] * h;
        }
        // Capture slopes from -1.6 to 1.6 across, +.65 to -.50 vertically.
        vu.proj[0][0] = 1.f / 1.6f;
        vu.proj[0][2] = 2.f / 1.15f;
        vu.proj[0][3] = .15f / 1.15f;
        dc.vu = &vu;
        dc.vu_version = ++version;
        dc.pu_version = ++version;
        dc.viewport[0] = dc.viewport[1] = 0;
        dc.viewport[2] = float(target.w);
        dc.viewport[3] = float(target.h);
        dc.scissor = {side < 0 ? 0 : target.w / 2, 0, target.w / 2, target.h};
        dc.rs.cull = GX_CULL_NONE;
        be.draw(dc);
      }
    }
    EfbCopy copy;
    copy.src = target;
    int w, h;
    TexId next = be.copy_to_texture(copy, w, h, dashboard);
    be.end_pass();
    if (next) {
      if (dashboard && dashboard != next) be.destroy_texture(dashboard);
      dashboard = next;
      filtered(glass.dc, 5, dashboard);
      glass.dc.samp[5].min_filter = GX_LINEAR;
      glass.pu.konst[1][1] = 1;
      glass.pu.texsize[5][0] = 1.f / w;
      glass.pu.texsize[5][1] = 1.f / h;
    }
  }
  // The glass is composited behind every opaque interior surface. It
  // occupies the far end of the depth interval reserved for the cockpit.
  glass.vu.proj[1][0] = .9401f;
  glass.vu.proj[1][1] = 0;
  glass.dc.vu_version = ++version;
  glass.dc.pu_version = ++version;
  be.draw(glass.dc);
  glass.dc.vertex_count = panel.dc.vertex_count = 0;
  captured = false;
  scene = 0;
}

void View::render(Backend& be) {
  if (batches.empty() || !receiver(batches[deck].kind)) return;
  const auto& camera = batches[deck].vu;
  const float near = std::abs(camera.proj[1][1]);
  if (!(near > 0) || !be.begin_pass(2, target, PassKind::Reflection)) return;
  const uint8_t clear[4] = {5, 11, 20, 0};
  be.clear_efb(target, true, true, true, clear, 0xffffff);
  // Project from below the tangent plane without inverting winding. The
  // receiving shader reflects the ray instead. Overscan covers bank changes.
  Point eye = mirror.eye;
  const float fx = camera.proj[0][0] * 0.82f;
  const float fy = camera.proj[0][2] * 1.10f;
  constexpr float shift = 0.42f;
  const auto submit = [&](Batch& b) {
    auto& dc = b.dc;
    dc.vu = &b.vu;
    dc.pu = &b.pu;
    dc.vu_version = ++version;
    dc.pu_version = ++version;
    if (!dc.buf) {
      dc.vertices = verts.data() + b.first;
      dc.indices = indices.data() + b.index;
      dc.stream = &b.stream;
    }
    be.draw(dc);
  };
  for (Batch& b : batches) {
    if (receiver(b.kind)) continue;
    auto& dc = b.dc;
    auto& vu = b.vu;
    // Only shift position matrices. The same array also holds texture transforms.
    const auto* vertices = dc.buf ? dc.vertices : verts.data() + b.first;
    uint64_t shifted = 0;
    for (uint32_t i = 0; i < dc.vertex_count; ++i) {
      const int base = std::min<int>(vertices[i].mtx[0], 61);
      if (shifted & (1ull << base)) continue;
      shifted |= 1ull << base;
      for (int row = 0; row < 3; ++row) vu.posmtx[base + row][3] -= eye[row];
    }
    vu.proj[0][0] = fx;
    vu.proj[0][1] = 0;
    vu.proj[0][2] = fy;
    vu.proj[0][3] = shift;
    dc.viewport[0] = dc.viewport[1] = 0;
    dc.viewport[2] = float(target.w);
    dc.viewport[3] = float(target.h);
    dc.scissor = target;
    submit(b);
  }
  EfbCopy copy;
  copy.src = target;
  copy.reflection_near = near;
  int width = 0, height = 0;
  const TexId next = be.copy_to_texture(copy, width, height, image);
  be.end_pass();
  if (!next) return;
  if (image && image != next) be.destroy_texture(image);
  image = next;
  Cabin& cabin = cabins[this == &views[1]];
  cabin.eye = eye;
  cabin.windows = windows;
  cabin.scene = image;
  cabin.projection = {0.5f * fx, -0.5f * fy, 0.5f, 0.5f + 0.5f * shift};
  // Draw only at samples where the grating or recharge glass survived the depth test.
  // Never update depth, machine silhouettes, or the framebuffer alpha.
  for (Batch& b : batches) {
    if (!receiver(b.kind)) continue;
    auto& dc = b.dc;
    dc.rs.z_func = GX_EQUAL;
    dc.rs.z_update = dc.rs.alpha_update = dc.rs.dst_alpha = false;
    dc.rs.blend_type = GX_BM_BLEND;
    // Perforated decks retain the alpha of the original
    // cutouts, including the filtered pixels along the edges of the holes.
    const bool perforated = b.kind == GX_PORT_TWIST_GRATE || b.kind == GX_PORT_CIRCUIT_GRATE;
    dc.rs.blend_src = perforated ? GX_BL_SRCALPHA : GX_BL_ONE;
    dc.rs.blend_dst = GX_BL_ONE;
    filtered(dc, 6, image);
    auto& pu = b.pu;
    // Bit 30 selects specular only. Neither sampler 5 nor 6 is used by these
    // GX materials, so their size uniforms can carry the reflection transform.
    pu.stage[0][2] |= 1u << 30;
    std::copy(eye.begin(), eye.end(), pu.texsize[6]);
    std::copy(cabin.projection.begin(), cabin.projection.end(), pu.texsize[5]);
    pu.fog_color[0] = pu.fog_color[1] = pu.fog_color[2] = 0;
    submit(b);
  }
}
}  // namespace

void draw_with_reflections(Backend& be, const DrawCall& dc, bool replay) {
  auto& cabin = cabins[replay];
  if (dc.vu->counts[2] == 3 && dc.pu->efb[2] == kCockpitMaterial) {
    DrawCall lit = dc;
    PixelUniforms pu = *dc.pu;
    lit.pu = &pu;
    lit.pu_version = ++version;
    if (dc.rs.blend_type == GX_BM_BLEND) {
      cabin.capture(be, dc);
      cabin.glass.save(lit);
      cabin.panel.dc.vertex_count = 0;
      return;
    }
    cabin.bind(lit, pu);
    if (dc.vertex_count && dc.vertices[0].mtx[0] == GX_PNMTX0) cabin.panel.save(lit);
    be.draw(lit);
    return;
  }
  auto& view = views[replay];
  if (view.phase != GX_PORT_TWIST_RESOLVE) {
    StreamSlice stream;
    auto first = dc;
    if (!dc.buf && dc.rs.topology == Topology::Triangles) first.stream = &stream;
    be.draw(first);
    view.collect(dc, stream);
  } else {
    be.draw(dc);
  }
  if (dc.pu->efb[2] == kInstrumentMaterial && dc.rs.blend_dst != GX_BL_ONE) cabin.finish(be, dc);
}

void reflection_view(Backend* be, GXPortTwistPhase phase, bool replay) {
  View& view = views[replay];
  if (phase == GX_PORT_TWIST_BEGIN) {
    cabins[replay].scene = 0;
    view.reset();
  } else if (view.phase == GX_PORT_TWIST_RESOLVE)
    return;
  if (phase == GX_PORT_TWIST_RESOLVE) {
    if (be) view.render(*be);
    view.reset();
  }
  view.phase = phase;
}

void release_reflections(Backend* be) {
  if (be && dashboard) be->destroy_texture(dashboard);
  dashboard = 0;
  for (Cabin& cabin : cabins) {
    if (be && cabin.surroundings) be->destroy_texture(cabin.surroundings);
    cabin = {};
  }
  for (View& view : views) {
    if (be && view.image) be->destroy_texture(view.image);
    view = {};
  }
}
}  // namespace fzgx::render::gx

extern "C" void GXPortTwistView(GXPortTwistPhase phase) {
  using namespace fzgx::render::gx;
  flush();
  reflection_view(backend(), phase, false);
  if (interp::g_recording) interp::record_reflection(phase);
}
