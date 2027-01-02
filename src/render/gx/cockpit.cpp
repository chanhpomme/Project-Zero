// Pilot instruments mounted just above the glass on the GX cockpit model.
// Projection and console slopes match tools/fzero_cx/cockpit_model.py.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <string_view>

#include "../render.h"
#include "gx_internal.h"

namespace fzgx::render {
namespace {
constexpr float kPi = 3.14159265f;
constexpr uint32_t green = 0x21ff48, white = 0xfff9f2;
constexpr float focal = 696.f;
enum Surface { Ink, Glow, Streak };
struct Point {
  float x, y;
};
struct Finish {
  uint32_t rgb;
  Surface surface;
  uint8_t alpha;
  Finish(uint32_t color, Surface material = Ink, int opacity = 255)
      : rgb(color), surface(material), alpha(static_cast<uint8_t>(opacity)) {}
};

struct Projector {
  std::vector<GpuVertex> verts;
  std::vector<uint32_t> indices;
  bool left = false;

  uint32_t vertex(Finish f) {
    auto index = static_cast<uint32_t>(verts.size());
    GpuVertex& v = verts.emplace_back();
    v.col0[0] = f.rgb >> 16;
    v.col0[1] = f.rgb >> 8;
    v.col0[2] = f.rgb;
    v.col0[3] = f.alpha;
    v.tex[2][0] = static_cast<float>(f.surface);
    return index;
  }

  uint32_t vertex(Point p, Finish f) {
    auto index = vertex(f);
    GpuVertex& v = verts[index];
    if (left) {
      p = {121 + p.x - p.y * 0.16f, 859 + p.y - p.x * (0.166f - p.y * 0.00029f)};
    }
    float d = 490 / (1 + 0.00055f * (p.y - 700) + 0.00047f * std::max(0.f, std::abs(p.x - 750) - 180));
    // Both raked panels sit behind the wheel, so its grips can occlude the edges.
    float depth = (d - 14) * 0.001f;
    v.pos[0] = (p.x - 750) * depth / focal;
    v.pos[1] = (524.5f - p.y) * depth / focal;
    v.pos[2] = -depth;
    return index;
  }

  void quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { indices.insert(indices.end(), {a, b, c, a, c, d}); }

  // Triangulate convex instrument shapes on the instrument glass.
  void plate(std::initializer_list<Point> pts, Finish f) {
    uint32_t start = static_cast<uint32_t>(verts.size());
    for (Point p : pts) {
      auto i = vertex(p, f);
      if (i >= start + 2) indices.insert(indices.end(), {start, i - 1, i});
    }
  }

  void lens(float x, float y, float rx, float ry, Finish f) {
    uint32_t a = static_cast<uint32_t>(verts.size());
    for (float dy : {-1.f, 1.f}) {
      for (float dx : {-1.f, 1.f}) {
        auto i = vertex({x + dx * rx, y + dy * ry}, f);
        verts[i].tex[0][0] = dx;
        verts[i].tex[0][1] = dy;
      }
    }
    quad(a, a + 1, a + 3, a + 2);
  }

  void line(Point a, Point b, float width, Finish f) {
    float x = b.x - a.x, y = b.y - a.y;
    float len = std::sqrt(x * x + y * y);
    if (len < 0.001f) return;
    float u = width * 0.5f / len;
    x *= u;
    y *= u;
    plate({{a.x - y, a.y + x}, {a.x + y, a.y - x}, {b.x + y, b.y - x}, {b.x - y, b.y + x}}, f);
  }

  void disc(float x, float y, float radius, Finish f, int sides = 20) {
    auto center = vertex({x, y}, f);
    for (int i = 0; i <= sides; ++i) {
      float a = i * (2 * kPi / sides), dx = std::cos(a), dy = std::sin(a);
      auto edge = vertex({x + radius * dx, y + radius * dy}, f);
      if (i) indices.insert(indices.end(), {center, edge - 1, edge});
    }
  }

