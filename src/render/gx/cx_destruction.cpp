// Story 6's mounted device and the transient effects of machine destruction.
// All geometry is in metres. Only the cloud faces and glows align with the eye.
#include <algorithm>
#include <cmath>

#include "gx_internal.h"

namespace fzgx::render::gx {
namespace {

constexpr float tau = 6.28318530718f;
struct V {
  float x, y, z;
  V operator+(V b) const { return {x + b.x, y + b.y, z + b.z}; }
  V operator-(V b) const { return {x - b.x, y - b.y, z - b.z}; }
  V operator*(float f) const { return {x * f, y * f, z * f}; }
};
constexpr V right{1, 0, 0}, up{0, 1, 0}, aft{0, 0, 1};
V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float length(V a) { return std::sqrt(dot(a, a)); }
V unit(V a) { return a * (1.f / std::max(0.00001f, length(a))); }
float sat(float v) { return std::clamp(v, 0.f, 1.f); }
V radial(float a) { return {std::sin(a), 0, std::cos(a)}; }
V transform(const Mtx m, V p, float w) {
  auto row = [&](int i) { return m[i][0] * p.x + m[i][1] * p.y + m[i][2] * p.z + m[i][3] * w; };
  return {row(0), row(1), row(2)};
}

void rgb(uint8_t* out, unsigned color) {
  out[0] = uint8_t(color >> 16);
  out[1] = uint8_t(color >> 8);
  out[2] = uint8_t(color);
}

struct Mesh : StaticMesh {
  GpuVertex& vertex(V p, unsigned color) {
    auto& v = vertices.emplace_back();
    v.pos[0] = p.x;
    v.pos[1] = p.y;
    v.pos[2] = p.z;
    rgb(v.col0, color);
    v.col0[3] = 255;
    v.mtx[9] = 3;
    return v;
  }
  void quad() {
    uint32_t i = uint32_t(vertices.size()) - 4;
    indices.insert(indices.end(), {i, i + 1, i + 2, i + 2, i + 1, i + 3});
  }
};

// The housing keeps one static set of CX material maps for the whole race.
TexId wear[3] = {};
bool has_wear_maps() { return wear[0] && wear[1] && wear[2]; }

// Private uniforms for both draws. No GX texgens, lights or blend modes leak
// to the race HUD. The translucent pass uses ONE, INVSRCALPHA for both smoke
// and additive light and never modifies depth or destination alpha.
void draw(const Mesh& mesh, const Mtx m, bool translucent, float pulse = 0.f) {
  if (mesh.indices.empty()) return;
  VertexUniforms vu = g.vu;
  PixelUniforms pu = cx_uniforms(1.f);
  vu.counts[2] = 1;
  vu.counts[3] = 0;
  std::memcpy(vu.posmtx, m, sizeof(Mtx));
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c) {
      int i = r * 3 + c;
      vu.nrmmtx[i / 4][i % 4] = m[r][c];
    }
  for (int i = 0; i < 3; ++i) {
    pu.regs[1][i] = 0;
    pu.regs[2][i] = 255;
    vu.mat[0][i] = 0.19f + pulse;
    vu.mat[1][i] = (i == 0 ? 0.17f : 0.006f) * pulse;
  }
  vu.mat[0][3] = 1;
  pu.regs[1][3] = 0;
  pu.fog_info[0] = 0;
  pu.efb[2] = translucent ? 513.f : 1.f;
  DrawCall dc;
  dc.vu = &vu;
  dc.vu_version = ++g.vu_version;
  dc.pu = &pu;
  dc.pu_version = ++g.pu_version;
  dc.vertices = mesh.vertices.data();
  dc.vertex_count = uint32_t(mesh.vertices.size());
  dc.indices = mesh.indices.data();
  dc.index_count = uint32_t(mesh.indices.size());
  dc.buf = mesh.buffer;
  dc.buf_first_index = dc.vertex_count * (sizeof(GpuVertex) / sizeof(uint32_t));
  dc.rs.efb_alpha = g.pixel_fmt == GX_PF_RGBA6_Z24;
  dc.rs.alpha_update = false;
  dc.rs.z_func = GX_LEQUAL;
  if (translucent) {
    dc.rs.z_update = false;
    dc.rs.blend_type = GX_BM_BLEND;
    dc.rs.blend_src = GX_BL_ONE;
    dc.rs.blend_dst = GX_BL_INVSRCALPHA;
    dc.tex[0] = weather_map();
    dc.samp[0].wrap_s = dc.samp[0].wrap_t = GX_REPEAT;
    dc.samp[0].min_filter = GX_LIN_MIP_LIN;
    dc.samp[0].max_lod = kLodNoClamp;
  } else if (has_wear_maps()) {
    pu.efb[2] = 15;  // CX + colour, tangent normal and occlusion/roughness/metallic
    for (int i = 0; i < 3; ++i) {
      dc.tex[i] = wear[i];
      dc.samp[i].wrap_s = GX_REPEAT;
      dc.samp[i].min_filter = GX_LIN_MIP_LIN;
      dc.samp[i].max_lod = 4;  // stay within each material's gutter
      dc.samp[i].max_aniso = 2;
    }
  }
  stats_mut().draws++;
  submit_draw(backend(), dc);
  ++g.vu_version;
  ++g.pu_version;
}

struct Finish {
  unsigned base;
  float metal, rough;
  unsigned light = 0;
  float spill = 0;
  int strip = -1;
};
constexpr Finish red{0xb41720, .58f, .26f, 0, 0, 0}, iron{0x313644, .80f, .37f, 0, 0, 1};
constexpr Finish silver{0xb3bec9, .84f, .22f, 0, 0, 2}, gold{0xf6a51a, .48f, .33f, 0, 0, 3};
constexpr Finish rubber{0x0d0e16, .05f, .75f}, glass{0x37040a, .28f, .12f, 0xff0a01};

// Independent seeds keep the finish and fragment trajectories identical
// across views without consuming random numbers from the race.
struct Sequence {
  uint32_t state;
  float next() {
    state = state * 1664525u + 1013904223u;
    return float(state >> 8) * (1.f / 16777216.f);
  }
  float signed_value() { return next() * 2.f - 1.f; }
};

// Unwrap the exposed finishes into four strips. The gutters continue the
// chipped lips beyond the UV bounds, leaving a neutral row for glass and rubber.
constexpr int atlasHeight = 256, pitch = 56, margin = 12, clampCount = 12;
void weather_housing(Backend& be) {
  constexpr int width = 512, height = atlasHeight;
  Sequence random{0xa23c9b17};
  std::vector<uint8_t> color(width * height * 4, 255), normal(color), orm(color);
  std::vector<float> noise(width * height), cuts(width * height), relief(width * height);
  for (float& n : noise) n = random.next();
  auto index = [](int x, int y) { return (y & (height - 1)) * width + (x & (width - 1)); };
  auto sample = [&](int x, int y, int step) {
    int u = x / step, v = y / step;
    float t = float(x % step) / step;
    auto row = [&](int j) { return std::lerp(noise[index(u, j)], noise[index((u + 1) % (width / step), j)], t); };
    return std::lerp(row(v), row(v + 1), float(y % step) / step);
  };
  // A glancing scrape leaves a few parallel grooves of unequal depth.
  auto scrape = [&](int x, int y, int len, float slope, float depth) {
    for (int k = 0; k < len; ++k) {
      float at = y + slope * k + .32f * random.signed_value();
      float taper = std::min({1.f, k * .32f, (len - k) * .19f});
      for (int j = int(at) - 2; j <= int(at) + 2; ++j) {
        float& cut = cuts[index(x + k, j)];
        cut = std::max(cut, taper * sat(depth - std::abs(at - j) * .76f));
      }
    }
  };
  for (int i = 0; i < 110; ++i) {
    int x = int(random.next() * width), y = int(random.next() * pitch * 4);
    float slope = .72f * random.signed_value();
    int len = 6 + int(35 * random.next());
    scrape(x, y, len, slope, 1.05f);
    if (i % 3 == 0) scrape(x + 4, y + 3, len / 2, slope, .84f);
  }
  // Distinct marks on the two sides of the crown facing the chase camera.
  scrape(202, 15, 41, .47f, 1.84f);
  scrape(213, 25, 23, .42f, 1.14f);
  scrape(284, 42, 18, -.26f, 1.45f);
  auto byte = [](float f) { return uint8_t(sat(f) * 255 + .5f); };
  for (Finish mat : {red, iron, silver, gold}) {
    for (int j = 0; j < pitch; ++j)
      for (int x = 0; x < width; ++x) {
        int y = mat.strip * pitch + j, i = index(x, y);
        float edge = sat(1.f - (std::min(j, pitch - 1 - j) - margin) / 8.f);
        float grain = noise[i] - .5f;
        float stain = .56f * sample(x, y, 16) + .29f * sample(x, y, 4) + .15f * noise[i];
        float chip = sat((stain + .32f * edge - .90f) * 12.f);
        float bare = std::max(chip, cuts[i]);
        // Darken the sheltered pockets at the foot of each retaining clip.
        float pocket = 0.f;
        if (mat.strip == red.strip) {
          float sector = float(x * clampCount) / width;
          float distance = std::abs(sector - std::floor(sector) - .5f);
          pocket = .78f * sat(1.f - distance * 3.6f) * sat(1.f - (j - margin) * .079f);
        }
        float dirt = sat((.55f - stain) * 1.6f + .32f * edge + pocket) * (1.f - bare);
        float abrasion = sat(.32f * edge + .09f * grain + .95f * bare);
        uint8_t* pixel = &color[i * 4];
        rgb(pixel, mat.base);
        for (int c = 0; c < 3; ++c) {
          float paint = pixel[c] / 255.f * (1.04f - .31f * dirt + .06f * grain);
          pixel[c] = byte(std::lerp(paint, .78f + .035f * c + .18f * grain, bare));
        }
        orm[i * 4] = byte(1.f - .56f * dirt);
        orm[i * 4 + 1] = byte(std::lerp(mat.rough + .40f * dirt + .12f * grain, .24f, abrasion));
        orm[i * 4 + 2] = byte(std::lerp(mat.metal * (1.f - .62f * dirt), .91f, bare));
        relief[i] = .045f * grain + .08f * stain - .24f * chip - .38f * cuts[i];
      }
  }
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x) {
      V n = unit(
          {relief[index(x - 1, y)] - relief[index(x + 1, y)], relief[index(x, y - 1)] - relief[index(x, y + 1)], 1});
      int i = index(x, y) * 4;
      normal[i] = byte(.5f + .5f * n.x);
      normal[i + 1] = byte(.5f + .5f * n.y);
      normal[i + 2] = byte(.5f + .5f * n.z);
    }
  wear[0] = upload_mips(be, width, height, color.data());
  wear[1] = upload_mips(be, width, height, normal.data());
  wear[2] = upload_mips(be, width, height, orm.data());
}

