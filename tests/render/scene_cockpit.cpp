// Optional local mesh, no course assets. Leave the entire lower half of the
// scene unchanged. Only light reflected into the cabin can change those pixels.
void run_cockpit_scene(const char* path) {
  render::set_cockpit_view(true, path, true);
  check(GXPortCockpitEnabled(), "loaded cockpit");
  if (!GXPortCockpitEnabled()) return;
  ortho_2d();
  vtx_pos_clr_tex(false);
  color_only_tev();
  GXPortCockpit d{};
  d.aspect = 16.f / 9;
  d.scene_projection[0] = 1.5f / d.aspect;
  d.scene_projection[1] = 1.5f;
  d.light_dir[1] = 1;
  d.key_light = d.course_light = {180, 190, 210, 255};
  d.ambient = {92, 96, 100, 255};
  d.practice = 1;
  d.lap = 1;
  d.energy = 80;
  auto draw = [&](const char* name, int lamp) {
    begin_scene(name);
    GXSetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    constexpr GXColor on{255, 12, 4, 255}, off{10, 20, 30, 255};
    quad(0, 0, 160, 230, 0, lamp < 0 ? on : off);
    quad(480, 0, 640, 230, 0, lamp > 0 ? on : off);
    GXPortDrawCockpit(&d);
    finish_frame();
  };
  // Allocate both capture textures before comparing their reuse.
  draw("cockpit_load", 0);
  draw("practice_first", 0);
  check(g_w == 640 && g_h == 480, "native test viewport");
  if (g_w != 640 || g_h != 480) return;
  const auto dark = g_img;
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
  check(g_img == dark, "no previous frame light or dashboard feedback");

  // The best lap should only affect the third row, including when swapping
  // the first lap placeholder for a time. Exclude the mirrored glass above.
  d.lap = 2;
  d.best_seconds = 42;
  d.best_millis = 819;
  draw("practice_second", 0);
  auto changed = [&](const std::vector<uint8_t>& before, int top, int bottom) {
    int count = 0;
    for (int y = top; y < bottom; y++)
      for (int x = 155; x < 203; x++) {
        size_t p = (y * 640 + x) * 4;
        count += std::abs(g_img[p] - before[p]) > 25;
      }
    return count;
  };
  check(changed(dark, 414, 440) > 30, "best time replaces dashes");
  const auto second = g_img;
  d.best_seconds = 37;
  d.best_millis = 102;
  draw("practice_improved", 0);
  check(changed(second, 414, 440) > 20, "best time updates");
  check(!changed(second, 380, 410), "current clocks stay independent");
  d.practice = 0;
  d.laps = 3;
  draw("time_attack", 0);
  const auto outside = g_img;
  d.best_seconds = 12;
  draw("time_attack_best", 0);
  check(g_img == outside, "Practice row is absent in Time Attack");
}