  void label(std::string_view str, float x, float y, float width, float height);
  void digits(std::string_view str, float right, float y, float step, float h);
  void map(const GXPortCockpit& d);
  void hud(const GXPortCockpit& d);
  void boost_streaks(const GXPortCockpitBoost& boost, const VertexUniforms& view);
  void submit(VertexUniforms& view, bool additive = false);
};

// The labels use condensed, forward-slanted lettering. The numerals use seven
// separately bevelled segments, like the in-dash speed readout.
const char* glyph(char c) {
  switch (c) {
    case 'O':
      return "105061675818070110";
    case 'A':
      return "080210506268 0464";
    case 'B':
      return "08005061635404 5465675808";
    case 'D':
      return "08004062664808";
    case 'C':
      return "6150100107185867";
    case 'G':
      return "61501001071858676434";
    case 'R':
      return "08005061635404 2468";
    case 'E':
      return "60000868 0454";
    case 'H':
      return "0008 6068 0464";
    case 'I':
      return "3038";
    case 'K':
      return "0008 600568";
    case 'L':
      return "000868";
    case 'M':
      return "0800346068";
    case 'N':
      return "08006860";
    case 'P':
      return "08005061635404";
    case 'S':
      return "6050100103145465675808";
    case 'T':
      return "0060 3038";
    case '/':
      return "6008";
    default:
      return "";
  }
}

void Projector::label(std::string_view str, float x, float y, float width, float height) {
  float step = width / static_cast<float>(str.size()), w = height * 0.146f;
  for (char c : str) {
    const char* path = glyph(c);
    auto point = [&]() {
      float u = (*path++ - '0') / 6.0f, v = (*path++ - '0') / 8.0f;
      return Point{x + (0.12f + u * 0.72f) * step + (0.5f - v) * height * 0.23f, y + v * height};
    };
    while (*path) {
      Point a = point();
      while (*path && *path != ' ') {
        Point b = point();
        float dx = b.x - a.x, dy = b.y - a.y;
        float t = 0.36f * w / std::sqrt(dx * dx + dy * dy);
        line({a.x - dx * t, a.y - dy * t}, {b.x + dx * t, b.y + dy * t}, w, green);
        a = b;
      }
      if (*path) ++path;
    }
    x += step;
  }
}

void Projector::digits(std::string_view str, float right, float y, float step, float h) {
  constexpr unsigned bits[] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
  float x = right;
  // Right-align the units and thousandths even when the value gains a digit.
  for (auto it = str.rbegin(); it != str.rend(); ++it) {
    char c = *it;
    if (c == ':' || c == '.') {
      x -= step * 0.45f;
      disc(x + step * 0.16f, y + h * 0.91f, h * 0.077f, white, 8);
      if (c == ':') disc(x + step * 0.29f, y + h * 0.40f, h * 0.077f, white, 8);
      continue;
    }
    if (c == '/') {
      x -= step * 0.62f;
      line({x, y + h}, {x + step * 0.62f, y}, h * 0.11f, white);
      continue;
    }
    x -= step;
    if (c != '-' && (c < '0' || c > '9')) continue;
    unsigned segments = c == '-' ? 0x40 : bits[c - '0'];
    auto p = [&](float u, float v) -> Point { return {x + (u + 0.1f) * step + (0.5f - v) * h * 0.25f, y + v * h}; };
    for (int i = 0; i < 7; ++i) {
      if (!(segments & (1 << i))) continue;
      if (i % 3 == 0) {
        float v = i == 0 ? 0.055f : i == 3 ? 0.945f : 0.5f;
        plate({p(.090f, v), p(.155f, v - .055f), p(.60f, v - .055f), p(.665f, v), p(.60f, v + .055f),
               p(.155f, v + .055f)},
              white);
      } else {
        float u = i < 3 ? .689f : .066f, v = i == 1 || i == 5 ? .275f : .725f;
        plate({p(u, v - .211f), p(u + .073f, v - .145f), p(u + .073f, v + .145f), p(u, v + .211f),
               p(u - .073f, v + .145f), p(u - .073f, v - .145f)},
              white);
      }
    }
  }
}

void Projector::map(const GXPortCockpit& d) {
  if (!d.segment_count) return;
  float x0 = d.segments->x0, x1 = x0, z0 = d.segments->z0, z1 = z0;
  for (int i = 0; i < d.segment_count; ++i) {
    const auto& s = d.segments[i];
    x0 = std::min({x0, s.x0, s.x1});
    x1 = std::max({x1, s.x0, s.x1});
    z0 = std::min({z0, s.z0, s.z1});
    z1 = std::max({z1, s.z0, s.z1});
  }
  float k = std::min(190 / std::max(1.f, x1 - x0), 122 / std::max(1.f, z1 - z0));
  auto point = [&](float x, float z) -> Point {
    float u = std::clamp((x - (x0 + x1) * 0.5f) * k, -97.f, 97.f);
    float v = std::clamp((z - (z0 + z1) * 0.5f) * k, -62.f, 62.f);
    return {1270 + u + v * 0.36f, 888 + v + u * 0.14f};
  };
  for (int i = 0; i < d.segment_count; ++i) {
    const auto& s = d.segments[i];
    Point a = point(s.x0, s.z0), b = point(s.x1, s.z1);
    line(a, b, 3.2f, green);
    // Seal the joins of the short arcs without adding markers to the course.
    disc(a.x, a.y, 1.55f, green, 6);
    if (d.chapter == 5 && d.segment_count == 1) {
      // The escape tube is a straight line. Mark each tenth of the route.
      for (int j = 0; j <= 10; ++j) {
        float u = a.x + (b.x - a.x) * j / 10, v = a.y + (b.y - a.y) * j / 10;
        float w = j % 5 == 0 ? 14.f : 6.f;
        line({u - w, v - w * .14f}, {u + w, v + w * .14f}, 2, j == 10 ? white : green);
      }
    }
  }
  for (int i = 0; i < d.map_racer_count; ++i) {
    Point a = point(d.racers_on_map[i].x, d.racers_on_map[i].z);
    disc(a.x, a.y, 3.9f, 0x001024, 10);
    disc(a.x, a.y, 3.1f, white, 10);
  }
  Point p = point(d.player_x, d.player_z);
  float x = d.forward_x + 0.36f * d.forward_z, y = d.forward_z + 0.14f * d.forward_x;
  float norm = std::hypot(x, y);
  if (norm < 0.001f) return;
  x /= norm;
  y /= norm;
  auto arrow = [&](float size, Finish f) {
    plate({{p.x + size * x, p.y + size * y},
           {p.x - size * (.74f * x + .72f * y), p.y - size * (.74f * y - .72f * x)},
           {p.x - size * (.74f * x - .72f * y), p.y - size * (.74f * y + .72f * x)}},
          f);
  };
  lens(p.x, p.y, 25, 25, {0xffc900, Glow, 94});
  arrow(16, 0x171306);
  arrow(13, 0xffeb0e);
}

void Projector::hud(const GXPortCockpit& d) {
  verts.clear();
  indices.clear();
  char buf[32];
  left = false;
  std::snprintf(buf, sizeof buf, "%d", std::clamp(int(d.speed), 0, 9999));
  if (d.minimum_speed > 0) {
    // Same 300 km/h range as the mission gauge. Keep the warning in
    // sight next to the live speed, including on narrow displays.
    float reserve = std::clamp((d.speed - d.minimum_speed) / 300.f, 0.f, 1.f);
    bool alarm = d.bomb_frames >= 0 || reserve == 0;
    uint32_t color = alarm ? 0xff2411 : reserve < 0.34f ? 0xffb21b : green;
    lens(749, 608, 122, 21, {color, Glow, alarm ? 130 : 36});
    for (int side : {-1, 1}) {
      for (int i = 0; i < 6; ++i) {
        float y = 597.f + i * 4.f, x = 750 + side * (96 - std::abs(y - 607));
        line({x, y}, {x + side * 10.f, y}, 2.7f, alarm || reserve * 6 > 5 - i ? color : 0x273333);
      }
    }
  } else {
    lens(749, 608, 122, 21, {0x40b36a, Glow, 26});
  }
  // Centre the four-digit sweep and its units between the grips at full lock.
  digits(buf, 782, 594, 27.5f, 26.5f);
  label("KM/H", 788, 604, 39, 11);
  // Etched corner marks on the three glass faces. The marks share the same
  // perspective, depth test and head movement as the instrument readouts.
  auto corner = [&](Point a, Point b, Point c) {
    for (int i = 0; i < 2; ++i) {
      line(a, b, 1.5f, {green, Ink, 168});
      line(b, c, 1.5f, {green, Ink, 168});
      a.x = 1500 - a.x;
      b.x = 1500 - b.x;
      c.x = 1500 - c.x;
    }
  };
  corner({105, 864}, {117, 845}, {139, 841});
  corner({344, 808}, {363, 805}, {374, 815});
  corner({70, 944}, {64, 958}, {81, 978});
  corner({318, 950}, {337, 943}, {342, 923});
  corner({636, 607}, {653, 594}, {670, 594});
  corner({636, 614}, {648, 624}, {666, 624});
  map(d);

  left = true;
  if (d.rank > 0) {
    label("POS", 0, 0, 40, 15);
    std::snprintf(buf, sizeof buf, "%02d/%02d", d.rank, d.racers);
    digits(buf, 123, -5, 17, 22);
  } else if (d.chapter) {
    label("CHAPTER", 0, 0, 86, 15);
    std::snprintf(buf, sizeof buf, "%d", d.chapter);
    digits(buf, 119, -5, 17, 22);
  } else if (d.practice) {
    label("PRACTICE", 0, 0, 98, 15);
  } else {
    label("TIME ATTACK", 0, 0, 121, 15);
  }
  label("LAP", 151, 0, 39, 15);
  if (d.laps > 0)
    std::snprintf(buf, sizeof buf, "%d/%d", d.lap, d.laps);
  else
    std::snprintf(buf, sizeof buf, "%d", d.lap);
  digits(buf, 241, -5, 17, 22);
  float divider = d.practice ? 24 : 36;
  line({0, divider}, {241, divider}, 2, green);
  auto clock = [&](std::string_view name, float y, int m, int s, int ms, bool available = true) {
    label(name, 8, y, std::clamp(11.f * name.size(), 45.f, 96.f), 15);
    if (available) std::snprintf(buf, sizeof buf, "%02d:%02d.%03d", m, s, ms);
    digits(available ? buf : "--:--.---", 233, y - 2, 15, 18);
  };
  if (d.practice) {
    clock("TIME", 33, d.minutes, d.seconds, d.millis);
    clock("LAP TIME", 58, d.lap_minutes, d.lap_seconds, d.lap_millis);
    clock("BEST TIME", 83, d.best_minutes, d.best_seconds, d.best_millis, d.lap > 1);
    return;
  }
  if (d.gap_sign) {
    uint32_t colour = d.gap_sign < 0 ? 0x40ff8c : 0xff6945;
    line({84, 61}, {95, 61}, 2.4f, colour);
    if (d.gap_sign > 0) line({89.5f, 55.5f}, {89.5f, 66.5f}, 2.4f, colour);
  }
  if (d.minimum_speed > 0 && d.bomb_frames >= 0) {
    // The alarm stays latched even if the driver gets back above the limit.
    int cs = (d.bomb_frames * 100 + 59) / 60;
    line({0, divider}, {241, divider}, 3, 0xff3519);
    label("DETONATION", 8, 53, 114, 15);
    std::snprintf(buf, sizeof buf, "%d.%02d", cs / 100, cs % 100);
    digits(buf, 233, 48, 23, 23);
  } else {
    clock(d.gap_sign ? "GAP" : "TIME", 53, d.minutes, d.seconds, d.millis);
  }
  if (d.minimum_speed > 0) {
    label("MIN KM/H", 8, 83, 96, 15);
    std::snprintf(buf, sizeof buf, "%d", d.minimum_speed);
    digits(buf, 233, 81, 19, 20);
  } else {
    clock(d.last_lap ? "LAST LAP" : "LAP TIME", 83, d.lap_minutes, d.lap_seconds, d.lap_millis);
  }
}

// The eye sits inside the stream. Each ribbon travels down a curved lane
// from beyond the nose to the edge of the canopy. Its width and apparent
// speed grow with perspective. The depth test keeps the instruments clear.
void Projector::boost_streaks(const GXPortCockpitBoost& boost, const VertexUniforms& view) {
  verts.clear();
  indices.clear();
  const float fx = view.proj[0][0], fy = view.proj[0][2];
  auto ribbon = [&](Point dir, float bend, float head, float length, float width, Finish light) {
    const float tail = head - length;
    if (tail >= 1.24f || head <= 0.21f || light.alpha == 0) return;
    // Work in inverse depth so a lane that has passed the pilot can be
    // clipped without stretching the last part of its luminous tail.
    const float first = std::max(0.21f, tail), last = std::min(head, 1.24f);
    const float nx = -dir.y * fx / fy;
    const float ny = dir.x * fy / fx;
    const float inv = 1.f / std::sqrt(nx * nx + ny * ny);
    constexpr int steps = 7;
    for (int j = 0; j <= steps; ++j) {
      const float r = first + (last - first) * (float(j) / steps);
      const float depth = 1.f / r;
      const float u = (r - tail) / length;
      const float arc = bend * (r - 0.25f);
      const float appear = std::clamp((r - 0.21f) * 5.f, 0.f, 1.f);
      auto start = static_cast<uint32_t>(verts.size());
      for (float v : {-1.f, 1.f}) {
        GpuVertex& p = verts[vertex(light)];
        const float offset = arc + width * (0.32f + 0.68f * u) * v;
        p.pos[0] = dir.x / fx + offset * nx * inv;
        p.pos[1] = dir.y / fy + offset * ny * inv;
        p.pos[2] = -depth;
        p.tex[0][0] = u;
        p.tex[0][1] = v;
        p.col0[3] = static_cast<uint8_t>(light.alpha * appear);
      }
      if (j) quad(start - 2, start - 1, start + 1, start);
    }
  };

  // The leading wave restarts on a second plate hit. Paired, longer
  // filaments split around the nose and peel away past the side glass.
  if (boost.pulse > 0) {
    const float age = 1.f - boost.pulse;
    const float front = 0.20f + age * (0.94f + 1.94f * age);
    for (float side : {-1.f, 1.f}) {
      const int flash = int(255 * boost.power);
      ribbon({side, -0.21f}, -side * 0.16f, front, 0.59f, 0.129f, {0x24fbd6, Streak, flash});
      ribbon({side, 0.26f}, side * 0.29f, front * 0.89f, 0.54f, 0.093f, {0x42caff, Streak, flash});
      ribbon({0.77f * side, 1.f}, side * 0.21f, front * 0.82f, 0.49f, 0.072f, {0x51afff, Streak, flash});
    }
  }

  // Stagger the longer side trails so they pass the glass in succession,
  // without repeating the initial flash on a sustained boost.
  auto fract = [](float x) { return x - std::floor(x); };
  const int flow = int(194 * boost.power * std::clamp(1.0f - 2.0f * boost.pulse, 0.f, 1.f));
  if (flow) {
    for (float side : {-1.f, 1.f}) {
      const float phase = 0.63f * boost.travel + 0.055f * side;
      const float low = fract(phase);
      const float high = fract(phase + 0.5f);
      ribbon({side, -0.22f}, -side * 0.31f, 0.24f + low * (0.92f + 0.96f * low), 0.78f, 0.098f,
             {0x29ffe1, Streak, flow});
      ribbon({side, 0.16f}, side * 0.39f, 0.24f + high * (0.92f + 0.96f * high), 0.73f, 0.084f,
             {0x34beff, Streak, flow});
    }
  }

  // Small sparks use stable lane seeds and the game's distance clock.
  for (int i = 0; i < 56; ++i) {
    const float seed = i + 0.5f;
    const float side = i & 1 ? -1.f : 1.f;
    const float size = fract(seed * 0.754878f);
    const float lane = fract(seed * 0.569840f);
    const Point dir = i % 4 ? Point{side, 1.34f * lane - 0.60f} : Point{1.95f * lane - 0.97f, 1.f};
    const float t = fract(boost.travel * (0.74f + 0.65f * size) + seed * 0.381966f);
    const float head = 0.22f + t * (0.76f + 1.10f * t);
    const float length = (0.11f + 0.49f * size + 0.12f * boost.pulse) * std::min(head, 1.f);
    const float bend = 0.27f * (fract(seed * 0.317837f) - 0.5f);
    const float width = 0.012f + 0.050f * size * size;
    const int alpha = int((84 + 132 * size) * boost.power * (0.82f + 0.18f * boost.pulse));
    ribbon(dir, bend, head, length, width, {i % 3 ? 0x2dffdbu : 0x469cffu, Streak, alpha});
  }
}

void Projector::submit(VertexUniforms& vu, bool additive) {
  if (indices.empty()) return;
  using namespace gx;
  PixelUniforms pu{};
  pu.alpha_test[0] = pu.alpha_test[3] = GX_ALWAYS;
  pu.efb[2] = kInstrumentMaterial;
  DrawCall dc;
  dc.vertices = verts.data();
  dc.vertex_count = static_cast<uint32_t>(verts.size());
  dc.indices = indices.data();
  dc.index_count = static_cast<uint32_t>(indices.size());
  dc.vu = &vu;
  dc.pu = &pu;
  dc.vu_version = ++g.vu_version;
  dc.pu_version = ++g.pu_version;
  dc.rs.efb_alpha = g.pixel_fmt == GX_PF_RGBA6_Z24;
  dc.rs.z_enable = true;
  dc.rs.z_func = GX_LEQUAL;
  dc.rs.z_update = dc.rs.alpha_update = false;
  dc.rs.blend_type = GX_BM_BLEND;
  dc.rs.blend_src = GX_BL_SRCALPHA;
  dc.rs.blend_dst = additive ? GX_BL_ONE : GX_BL_INVSRCALPHA;
  stats_mut().draws++;
  submit_draw(backend(), dc);
  ++g.vu_version;
  ++g.pu_version;
}
}  // namespace

extern "C" void GXPortDrawCockpit(const GXPortCockpit* panel) {
  if (!GXPortCockpitEnabled() || !panel) return;
  gx::flush();
  gx::StageScope scope(Stage::Draws);
  VertexUniforms vu{};
  // Move the eye relative to the whole assembly, including the live readouts.
  // Near grips cross the instruments faster than the far lip of the canopy.
  // Leave room for both side displays on narrow monitors, even under braking.
  const float room = std::clamp((panel->aspect - 1.39f) * 5.f, 0.f, 1.f);
  vu.posmtx[0][3] = -(0.012f + 0.020f * room) * panel->lean;
  const float surge = (panel->surge < 0.f ? 0.014f : 0.006f + 0.004f * room) * panel->surge;
  // Bring the interior eye forward 97 mm and down 12 mm. This keeps the
  // near pillar ends outside the wider lens and the yoke below the speed readout.
  vu.posmtx[1][3] = 0.012f;
  vu.posmtx[2][3] = 0.097f + surge;
  for (int i = 0; i < 3; ++i) {
    vu.posmtx[i][i] = 1;
    vu.nrmmtx[i][0] = 1;
  }
  // Frame the interior in the lower third independently of the GX road
  // camera. Shift the lens centre to 67% of screen height, keeping the
  // same scale on both axes for the wheel, live displays and glass.
  vu.proj[0][2] = (focal / 524.5f) * 0.53f;
  vu.proj[0][0] = vu.proj[0][2] / panel->aspect;
  vu.proj[0][3] = 0.34f;
  // Reserve the near 6% of the depth range for the cockpit. The 35 mm
  // near plane lets the dashboard, live instruments and yoke occlude each other.
  vu.proj[1][0] = 0.94f;
  vu.proj[1][1] = -0.06f * 0.035f;
  gx::draw_cockpit_model(*panel, vu);
  static Projector projector;
  projector.hud(*panel);
  projector.submit(vu);
  if (panel->boost_fx.power > 0) {
    // The ribbons radiate from the road's vanishing point in screen space.
    vu.posmtx[1][3] = 0.f;
    vu.posmtx[2][3] = surge;
    vu.proj[0][2] = focal / 524.5f;
    vu.proj[0][0] = vu.proj[0][2] / panel->aspect;
    vu.proj[0][3] = 0.f;
    projector.boost_streaks(panel->boost_fx, vu);
    projector.submit(vu, true);
  }
}
}  // namespace fzgx::render
