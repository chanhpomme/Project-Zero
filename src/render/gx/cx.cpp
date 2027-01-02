// Local CX01 exports (tools/fzero_cx/pack.py). The exterior uses GX model space,
// the cockpit uses the driver's view space. Each is uploaded once per renderer.
#include "gx_internal.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>

namespace fzgx::render {
namespace {

// CX01 is little endian, like all the port's supported hosts.
static_assert(std::endian::native == std::endian::little);
struct Vertex {
  float position[3], normal[3], tangent[4], uv[2];
  uint8_t tint[4], emission[4];
  float material[4];  // metallic, roughness, clear coat, normal scale
};
struct Group {
  uint32_t vertices, indices;
  int32_t images[3];  // colour, tangent-space normal, occlusion/roughness/metallic (-1 if absent)
  uint32_t flags;
};
static_assert(sizeof(Vertex) == 72 && sizeof(Group) == 24);
constexpr uint32_t kBlend = 1, kSteering = 2, kRepeat = 4;
constexpr uint32_t kStrafeLeft = 8, kStrafeRight = 16;

// Lip centres of the four Race Edition nozzles, GX model space (+Z aft).
constexpr float kJetX = 0.64685f, kJetY = 0.323f, kJetDy = 0.10774f, kJetZ = 1.82156f;

struct Batch : gx::StaticMesh {
  TexId textures[3] = {};
  uint32_t flags = 0;
};
struct Model {
  std::vector<TexId> images;
  std::vector<Batch> batches;