struct Housing : Mesh {
  void point(V p, V n, Finish mat, V tangent, V bitangent, float s, float t) {
    bool worn = mat.strip >= 0 && has_wear_maps();
    auto& v = vertex(p, worn ? 0xffffff : mat.base);
    v.nrm[0] = n.x;
    v.nrm[1] = n.y;
    v.nrm[2] = n.z;
    v.tan[0] = tangent.x;
    v.tan[1] = tangent.y;
    v.tan[2] = tangent.z;
    v.bin[0] = bitangent.x;
    v.bin[1] = bitangent.y;
    v.bin[2] = bitangent.z;
    v.tex[0][0] = worn ? s : 0.f;
    v.tex[0][1] = worn ? (mat.strip * pitch + margin + t * (pitch - 2 * margin)) / atlasHeight : .94f;
    v.tex[1][0] = worn ? 1.f : mat.metal;
    v.tex[1][1] = worn ? 1.f : mat.rough;
    v.tex[2][0] = worn ? .16f : .35f;
    v.tex[2][1] = worn ? 1.f : 0.f;
    rgb(v.col1, mat.light);
    v.tex[3][0] = mat.light ? 1.f : 0.f;
    v.tex[3][1] = mat.spill;
  }
  // A pair of rings with shared radial normals for each machined bevel.
  void band(float y, float r, float y2, float r2, Finish mat, int count = 40) {
    for (int i = 0; i < count; ++i) {
      for (int j = i; j <= i + 1; ++j) {
        V dir = radial(tau * j / count);
        V n = unit(dir * (y2 - y) + up * (r - r2));
        V tangent = cross(up, dir), bitangent = cross(n, tangent);
        float s = float(j) / count + .5f + (y - .55f) * 1.37f;
        point(dir * r + up * y, n, mat, tangent, bitangent, s, 0);
        point(dir * r2 + up * y2, n, mat, tangent, bitangent, s, 1);
      }
      quad();
    }
  }
  void box(V p, V x, V y, V z, Finish mat) {
    for (int i = 0; i < 3; ++i) {
      for (float sign : {-1.f, 1.f}) {
        V n = unit(z) * sign;
        float offset = .5f + p.x * .72f + p.z * .41f + p.y * .15f;
        for (int j = 0; j < 4; ++j) {
          float u = j & 1 ? 1.f : -1.f, v = j & 2 ? 1.f : -1.f;
          point(p + z * sign + x * u + y * v, n, mat, unit(x), unit(y), offset + u * length(x) * .36f, .5f + v * .5f);
        }
        quad();
      }
      std::swap(x, y);
      std::swap(y, z);
    }
  }
};

