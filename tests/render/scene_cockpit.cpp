// Optional local mesh, no course assets. The lighting checks leave the
// lower half of the scene unchanged so they isolate reflected light.
void run_cockpit_scene(const char* path) {
  render::set_cockpit_view(true, path, true);
  check(GXPortCockpitEnabled(), "loaded cockpit");
  if (!GXPortCockpitEnabled()) return;
  ortho_2d();
  vtx_pos_clr_tex(false);
  color_only_tev();
  GXPortCockpit d{};
  d.shell_id = 6;
  d.aspect = 16.f / 9;
  d.scene_projection[0] = 1.5f / d.aspect;
  d.scene_projection[1] = 1.5f;
  d.light_dir[1] = 1;
  d.key_light = d.course_light = {180, 190, 210, 255};
  d.ambient = {92, 96, 100, 255};
  d.practice = 1;
  d.lap = 1;
  d.energy = 80;
  auto draw = [&](const char* name, int lamp, bool road = false) {
    begin_scene(name);
    GXSetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    constexpr GXColor on{255, 12, 4, 255}, off{10, 20, 30, 255};
    quad(0, 0, 160, 230, 0, lamp < 0 ? on : off);
    quad(480, 0, 640, 230, 0, lamp > 0 ? on : off);
    if (road) quad(232, 232, 408, 316, 0, {0, 240, 240, 255});
    GXPortDrawCockpit(&d);
    finish_frame();
  };
  // Allocate both capture textures before comparing their reuse.
  draw("cockpit_load", 0);
  draw("practice_first", 0);
  check(g_w == 640 && g_h == 480, "native test viewport");
  if (g_w != 640 || g_h != 480) return;
  const auto dark = g_img;
  auto same_frame = [](const std::vector<uint8_t>& reference) {
    if (g_img == reference) return true;
#if defined(__APPLE__)
    // macOS OpenGL can round the translucent windscreen either way, even
    // on the first frame of an unlit scene. Allow sparse one-step RGB
    // differences on the glass only. Keep the instruments and alpha exact.
    if (std::strcmp(render::backend_name(), "OpenGL") == 0 && g_img.size() == reference.size()) {
      size_t changes = 0;
      for (size_t i = 0; i < reference.size(); ++i) {
        if (reference[i] == g_img[i]) continue;
        // The lower lens centre puts the speedometer at row 325 and
        // leaves glass visible above the side rails down to row 360.
        const size_t x = i / 4 % 640, y = i / (640 * 4);
        if (y >= 360 || (y >= 320 && x >= 240 && x < 400)) return false;
        if (i % 4 == 3 || std::abs(reference[i] - g_img[i]) > 1) return false;
        if (++changes > reference.size() / 5000) return false;  // 0.02% of the frame
      }
      return true;
    }
#endif
    return false;
  };
  auto gain = [&](int start) {
    int total = 0;
    for (int y = 360; y < 470; y++)
      for (int x = start; x < start + 300; x++) {
        size_t p = (y * 640 + x) * 4;
        total += (g_img[p] - dark[p]) - (g_img[p + 2] - dark[p + 2]);
      }
    return total;
  };
  draw("course_left", -1);
  check(gain(10) > gain(330) + 33000, "left lamp lights left trim");
  draw("course_right", 1);
  check(gain(330) > gain(10) + 33000, "right lamp lights right trim");
  draw("course_dark", 0);
  check(same_frame(dark), "no previous frame light or dashboard feedback");
  draw("course_left_again", -1);
  draw("course_dark_after_left", 0);
  check(same_frame(dark), "left lamp leaves no residual light on the next frame");

  // Use the same lighting and control pose for every shell. Compare only
  // opaque wheel interiors, excluding the moving silhouette and glass.
  auto same_wheel = [&] {
    if (g_img.size() != dark.size()) return false;
    [[maybe_unused]] int rounded = 0;
    for (int y = 392; y < 440; ++y) {
      auto same_span = [&](int x, int w) {
        size_t pos = 4 * (y * 640 + x);
        for (size_t p = pos; p < pos + 4 * w; p += 4) {
          if (!std::memcmp(&g_img[p], &dark[p], 4)) continue;
#if defined(__APPLE__)
          // Both macOS drivers can round a highlight on the curved hub
          // by one RGB step. Keep the two-pixel limit and exact alpha.
          if (g_img[p+3] == dark[p+3] && ++rounded <= 2) {
            for (int i = 0; i < 3; ++i)
              if (std::abs(g_img[p+i] - dark[p+i]) > 1) return false;
            continue;
          }
#endif
          return false;
        }
        return true;
      };
      if (!same_span(246, 12) || !same_span(290, 60) || !same_span(382, 12)) return false;
    }
    return true;
  };
  const auto shells = std::filesystem::path(path).parent_path() / "cockpits";
  for (int id = 0; id < 66; ++id) {
    char name[32];
    std::snprintf(name, sizeof name, "%02d.cx", id);
    if (id != 6 && !std::filesystem::exists(shells / name)) continue;
    d.shell_id = id;
    std::vector<std::vector<uint8_t>> paints;
    for (int scheme = 0; scheme < (id < 41 ? 4 : 2); ++scheme) {
      d.variant = id < 41 ? scheme : 0;
      d.module_paint = scheme ? GXColor{240, 40, 100, 1} : GXColor{35, 185, 225, 1};
      std::snprintf(name, sizeof name, "cabin_%02d_%d", id, scheme);
      draw(name, 0);
      if (g_img.size() != dark.size()) return;
      check(same_wheel(), "hub and both grips are identical");
      if (id != 6) check(!same_frame(dark), "installed cockpit replaces default");
      for (const auto& paint : paints) {
        int changed = 0;
        for (size_t p = 300 * 640 * 4; p < g_img.size(); p += 4)
          changed += std::memcmp(&g_img[p], &paint[p], 3) != 0;
        check(changed > 100, "selected livery changes the shell");
      }
      paints.push_back(g_img);
    }
  }
  d.shell_id = 66;
  d.variant = 0;
  draw("cabin_fallback", 0);
  check(same_frame(dark), "unknown chassis retains the default cockpit");
  d.shell_id = 6;

  // The best lap should only affect the third row, including when swapping
  // the first lap placeholder for a time. Exclude the mirrored glass above.
  d.lap = 2;
  d.best_seconds = 42;
  d.best_millis = 819;
  draw("practice_second", 0);
  auto changed = [&](const std::vector<uint8_t>& before, int top, int bottom) {
    int count = 0;
    for (int y = top; y < bottom; y++)
      for (int x = 190; x < 226; x++) {
        size_t p = (y * 640 + x) * 4;
        count += std::abs(g_img[p] - before[p]) > 25;
      }
    return count;
  };
  check(changed(dark, 438, 454) > 30, "best time replaces dashes");
  const auto second = g_img;
  d.best_seconds = 37;
  d.best_millis = 102;
  draw("practice_improved", 0);
  check(changed(second, 438, 454) > 20, "best time updates");
  check(!changed(second, 417, 438), "current clocks stay independent");
  d.practice = 0;
  d.laps = 3;
  draw("time_attack", 0);
  const auto outside = g_img;
  d.best_seconds = 12;
  draw("time_attack_best", 0);
  check(same_frame(outside), "Practice row is absent in Time Attack");

  GXPortCourseSegment tunnel{0, 0, 0, -15502};
  d.chapter = 5;
  d.lap = d.laps = 1;
  d.forward_z = -1;
  d.segments = &tunnel;
  d.segment_count = 1;
  draw("story_tunnel", 0);
  const auto start = g_img;
  d.player_z = -8000;
  draw("story_tunnel_midpoint", 0);
  check(g_img != start, "pilot moves on a single-segment Story map");
  d.chapter = 6;
  d.bomb_frames = -1;
  d.speed = 775;
  d.minimum_speed = 700;
  draw("story_speed_normal", 0);
  const auto normal = g_img;
  d.minimum_speed = 800;
  draw("story_speed_very_hard", 0);
  check(changed(normal, 440, 454) > 5, "Story speed threshold follows the mission difficulty");
  int warning = 0;
  for (int y = 320; y < 356; ++y)
    for (int x = 225; x < 415; ++x) {
      size_t p = (y * 640 + x) * 4;
      warning += g_img[p] > normal[p] + 25;
    }
  check(warning > 10, "crossing the Story speed limit lights a red warning beside the speedometer");
  d.minimum_speed = 700;
  d.bomb_frames = 115;
  draw("story_bomb", 0);
  const auto armed = g_img;
  check(changed(normal, 418, 440) > 10, "detonation clock replaces elapsed time even above the threshold");
  d.bomb_frames = 6;
  draw("story_bomb_final", 0);
  check(changed(armed, 418, 440) > 5, "detonation clock follows the mission timer");
  check(!changed(armed, 440, 454), "countdown preserves the minimum speed");
  d.bomb_frames = 0;
  draw("story_bomb_zero", 0);
  check(changed(normal, 418, 440) > 10, "zero stays visible until the camera cuts");
  d.bomb_frames = -1;
  draw("story_bomb_reset", 0);
  check(same_frame(normal), "retry clears the alarm and restores the clock");

  // A road marking must remain visible from the horizon down to 65% of
  // the screen, even looking through a turn at either end of seat travel.
  d.chapter = 0;
  for (float aspect : {4.f / 3, 16.f / 9, 21.f / 9}) {
    d.aspect = aspect;
    d.scene_projection[0] = d.scene_projection[1] / aspect;
    for (float direction : {-1.f, 1.f}) {
      d.lean = d.surge = d.steer = d.pitch = direction;
      draw("cockpit_road_clearance", 0, true);
      bool visible = true;
      for (int y = 240; y <= 312; y += 4)
        for (int x = 244; x <= 396; x += 4) {
          size_t p = (y * 640 + x) * 4;
          visible &= g_img[p] < 60 && g_img[p+1] > 180 && g_img[p+2] > 180;
        }
      check(visible, "dashboard and wheel clear the road ahead");
    }
  }
}