  bool loaded() const { return !batches.empty(); }
  void release() {
    for (auto& b : batches)
      if (b.buffer) gx::backend()->destroy_static_buffer(b.buffer);
    for (TexId id : images) gx::backend()->destroy_texture(id);
    batches.clear();
    images.clear();
  }
};
Model exterior, interior;
BlueFalconOptions falcon;
bool cockpit = false;
bool cockpit_boost = false;
bool recharge_sweep = false;
bool recharge_rings = false;

bool read_bytes(std::istream& in, void* dest, size_t bytes) {
  return bool(in.read(static_cast<char*>(dest), (std::streamsize)bytes));
}

}  // namespace

TexId gx::upload_mips(Backend& be, unsigned w, unsigned h, uint8_t* p) {
  const int levels = (int)std::bit_width(std::max(w, h));
  TexId tex = be.create_texture((int)w, (int)h, levels);
  if (!tex) return 0;
  // Box filter in place. The decoded level is no longer needed after upload_texture.
  for (int level = 0; level < levels; ++level) {
    be.upload_texture(tex, level, (int)w, (int)h, p);
    if (level + 1 == levels) break;
    const unsigned nw = std::max(1u, w / 2), nh = std::max(1u, h / 2);
    const unsigned dx = w > 1 ? 4 : 0, dy = h > 1 ? w * 4 : 0;
    for (unsigned y = 0; y < nh; ++y)
      for (unsigned x = 0; x < nw; ++x)
        for (unsigned c = 0; c < 4; ++c) {
          const auto* src = p + (2 * y * w + 2 * x) * 4 + c;
          p[(y * nw + x) * 4 + c] = (uint8_t)((src[0] + src[dx] + src[dy] + src[dx + dy] + 2) / 4);
        }
    w = nw;
    h = nh;
  }
  return tex;
}

namespace {
TexId load_image(Backend& be, std::istream& in, size_t& pixels_left, uint32_t image_bytes = 0) {
#if SDL_VERSION_ATLEAST(3, 4, 0)
  uint32_t size = image_bytes;
  if (!size && !read_bytes(in, &size, sizeof size)) return 0;
  if (size < 24 || size > 32 * 1024 * 1024) return 0;
  std::vector<uint8_t> bytes(size);
  if (!read_bytes(in, bytes.data(), size)) return 0;
  // Bound the PNG dimensions before the decoder allocates its output.
  auto dimension = [&](int offset) {
    uint32_t n;
    std::memcpy(&n, bytes.data() + offset, sizeof n);
    return SDL_Swap32BE(n);
  };
  uint32_t w = dimension(16), h = dimension(20);
  if (!w || !h || w > 4096 || h > 4096 || w * h > pixels_left) return 0;
  if (!image_bytes && (!std::has_single_bit(w) || !std::has_single_bit(h))) return 0;
  pixels_left -= w * h;
  using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
  Surface png(SDL_LoadPNG_IO(SDL_IOFromConstMem(bytes.data(), bytes.size()), true), SDL_DestroySurface);
  if (!png || png->w != (int)w || png->h != (int)h) return 0;
  Surface rgba(SDL_ConvertSurface(png.get(), SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
  if (!rgba || rgba->pitch != (int)w * 4) return 0;
  return gx::upload_mips(be, w, h, static_cast<uint8_t*>(rgba->pixels));
#else
  // Older SDL releases have no PNG decoder. Preserve the stock rendering path on those builds.
  return 0;
#endif
}

bool read_batch(std::istream& in, const std::vector<TexId>& images, Batch& b) {
  Group group;
  if (!read_bytes(in, &group, sizeof group) || !group.vertices || group.vertices > 100000 ||
      !group.indices || group.indices % 3 || group.indices > 300000 ||
      (group.flags & ~(kBlend | kSteering | kRepeat | kStrafeLeft | kStrafeRight)))
    return false;
  b.flags = group.flags;
  for (int i = 0; i < 3; ++i) {
    int index = group.images[i];
    if (index < -1 || index >= (int)images.size()) return false;
    if (index >= 0) b.textures[i] = images[index];
  }
  b.vertices.resize(group.vertices);
  for (auto& v : b.vertices) {
    Vertex a;
    if (!read_bytes(in, &a, sizeof a)) return false;
    for (int j = 0; j < 3; ++j) {
      const int s = (j + 1) % 3, t = (j + 2) % 3;
      v.pos[j] = a.position[j];
      v.nrm[j] = a.normal[j];
      v.tan[j] = a.tangent[j];
      v.bin[j] = (a.normal[s] * a.tangent[t] - a.normal[t] * a.tangent[s]) * a.tangent[3];
    }
    std::memcpy(v.col0, a.tint, 4);
    std::memcpy(v.col1, a.emission, 4);
    std::memcpy(v.tex[0], a.uv, sizeof a.uv);
    std::memcpy(&v.tex[1], a.material, sizeof a.material);
    // Two spare attributes: the emissive insert and the falloff of its light on nearby metal.
    // Compute once on upload. The tail lamps and the blue strips on the fins stay independent.
    const float x = std::abs(v.pos[0]) - kJetX, y = std::abs(v.pos[1] - kJetY) - kJetDy;
    const float z = v.pos[2] - kJetZ;
    const float r2 = x * x + y * y;
    if (r2 < 0.085f * 0.085f && std::abs(z) < 0.075f && a.emission[2] == 255)
      v.tex[3][0] = 1.0f;
    else if (z > -0.24f && z < 0.02f)
      v.tex[3][1] = std::exp(-55.0f * r2 - 60.0f * z * z);
    v.mtx[0] = b.flags & kStrafeLeft    ? GX_PNMTX2
               : b.flags & kStrafeRight ? GX_PNMTX3
               : b.flags & kSteering    ? GX_PNMTX1
                                        : GX_PNMTX0;
    v.mtx[9] = 3;
  }
  b.indices.resize(group.indices);
  return read_bytes(in, b.indices.data(), group.indices * sizeof(uint32_t)) &&
         *std::max_element(b.indices.begin(), b.indices.end()) < group.vertices;
}

bool read_model(Backend& be, std::ifstream& in, Model& model, const char* name) {
  char magic[4];
  uint32_t ni, nb;
  if (!read_bytes(in, magic, 4) || std::memcmp(magic, "CX01", 4) || !read_bytes(in, &ni, sizeof ni) ||
      !read_bytes(in, &nb, sizeof nb) || ni > 32 || !nb || nb > 64)
    return false;
  size_t pixels_left = 32 * 1024 * 1024;
  for (uint32_t i = 0; i < ni; ++i) {
    TexId tex = load_image(be, in, pixels_left);
    if (!tex) return false;
    model.images.push_back(tex);
  }
  model.batches.resize(nb);
  size_t triangles = 0;
  for (auto& b : model.batches) {
    if (!read_batch(in, model.images, b)) return false;
    triangles += b.indices.size() / 3;
  }
  if (in.peek() != EOF) return false;
  if (&model == &interior) {
    // The glass marks the start of the cockpit sequence. It is composited
    // once the live instrument readouts are available for the reflection.
    std::stable_partition(model.batches.begin(), model.batches.end(), [](const Batch& b) { return b.flags & kBlend; });
  }
  for (auto& b : model.batches) b.upload(be);
  std::printf("F-ZERO CX: loaded %s (%zu triangles, %zu textures, %zu batches)\n", name, triangles, model.images.size(),
              model.batches.size());
  return true;
}

void child_pose(VertexUniforms& vu, int parent, int child, const Mtx part) {
  for (int r = 0; r < 3; ++r) {
    const auto& m = vu.posmtx[parent + r];
    for (int c = 0; c < 4; ++c) {
      float x = m[0] * part[0][c] + m[1] * part[1][c] + m[2] * part[2][c];
      vu.posmtx[child + r][c] = c == 3 ? x + m[3] : x;
      if (c != 3) {
        const int offset = 3 * (child + r) + c;
        vu.nrmmtx[offset / 4][offset % 4] = x;
      }
    }
  }
}

void steering_pose(VertexUniforms& vu, const Mtx part) {
  // Distant models can lack a steering part. In that case use its exported rest pose.
  static constexpr Mtx rest = {{1, 0, 0, 0}, {0, 1, 0, 0.51f}, {0, 0, 1, -1.0575f}};
  child_pose(vu, GX_PNMTX0, GX_PNMTX1, part ? part : rest);
}

void paddle_pose(VertexUniforms& vu, bool right, float pull) {
  // Pin ends in cockpit_grips.py project from (634,760) and (634,852) at -32 mm.
  // Rotate about that pin in steering space before applying the driver's steering.
  const float side = right ? 1.0f : -1.0f;
  const float pin[] = {side * .05923003f, .01535627f, -.04338020f};
  const float x = side * .06022404f, y = .93048558f, z = -.36134424f;
  const float angle = -side * std::clamp(pull, 0.0f, 1.0f) * (17.0f * 3.14159265f / 180.0f);
  const float c = std::cos(angle), s = std::sin(angle), t = 1.0f - c;
  Mtx lever = {{c+t*x*x, t*x*y-s*z, t*x*z+s*y, 0},
               {t*y*x+s*z, c+t*y*y, t*y*z-s*x, 0},
               {t*z*x-s*y, t*z*y+s*x, c+t*z*z, 0}};
  for (int i = 0; i < 3; ++i) {
    const auto& r = lever[i];
    lever[i][3] = pin[i] - (r[0]*pin[0] + r[1]*pin[1] + r[2]*pin[2]);
  }
  child_pose(vu, GX_PNMTX1, right ? GX_PNMTX3 : GX_PNMTX2, lever);
}

// Only the simulation clock drives the light, reflected spill and plasma. The phase wraps on a
// whole number of cycles so there is no discontinuity during a long race.
struct Thrust {
  float phase, drive, boost;
  explicit Thrust(GXPortReactor r) {
    phase = (r.frame % 1024) * (6.2831853f * 55.0f / 1024.0f);
    drive = (1.0f - std::exp(-0.65f * std::max(0.0f, r.power))) * (0.97f + 0.03f * std::sin(phase)) * r.fade;
    boost = std::clamp(r.boost, 0.0f, 1.0f);
  }
};

}  // namespace

PixelUniforms gx::cx_uniforms(float alpha) {
  PixelUniforms pu = gx::g.pu;
  pu.misc[0] = pu.misc[1] = pu.misc[2] = 0;
  pu.alpha_test[0] = pu.alpha_test[3] = GX_ALWAYS;
  pu.alpha_test[2] = GX_AOP_AND;
  pu.efb[3] = alpha;
  return pu;
}

// Keep the CPU copy as well for the frame interpolation recorder and backends without static buffers.
void gx::StaticMesh::upload(Backend& be) {
  const size_t vb = vertices.size() * sizeof(GpuVertex), ib = indices.size() * sizeof(uint32_t);
  buffer = be.create_static_buffer(vb + ib);
  if (!buffer) return;
  auto* dest = static_cast<uint8_t*>(be.map_static_buffer(buffer));
  if (!dest) {
    be.destroy_static_buffer(buffer);
    buffer = 0;
    return;
  }
  std::memcpy(dest, vertices.data(), vb);
  std::memcpy(dest + vb, indices.data(), ib);
  be.finish_static_buffer(buffer);
}

void gx::release_blue_falcon() {
  falcon = {};
  cockpit = false;
  exterior.release();
  interior.release();
}

// Periodic relief shared by cloud banks, dust and rock strata. Build the
// eight noise octaves once instead of evaluating them for every sample.
static TexId relief_map(Backend& be, bool canyon) {
  constexpr int size = 1024, mask = size - 1;
  std::vector<float> height(size * size), fine(size * size);
  uint32_t seed = canyon ? 0x489e3225 : 0x85745a59;
  auto noise = [&] {
    seed = seed * 1664525u + 1013904223u;
    return float(seed >> 8) * (1.f / 16777216.f);
  };
  auto soften = [](float t) { return t * t * (3.f - 2.f * t); };
  float amplitude = 0.57f;
  for (int step = 128; step >= 1; step /= 2) {
    const int dim = size / step;
    std::vector<float> grid(dim * dim);
    for (float& sample : grid) sample = noise() - .5f;
    for (int y = 0; y < size; ++y) {
      int row = y / step, next = (row + 1) & (dim - 1);
      float v = soften(float(y % step) / step);
      auto column = [&](int x) { return grid[row * dim + x] * (1 - v) + grid[next * dim + x] * v; };
      for (int col = 0; col < dim; ++col) {
        float a = column(col), b = column((col + 1) & (dim - 1));
        for (int dx = 0; dx < step; ++dx) {
          float h = a + (b - a) * soften(float(dx) / step);
          int i = y * size + col * step + dx;
          height[i] += amplitude * h;
          if (step <= 16) fine[i] += amplitude * h;
        }
      }
    }
    amplitude *= .66f;
  }
  std::vector<uint8_t> pixels(size * size * 4);
  auto byte = [](float x) { return (uint8_t)(255.f * std::clamp(x, 0.f, 1.f) + .5f); };
  if (canyon) {
    // Break the height field along irregular fault lines. Pack the tangent
    // normal in RG, loose grain in B and larger-scale erosion in A. Linear
    // mip filtering then flattens distant normals instead of sparkling.
    // Fractures follow the boundaries between irregular cells. Warp with
    // periodic noise and vary their depth to leave some deposits unbroken.
    constexpr int cells = 8;
    float sites[cells][cells][2];
    for (auto& row : sites)
      for (auto& site : row)
        for (auto& coord : site) coord = .12f + noise() * .76f;
    for (int i = 0; i < size * size; ++i) {
      float stone = height[i] - .65f * fine[i];
      float x = float(i % size) * cells / size + .22f * stone;
      float y = float(i / size) * cells / size + .18f * height[(i + 317 * size) % (size * size)];
      int tx = int(std::floor(x)), ty = int(std::floor(y));
      float first = 8.f, second = 8.f;
      for (int v = ty - 1; v <= ty + 1; ++v) {
        for (int u = tx - 1; u <= tx + 1; ++u) {
          const auto& site = sites[v & (cells - 1)][u & (cells - 1)];
          float a = x - (u + site[0]), b = y - (v + site[1]);
          float dist = a * a + b * b;
          second = std::min(second, std::max(first, dist));
          first = std::min(first, dist);
        }
      }
      float seam = std::max(0.f, 1.f - (std::sqrt(second) - std::sqrt(first)) * 38.f);
      seam *= std::clamp(.65f - 1.8f * stone, 0.f, 1.f);
      float grit = std::clamp(.5f + 2.8f * fine[i] + .48f * (noise() - .5f), 0.f, 1.f);
      pixels[4 * i + 2] = byte(grit);
      pixels[4 * i + 3] = byte(.55f + .54f * stone - .68f * seam);
      fine[i] = 4.f * stone - .95f * seam + .63f * grit;
    }
    height.swap(fine);
    for (int y = 0; y < size; ++y) {
      for (int x = 0; x < size; ++x) {
        int i = y * size + x;
        auto h = [&](int u, int v) { return height[(v & mask) * size + (u & mask)]; };
        float u = h(x - 1, y) - h(x + 1, y), v = h(x, y - 1) - h(x, y + 1);
        float inv = .5f / std::sqrt(u * u + v * v + .17f);
        pixels[4 * i] = byte(.5f + u * inv);
        pixels[4 * i + 1] = byte(.5f + v * inv);
      }
    }
    return gx::upload_mips(be, size, size, pixels.data());
  }
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      int i = y * size + x;
      auto h = [&](int d) { return height[((y + d) & mask) * size + ((x + d / 2) & mask)]; };
      float relief = (h(2) - h(-2)) * 1.8f + (h(7) - h(-7)) * .8f + (h(22) - h(-22)) * .45f;
      uint8_t* dst = &pixels[i * 4];
      dst[0] = byte(.5f + height[i]);
      dst[1] = byte(.5f + 3.2f * fine[i]);
      dst[2] = byte(.5f + relief);
      dst[3] = byte((noise() - .997f) * 334.f);
    }
  }
  return gx::upload_mips(be, size, size, pixels.data());
}

TexId gx::create_weather_map(Backend& be) { return relief_map(be, false); }
TexId gx::create_canyon_map(Backend& be) { return relief_map(be, true); }

TexId gx::load_twist_image(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in || in.tellg() < 24 || in.tellg() > 32 * 1024 * 1024) return 0;
  const auto size = static_cast<uint32_t>(in.tellg());
  size_t pixels_left = 4096 * 2048;
  return in.seekg(0) ? load_image(*backend(), in, pixels_left, size) : 0;
}