Housing bomb;
void assemble() {
  weather_housing(*backend());
  // Locking collar, recessed heat sink, armour, illuminated seam and crown.
  bomb.band(-.22f, .44f, -.08f, .50f, rubber);
  bomb.band(-.08f, .50f, -.03f, .52f, silver);
  bomb.band(-.03f, .52f, .025f, .52f, red);
  bomb.band(.025f, .52f, .06f, .46f, iron);
  bomb.band(.06f, .46f, .46f, .46f, rubber);
  for (int i = 0; i < 4; ++i) bomb.band(.09f + i * .055f, .483f, .12f + i * .055f, .479f, iron);
  bomb.band(.29f, .49f, .335f, .52f, silver);
  bomb.band(.335f, .52f, .39f, .52f, iron);
  bomb.band(.39f, .52f, .40f, .49f, rubber);
  bomb.band(.40f, .49f, .432f, .49f, glass);
  bomb.band(.432f, .49f, .45f, .52f, silver);
  bomb.band(.45f, .52f, .55f, .49f, iron);
  bomb.band(.55f, .49f, .64f, .35f, red);
  bomb.band(.64f, .35f, .655f, .29f, silver);
  bomb.band(.655f, .29f, .69f, .29f, {0x242631, .71f, .21f, 0, 0.65f});
  bomb.band(.69f, .29f, .69f, .23f, silver);
  for (int i = 0; i < 6; ++i) {
    float a = i * tau / 24, b = (i + 1) * tau / 24;
    bomb.band(.69f + .116f * std::sin(a), .23f * std::cos(a), .69f + .116f * std::sin(b), .23f * std::cos(b),
              {0x661016, .35f, .12f, i < 3 ? 0xef0802u : 0xff4738u});
  }
  for (int i = 0; i < clampCount; ++i) {
    float a = (i + .5f) * tau / clampCount;
    V z = radial(a), x = cross(up, z);
    bomb.box(z * .464f + up * .51f, x * .032f, up * .079f, z * .046f, silver);
    if (i == 0 || i == clampCount - 1) continue;
    bomb.box(z * .475f + up * .185f, x * .082f, up * .185f, z * .062f, iron);
    bomb.box(z * .544f + up * .22f, x * .052f, up * .121f, z * .015f, i % 3 ? red : gold);
    bomb.box(z * .56f + up * .095f, x * .031f, up * .03f, z * .012f, silver);
  }
  for (float s : {-1.f, 1.f}) {
    // Swept signal aerials, insulated feet and marker lights.
    V foot{s * .35f, .60f, -.08f}, axis{s * .121f, .277f, -.045f};
    bomb.box(foot, right * .054f, up * .09f, aft * .054f, iron);
    bomb.box(foot + axis, right * .012f, axis, aft * .012f, silver);
    bomb.box(foot + axis * 2, right * .022f, up * .032f, aft * .022f, glass);
    V z = unit(V{s, .36f, .25f});
    V x = unit(cross(up, z)), y = cross(z, x);
    bomb.box(z * .575f - up * .16f, x * .133f, y * .086f, z * .13f, red);
    for (float k : {-.06f, .06f}) bomb.box(z * .59f - up * .16f + x * k, x * .023f, y * .091f, z * .118f, gold);
  }
  // Three digits on the rear-facing, tilted instrument. The panel and
  // its four retainers are static. Only the active segments change.
  V p{0, .226f, .482f}, y{0, .966f, -.259f}, z{0, .259f, .966f};
  bomb.box(p, right * .377f, y * .184f, z * .074f, silver);
  bomb.box(p + z * .051f, right * .365f, y * .17f, z * .04f, iron);
  bomb.box(p + z * .09f, right * .303f, y * .141f, z * .008f, rubber);
  for (float x : {-.337f, .337f})
    for (float h : {-.114f, .114f})
      bomb.box(p + z * .093f + right * x + y * h, right * .013f, y * .013f, z * .008f, silver);
  bomb.upload(*backend());
}

