// Optional local packs. Exercise every installed hull including the alternate paints.
void run_machine_scene(const std::filesystem::path& directory) {
  render::load_machines(directory);
  check(!GXPortMachineReady(-1) && !GXPortMachineReady(41) && !GXPortMachineReady(6), "no invalid or Falcon slot");
  ortho_2d();
  Mtx44 p = {};
  p[0][0] = 2.4f;
  p[1][1] = 3.2f;
  p[2][2] = -1.0f / 999;
  p[2][3] = -100.0f / 999;
  p[3][2] = -1;
  GXSetProjection(p, GX_PERSPECTIVE);
  Mtx view = {{.8f, 0, -.6f, 0}, {-.36f, .8f, -.48f, -.45f}, {.48f, .6f, .64f, -7.5f}};
  GXLoadPosMtxImm(view, GX_PNMTX0);
  GXLoadNrmMtxImm(view, GX_PNMTX0);
  for (int id = 0; id < 41; ++id) {
    char name[32];
    std::snprintf(name, sizeof name, "%02d.cx", id);
    if (id == 6 || !std::filesystem::exists(directory / name)) continue;
    check(GXPortMachineReady(id), name);
    if (!GXPortMachineReady(id)) continue;
    std::vector<std::vector<uint8_t>> paints;
    for (int variant = 0; variant < 4; ++variant) {
      std::snprintf(name, sizeof name, "machine_%02d_%d", id, variant);
      begin_scene(name);
      GXPortDrawMachine(id, nullptr, 0, variant, 1, {255, 255, 255, 255}, {}, {}, 0);
      finish_frame();
      int covered = 0;
      for (size_t i = 4; i < g_img.size(); i += 4)
        if (std::memcmp(&g_img[i], g_img.data(), 3)) ++covered;
      check(covered > 4000, "visible machine");
      for (const auto& paint : paints) check(paint != g_img, "distinct paint scheme");
      paints.push_back(g_img);
    }
    if (id == 38) {
      begin_scene("taxi_scroll");
      GXPortDrawMachine(id, nullptr, 0, 0, 1, {255, 255, 255, 255}, {}, {}, 90);
      finish_frame();
      check(g_img != paints[0], "Groovy Taxi sign scrolls");
    }
  }
  check(!GXPortMachinePartReady(-1) && !GXPortMachinePartReady(75), "Garage part range");
  for (int id = 0; id < 75; ++id) {
    char name[32];
    std::snprintf(name, sizeof name, "%02d.cx", id);
    if (!std::filesystem::exists(directory / "parts" / name)) continue;
    check(GXPortMachinePartReady(id), name);
    if (!GXPortMachinePartReady(id)) continue;
    std::vector<uint8_t> first;
    for (int i = 0; i < 2; ++i) {
      std::snprintf(name, sizeof name, "part_%02d_%d", id, i);
      begin_scene(name);
      const GXColor paint = i ? GXColor{30, 110, 255, 255} : GXColor{250, 50, 50, 255};
      GXPortDrawMachinePart(id, paint, 1, {255,255,255,255}, {}, {});
      finish_frame();
      if (!i)
        first = g_img;
      else
        check(first != g_img, "Garage paint changes a visible surface");
    }
  }
  check(GXPortMachineReady(4), "Fire Stingray installed");
  if (!GXPortMachineReady(4)) return;
  auto draw = [](const Mtx* parts, const char* name) {
    begin_scene(name);
    GXPortDrawMachine(4, parts, parts ? 1 : 0, 0, 1, {255, 255, 255, 255}, {}, {}, 0);
    finish_frame();
  };
  draw(nullptr, "fin_rest");
  const auto straight = g_img;
  const Mtx fin[] = {{{.866f, 0, .5f, 0}, {0, 1, 0, .805f}, {-.5f, 0, .866f, 1.339f}}};
  draw(fin, "fin_banked");
  check(straight != g_img, "first joint moves dorsal fin");

  // Look straight into the two Fire Stingray bells. Only the additive
  // corona can reach this far outside the plasma volumes at cruise power.
  const Mtx rear = {{1, 0, 0, 0}, {0, 1, 0, -.455f}, {0, 0, 1, -7.5f}};
  if (GXPortMachinePartReady(55)) {
    // BST06's outer sockets splay outward. Each original FMI burner
    // must illuminate only its corresponding side of the assembly.
    for (float sign : {-1.f, 1.f}) {
      begin_scene(sign < 0 ? "booster_left" : "booster_right");
      const Vec socket{sign * .8325f, 0, .63f};
      GXPortDrawPartExhaust(55, rear, 1, &socket, {3, 0, 1, 60});
      finish_frame();
      int left = 0, right = 0;
      for (int y = 0; y < g_h; ++y)
        for (int x = 0; x < g_w; ++x) {
          size_t i = 4 * (y * g_w + x) + 2;
          if (g_img[i] > g_img[2] + 8) ++(x < g_w / 2 ? left : right);
        }
      check((right-left) * sign > 100, "splayed booster follows its own socket");
    }
  }
  auto exhaust = [&](const char* name, float power, float boost) {
    begin_scene(name);
    for (float x : {-.225f, .225f}) {
      const Vec socket{x, .45876f, 1.912245f};
      GXPortDrawMachineExhaust(4, rear, 1, &socket, {power, boost, 1, 60});
    }
    finish_frame();
  };
  exhaust("exhaust_idle", 0, 0);
  const auto idle = g_img;
  exhaust("exhaust_cruise", 3, 0);
  const auto cruise = g_img;
  exhaust("exhaust_boost", 3, 1);
  if (g_w != 640 || g_h != 480 || idle.size() != g_img.size() || cruise.size() != g_img.size()) return;
  for (int x : {290, 350}) {
    int shoulder = 0, surge = 0;
    for (int y = 172; y < 191; ++y) {
      size_t blue = (y * 640 + x) * 4 + 2;
      shoulder += cruise[blue] - idle[blue];
      surge += g_img[blue] - idle[blue];
    }
    check(shoulder > 50, "each engine has a blue halo beyond its plume");
    check(surge > shoulder, "boost expands the halo");
  }
}