static bool ensure_model(Model& model, const std::filesystem::path& path, const char* name) {
  if (model.loaded()) return true;
  if (!gx::backend()) return false;
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in || in.tellg() > 64 * 1024 * 1024 || !in.seekg(0)) return false;
  if (read_model(*gx::backend(), in, model, name)) return true;
  model.release();
  return false;
}

bool load_blue_falcon(const std::filesystem::path& path) {
  return ensure_model(exterior, path, "Blue Falcon 2026");
}

// Keep the buffers alive across live toggles for frame interpolation.
void set_cockpit_view(bool enabled, const std::filesystem::path& path, bool boost) {
  cockpit = enabled && ensure_model(interior, path, "Blue Falcon cockpit");
  cockpit_boost = cockpit && boost;
  if (enabled && !cockpit) std::fprintf(stderr, "F-ZERO CX: no cockpit mesh, keeping the GX camera cycle.\n");
}

void set_blue_falcon_options(BlueFalconOptions options) { falcon = options; }
void set_energy_recharge(bool sweep, bool rings) {
  recharge_sweep = sweep;
  recharge_rings = rings;
}

}  // namespace fzgx::render

using namespace fzgx::render;
using namespace fzgx::render::gx;

extern "C" GXBool GXPortBlueFalconReady() { return exterior.loaded(); }
extern "C" int GXPortCockpitEnabled() { return cockpit; }
extern "C" int GXPortCockpitBoostEnabled() { return cockpit_boost; }