enum Layer { Solid, Halo, Cloud, Spark, Floor, Reflection };
struct Plume : Mesh {
  void patch(V p, V x, V y, Layer layer, unsigned color, float alpha, float heat = 0, float seed = 0, float t = 0) {
    if (alpha <= 0.f) return;
    for (int i = 0; i < 4; ++i) {
      float u = i & 1 ? 1.f : -1.f, v = i & 2 ? 1.f : -1.f;
      auto& vert = vertex(p + x * u + y * v, color);
      vert.col0[3] = uint8_t(255.f * sat(alpha) + .5f);
      vert.tex[0][0] = u;
      vert.tex[0][1] = v;
      vert.tex[1][0] = heat;
      vert.tex[1][1] = seed;
      vert.tex[2][0] = float(layer);
      vert.tex[2][1] = t;
    }
    quad();
  }
};

void readout(Plume& fx, int value, bool alarm, float pulse) {
  constexpr unsigned bits[] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
  V y{0, .966f, -.259f}, z{0, .259f, .966f}, p = V{0, .226f, .482f} + z * .101f;
  unsigned light = alarm ? 0xff6734 : 0xffcb4a;
  for (int i = 0; i < 3; ++i, value /= 10) {
    V at = p + right * (.18f * (1 - i) + (alarm && i == 2 ? -.018f : .0f));
    for (int j = 0; j < 7; ++j) {
      bool bar = j % 3 == 0;
      float x = bar ? 0.f : j < 3 ? .054f : -.054f;
      float h = bar ? (j == 0 ? .096f : j == 3 ? -.096f : 0.f) : (j == 1 || j == 5 ? .048f : -.048f);
      bool on = bits[value % 10] & (1 << j);
      fx.patch(at + right * x + y * h, right * (bar ? .052f : .016f), y * (bar ? .015f : .04f), Solid,
               on ? light : 0x301818, 1);
    }
  }
  if (alarm) fx.patch(p - right * .098f - y * .093f, right * .015f, y * .015f, Solid, light, 1);
  fx.patch(p + z * .002f, right * .34f, y * .185f, Halo, light, .12f + .21f * pulse);
  fx.patch(up * .795f + aft * .15f, right * .62f, up * .56f, Halo, 0xff1406, .23f + .62f * pulse);
}
}  // namespace

void release_story_bomb(Backend* be) {
  if (bomb.buffer && be) be->destroy_static_buffer(bomb.buffer);
  for (auto& tex : wear) {
    if (tex && be) be->destroy_texture(tex);
    tex = 0;
  }
  bomb = {};
}
}  // namespace fzgx::render::gx

using namespace fzgx::render;
using namespace fzgx::render::gx;

extern "C" void GXPortDrawStoryBomb(const Mtx mount, u32 frame, s32 minimum_speed, s32 remaining) {
  flush();
  StageScope scope(Stage::Draws);
  if (bomb.indices.empty()) assemble();
  bool alarm = remaining >= 0;
  // Match the accelerating sequence of beeps in the mission script.
  u32 period = !alarm ? 30 : remaining > 120 ? 15 : remaining > 60 ? 10 : 6;
  u32 ticks = alarm ? u32(180 - remaining) : frame;
  float pulse = std::exp2(-6.f * float(ticks % period) / period);
  draw(bomb, mount, false, pulse);
  Plume fx;
  int value = alarm ? (remaining * 100 + 59) / 60 : minimum_speed;
  readout(fx, std::clamp(value, 0, 999), alarm, pulse);
  draw(fx, mount, true);
}

namespace {
struct Ball {
  V pos;
  float radius, angle, opacity, heat, seed, age;
};

void cloud(Plume& fx, float age, V normal, V side, V forward, V drift, uint32_t seed, V centre, float wetHeight) {
  Sequence random{seed + 0xb100e34u};
  Ball balls[22];
  int count = 0;
  // The secondary bursts follow the wreck controller at five and ten
  // ticks. Smaller outer pockets cool faster than the central column.
  for (int i = 0; i < 22; ++i) {
    float a = i * 2.399963f;
    float radial = std::sqrt(random.next());
    float lift = random.next();
    float start = i < 8 ? 0.f : i < 16 ? 5.f : 10.f;
    float life = 57.f + random.next() * 29.f;
    float size = 1.16f + .96f * random.next();
    float angle = random.signed_value() * 2.f;
    float noise = random.next() * 7.f;
    float spin = random.signed_value() * .025f;
    float t = age - start;
    if (t < 0 || t >= life) continue;
    V ray = side * std::cos(a) + forward * std::sin(a);
    float expand = 1.f - std::exp(-.103f * (t + 1.f));
    V p = drift * (1.f - std::exp(-.21f * t)) + ray * (radial * 3.35f * expand);
    p = p + normal * (lift * (.22f + 2.6f * expand) + t * (.024f + .049f * lift));
    float radius = size * (.36f + expand + .012f * t);
    float opacity = sat((t + 1.f) * .43f) * sat((life - t) / 37.f);
    float heat = sat(1.35f - .034f * t - .32f * radial - .16f * lift);
    // Keep a finite section of the cloud visible if the camera is inside.
    float distance = -centre.z - p.z;
    if (distance < radius) {
      if (distance < -radius) continue;
      p.z -= radius - distance;
      opacity *= sat(.42f + distance / radius);
    }
    balls[count++] = {p, radius, angle + spin * t, opacity, heat, noise, t / 40.f};
  }
  // Project each hot pocket's mirror image onto the wet road. Stretch the
  // highlights along the sight line to approximate a rough, rain-wet surface.
  float plane = dot(normal, centre) - wetHeight;
  if (wetHeight > 0 && plane < -.1f) {
    V across = unit(cross(normal, centre));
    V along = cross(across, normal);
    for (int i = 0; i < count; ++i) {
      const auto& b = balls[i];
      if (b.heat <= 0) continue;
      V mirror = centre + b.pos - normal * (2.f * (dot(normal, b.pos) + wetHeight));
      float depth = dot(normal, mirror);
      if (depth >= plane) continue;
      V spot = mirror * (plane / depth) - centre + normal * .085f;
      size_t first = fx.vertices.size();
      fx.patch(spot, across * (b.radius * 1.12f), along * (b.radius * 2.9f), Reflection,
               b.heat > .75f ? 0xffad39 : 0xff4a0d, .16f * b.heat * b.opacity);
      for (size_t j = first; j < fx.vertices.size(); ++j) {
        auto& v = fx.vertices[j];
        V pos{v.pos[0], v.pos[1], v.pos[2]};
        v.tex[1][0] = dot(side, pos);
        v.tex[1][1] = dot(forward, pos);
      }
    }
  }
  std::sort(balls, balls + count, [](const Ball& a, const Ball& b) { return a.pos.z < b.pos.z; });
  for (int i = 0; i < count; ++i) {
    const auto& b = balls[i];
    V axis = V{std::cos(b.angle), std::sin(b.angle), 0} * b.radius;
    fx.patch(b.pos, axis, cross(aft, axis), Cloud, 0xffffff, b.opacity, b.heat, b.seed, b.age);
  }
}

void fragments(Plume& fx, float t, V normal, V side, V forward, V velocity, uint32_t seed, float height) {
  Sequence random{0x34fd8b93u + seed};
  for (int i = 0; i < 144; ++i) {
    float a = random.next() * tau;
    float speed = .19f + random.next() * .56f;
    float lift = .04f + random.next() * .54f;
    float phase = random.next() * tau;
    bool shard = i < 22;
    float mass = shard ? .27f : .07f;
    float size = random.next();
    float lifetime = (shard ? 42.f : 16.f) + 32.f * random.next();
    if (t > lifetime) continue;
    V ray = side * std::cos(a) + forward * std::sin(a);
    V impulse = ray * speed + velocity * mass;
    auto trajectory = [&](float k) {
      // Drag in the tangent plane and a single, lossy ground bounce.
      float h = lift * k - .013f * k * k;
      if (height > 0 && h < -height) {
        float impact = (lift + std::sqrt(lift * lift + .052f * height)) / .026f;
        float dt = k - impact;
        h = -height + dt * (.36f * (.026f * impact - lift) - .013f * dt);
      }
      return impulse * ((1.f - std::exp(-.054f * k)) / .054f) + normal * h;
    };
    V p = trajectory(t);
    float fade = sat((lifetime - t) / 13.f);
    if (shard) {
      // Two bent faces catch the flash at different times as the panel turns.
      float rot = phase + t * (.15f + .31f * size);
      V x = unit(cross(ray, normal)) * (.065f + .16f * size);
      V y = (normal * std::cos(rot) + ray * std::sin(rot)) * (.045f + .14f * size);
      float heat = sat(1.12f - .027f * t) * fade;
      fx.patch(p, x, y, Solid, i % 3 ? 0x242734 : 0x445589, fade);
      fx.patch(p + y, x, cross(unit(x), y) * .38f, Solid, 0x93939a, fade);
      fx.patch(p - y, x, y * .16f, Halo, 0xff8423, heat);
    } else {
      V trail = (p - trajectory(std::max(0.f, t - 1.6f))) * .5f;
      V w = unit(cross(aft, trail)) * (.029f + .044f * size);
      if (length(trail) > .005f) fx.patch(p - trail, trail, w, Spark, i % 4 ? 0xff7d1b : 0xffcd6c, fade);
      float r = .10f + .095f * size;
      fx.patch(p, right * r, up * r, Halo, 0xff7016, .72f * fade);
    }
  }
}
}  // namespace