extern "C" GXBool GXPortRechargeSweep() { return recharge_sweep; }
extern "C" GXBool GXPortRechargeRings() { return recharge_rings; }

extern "C" void GXPortRechargeParticle(GXPortRechargeLayer layer) {
  // Bits 5 and 6 select the recharge layer. Bit 0 selects CX shading.
  pu_set(g.pu.efb[2], layer == GX_PORT_RECHARGE_NONE ? 0.0f : float(1u | (unsigned(layer) << 5)));
}

extern "C" void GXPortRecharge(u8 phase, u8 fade) {
  vu_set(g.vu.counts[3], (uint32_t(fade) << 8) | phase);
}

extern "C" GXBool GXPortBlueFalconUsesExhaust(GXBool boosting) {
  return boosting ? falcon.boost : falcon.acceleration;
}

// Two depth-tested plumes and one shared lens halo per burner, in the same draw.
extern "C" void GXPortDrawBlueFalconExhaust(const Mtx body, f32 alpha, GXBool right, GXPortReactor reactor) {
  const auto [phase, drive, boost] = Thrust(reactor);
  if (!exterior.loaded() || drive <= 0.005f || alpha <= 0.0f) return;
  flush();
  StageScope scope(Stage::Draws);
  GpuVertex vertices[2 * 8 + 4] = {};
  uint32_t indices[2 * 36 + 6];
  constexpr uint32_t box[] = {0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1,
                              2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3};
  const float length = 0.10f + drive * (1.27f + 0.88f * boost);
  const float x = right ? kJetX : -kJetX;
  for (unsigned jet = 0; jet < 2; ++jet) {
    const float y = kJetY + (jet ? kJetDy : -kJetDy);
    for (unsigned i = 0; i < 8; ++i) {
      auto& v = vertices[jet * 8 + i];
      v.pos[0] = x + (i & 1 ? 0.27f : -0.27f);
      v.pos[1] = y + (i & 2 ? 0.27f : -0.27f);
      v.pos[2] = kJetZ + (i & 4 ? length + 0.1f : -0.08f);
      v.tex[0][0] = x;
      v.tex[0][1] = y;
      v.tex[1][0] = kJetZ;
      v.tex[1][1] = phase + 1.57f * jet + (right ? 3.14f : 0.0f);
      v.tex[2][0] = drive;
      v.tex[2][1] = boost;
      v.tex[3][0] = length;
    }
    for (unsigned i = 0; i < std::size(box); ++i) indices[jet * 36 + i] = jet * 8 + box[i];
  }
  // Move the widened flare down the jet on boost so the rear fairing doesn't
  // cut a hole between the two discs. Keep depth testing against the course.
  const float haloZ = kJetZ + 0.16f + 0.27f * std::max(0.0f, 2.0f * boost - 1.0f);
  for (unsigned i = 0; i < 4; ++i) {
    auto& v = vertices[16 + i];
    v.pos[0] = x;
    v.pos[1] = kJetY;
    v.pos[2] = haloZ;
    v.tex[0][0] = i & 1 ? 1.0f : -1.0f;
    v.tex[0][1] = i & 2 ? 1.0f : -1.0f;
    v.tex[1][1] = phase;
    v.tex[2][0] = drive;
    v.tex[2][1] = boost;
    v.tex[3][1] = 1.0f;
  }
  constexpr uint32_t halo[] = {16, 18, 19, 16, 19, 17};
  std::copy_n(halo, std::size(halo), indices + 2 * std::size(box));
  VertexUniforms vu = g.vu;
  PixelUniforms pu = cx_uniforms(alpha);
  std::memcpy(vu.posmtx, body, sizeof(Mtx));
  vu.counts[2] = 2;
  pu.efb[2] = 17;  // CX material + plasma
  pu.fog_info[0] = 0;
  DrawCall dc;
  dc.vu = &vu;
  dc.vu_version = ++g.vu_version;
  dc.pu = &pu;
  dc.pu_version = ++g.pu_version;
  dc.vertices = vertices;
  dc.vertex_count = std::size(vertices);
  dc.indices = indices;
  dc.index_count = std::size(indices);
  dc.rs.efb_alpha = g.pixel_fmt == GX_PF_RGBA6_Z24;
  dc.rs.alpha_update = false;
  dc.rs.z_func = GX_LEQUAL;
  dc.rs.z_update = false;
  dc.rs.cull = GX_CULL_BACK;
  dc.rs.blend_type = GX_BM_BLEND;
  dc.rs.blend_src = GX_BL_ONE;
  dc.rs.blend_dst = GX_BL_INVSRCALPHA;
  stats_mut().draws++;
  submit_draw(backend(), dc);
  ++g.vu_version;
  ++g.pu_version;
}