extern "C" void GXPortDrawDestruction(const Mtx view, const GXPortBlast* blast, u32 seed) {
  if (!blast->age) return;
  const Vec& origin = blast->origin;
  const Vec& axis = blast->up;
  const Vec& velocity = blast->velocity;
  V centre = transform(view, {origin.x, origin.y, origin.z}, 1.f);
  if (centre.z > 9.f || centre.z < -600.f) return;
  V n = unit(transform(view, {axis.x, axis.y, axis.z}, 0.f));
  V worldX = transform(view, {1, 0, 0}, 0.f);
  V side = cross(n, worldX);
  if (length(side) < .01f) side = cross(n, transform(view, {0, 0, 1}, 0.f));
  side = unit(side);
  V forward = cross(side, n);
  V speed = transform(view, {velocity.x, velocity.y, velocity.z}, 0.f);
  speed = speed * std::min(1.f, 5.f / std::max(.01f, length(speed)));
  float t = float(blast->age - 1);
  float height = blast->ground_distance;
  if (height > 0) speed = speed - n * dot(n, speed);
  float heat = sat(1.f - t / 37.f);
  float radius = 2.f + 7.f * (1.f - std::exp(-.17f * t));
  Plume fx;
  fx.vertices.reserve(1500);
  fx.indices.reserve(2250);
  if (height > 0) fx.patch(n * (.085f - height), side * radius, forward * radius, Floor, 0xff6419, heat * .57f);
  cloud(fx, t, n, side, forward, speed * .54f, seed, centre, blast->wet ? height : 0.f);
  float z = std::min(centre.z + 1.6f, -1.f) - centre.z;
  V core = n * (.5f + .056f * t);
  core.z = z;
  fx.patch(core, right * 7.4f, up * 6.2f, Halo, 0xff5309, heat * .43f);
  fragments(fx, t + .6f, n, side, forward, speed, seed, height);
  float flash = std::exp(-.29f * t);
  fx.patch(core, right * 6.f, up * 4.5f, Halo, 0xffedb5, flash);
  fx.patch(core, right * 14.f, up * .55f, Halo, 0xffbf5b, flash);
  Mtx m = {{1, 0, 0, centre.x}, {0, 1, 0, centre.y}, {0, 0, 1, centre.z}};
  flush();
  StageScope scope(Stage::Draws);
  draw(fx, m, true);
}