static void draw_falcon(VertexUniforms& vu, PixelUniforms& pu, float alpha, bool inside) {
  ++g.vu_version;
  const auto& model = inside ? interior : exterior;
  for (const auto& b : model.batches) {
    DrawCall dc;
    dc.vu = &vu;
    dc.vu_version = g.vu_version;
    dc.pu = &pu;
    dc.pu_version = ++g.pu_version;
    dc.vertices = b.vertices.data();
    dc.vertex_count = (uint32_t)b.vertices.size();
    dc.indices = b.indices.data();
    dc.index_count = (uint32_t)b.indices.size();
    dc.buf = b.buffer;
    dc.buf_first_index = dc.vertex_count * (sizeof(GpuVertex) / sizeof(uint32_t));
    dc.rs.efb_alpha = g.pixel_fmt == GX_PF_RGBA6_Z24;
    dc.rs.alpha_update = !inside && dc.rs.efb_alpha && g.alpha_update;
    dc.rs.dst_alpha = dc.rs.alpha_update && g.dst_alpha_enable;
    dc.rs.z_enable = inside || g.z_enable;
    dc.rs.z_func = inside ? GX_LEQUAL : g.z_func;
    dc.rs.z_update = (inside || g.z_update) && !(b.flags & kBlend);
    if ((b.flags & kBlend) || alpha < 1.0f) {
      dc.rs.blend_type = GX_BM_BLEND;
      dc.rs.blend_src = GX_BL_SRCALPHA;
      dc.rs.blend_dst = GX_BL_INVSRCALPHA;
    }
    unsigned flags = inside ? kCockpitMaterial : 1u;
    for (int i = 0; i < 3; ++i) {
      if (!b.textures[i]) continue;
      flags |= 2u << i;
      dc.tex[i] = b.textures[i];
      auto& s = dc.samp[i];
      s.wrap_s = s.wrap_t = b.flags & kRepeat ? GX_REPEAT : GX_CLAMP;
      s.min_filter = GX_LIN_MIP_LIN;
      s.max_lod = kLodNoClamp;
      s.max_aniso = 2;
    }
    pu.efb[2] = (float)flags;
    stats_mut().draws++;
    submit_draw(backend(), dc);
  }
  // The next ordinary draw must bind GX uniforms again, even if it changes no state.
  ++g.vu_version;
  ++g.pu_version;
}

extern "C" void GXPortDrawBlueFalcon(const Mtx steering, u8 variant, f32 alpha, GXColor mul, GXColor add,
                                     GXPortReactor reactor) {
  if (!exterior.loaded() || alpha <= 0.0f) return;
  flush();
  StageScope scope(Stage::Draws);
  // Private uniforms prevent the optional material path from changing any of the game's GX state.
  VertexUniforms vu = g.vu;
  PixelUniforms pu = cx_uniforms(alpha);
  steering_pose(vu, steering);
  vu.counts[2] = 1;
  const Thrust thrust(reactor);
  const float drive = thrust.drive, boost = thrust.boost;
  const float hot = drive * (1.0f + 0.7f * boost);
  vu.mat[0][0] = 0.025f + hot * (0.94f + boost);
  vu.mat[0][1] = 0.055f + hot;
  vu.mat[0][2] = 0.20f + hot;
  vu.mat[0][3] = 0.28f + 0.72f * drive;
  vu.mat[1][0] = hot * (0.005f + 0.063f * boost);
  vu.mat[1][1] = hot * 0.095f;
  vu.mat[1][2] = hot * 0.38f;
  pu.regs[1][0] = add.r;
  pu.regs[1][1] = add.g;
  pu.regs[1][2] = add.b;
  pu.regs[1][3] = variant;
  pu.regs[2][0] = mul.r;
  pu.regs[2][1] = mul.g;
  pu.regs[2][2] = mul.b;
  draw_falcon(vu, pu, alpha, false);
}

// Turn the yoke about the raked shaft from the GLB's steering pivot to the driver's eye.
// The dashboard and its three instrument screens remain on the stationary matrix.
void fzgx::render::gx::draw_cockpit_model(const GXPortCockpit& d, VertexUniforms& vu) {
  constexpr float forward = 0.312f, down = forward * (827.0f - 524.5f) / 696.0f;
  const float length = std::sqrt(down * down + forward * forward);
  const float y = down / length, z = forward / length;
  const float angle = -d.steer * (21.0f * 3.14159265f / 180.0f);
  const float c = std::cos(angle), s = std::sin(angle), t = 1.0f - c;
  // The column drops 8 mm on push and levels out on pull to clear the speed display.
  const float travel = -0.020f * d.pitch;
  const float lift = -d.pitch * (0.0045f + 0.0035f * d.pitch);
  Mtx part = {{c, -s * z, s * y, 0},
              {s * z, c + t * y * y, t * y * z, -down + lift},
              {-s * y, t * y * z, c + t * z * z, -forward + travel}};
  // Tilt the assembled wheel about the hub's horizontal axis so pitch stays vertical in a turn.
  const float tilt = -d.pitch * (9.0f * 3.14159265f / 180.0f);
  const float ct = std::cos(tilt), st = std::sin(tilt);
  for (int i = 0; i < 3; ++i) {
    const float up = part[1][i], back = part[2][i];
    part[1][i] = ct * up - st * back;
    part[2][i] = st * up + ct * back;
  }
  steering_pose(vu, part);
  paddle_pose(vu, false, d.paddle_left);
  paddle_pose(vu, true, d.paddle_right);
  vu.counts[2] = 3;
  // The vertex shader subtracts the view-space position. Use a distant key so
  // the venue's specular direction is effectively parallel across the wheel.
  for (int i = 0; i < 3; ++i) {
    vu.lights[0][3][i] = 1000.0f * d.light_dir[i];
  }
  vu.lights[0][0][0] = d.key_light.r / 255.0f;
  vu.lights[0][0][1] = d.key_light.g / 255.0f;
  vu.lights[0][0][2] = d.key_light.b / 255.0f;
  PixelUniforms pu = cx_uniforms(1);
  pu.fog_info[0] = 0;
  // Keep the spectrum while coasting or cooling down. A first-lap
  // dash plate still lights both gauges for the duration of its boost.
  pu.konst[0][0] = d.boost_unlocked || d.boosting;
  pu.konst[0][1] = d.twist_road;
  pu.konst[0][2] = d.variant;
  pu.konst[0][3] = d.enclosed_course;
  pu.konst[1][0] = pu.konst[1][1] = 0;  // populated when resolving the view
  pu.konst[1][2] = 0;  // mirrored instrument panel
  pu.konst[2][0] = d.ambient.r;
  pu.konst[2][1] = d.ambient.g;
  pu.konst[2][2] = d.ambient.b;
  pu.konst[2][3] = d.in_dark;
  // The lens of the cockpit itself is also a fallback for standalone previews.
  float fx = d.scene_projection[0] > 0 ? d.scene_projection[0] : vu.proj[0][0];
  float fy = d.scene_projection[1] > 0 ? d.scene_projection[1] : vu.proj[0][2];
  pu.texsize[5][0] = 0.5f * fx;
  pu.texsize[5][1] = -0.5f * fy;
  pu.texsize[5][2] = pu.texsize[5][3] = 0.5f;
  pu.regs[1][0] = d.boost_ready || d.boosting;
  // CX bypasses TEV. Carry the local light field in unused combiner rows
  // so recording and playback keep the sources belonging to this picture.
  std::memcpy(&pu.stage[1], d.verge, sizeof d.verge);
  std::memcpy(&pu.stage[11], d.rail_axis, sizeof d.rail_axis);
  pu.regs[1][3] = int(d.speed);
  pu.regs[2][0] = d.course_light.r;
  pu.regs[2][1] = d.course_light.g;
  pu.regs[2][2] = d.course_light.b;
  pu.regs[3][0] = int(1000 * d.steer);
  pu.regs[3][1] = int(100 * d.strafe);
  pu.regs[3][2] = d.nearby_left;
  pu.regs[3][3] = d.nearby_right;
  pu.regs[0][0] = int(1000 * d.boost_fx.power);
  pu.regs[0][1] = int(1000 * d.boost_fx.pulse);
  // Keep tenths of a percent for the continuous gauge and the wheel lamps.
  pu.regs[0][2] = int(std::round(10.0f * std::clamp(d.energy, 0.0f, 100.0f)));
  pu.regs[0][3] = d.pit ? 3 : d.boosting ? 2 : d.boost_ready ? 1 : 0;
  draw_falcon(vu, pu, 1, true);
}
