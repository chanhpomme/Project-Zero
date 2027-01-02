// The first GX layer gives the material its local coordinate frame, even on
// inverted, split or cylindrical sections. Distances below are in panel repeats.
// No screen-space noise, shared city sky or moving light texture.
struct CXFinish {
  vec2 repeatUV;
  vec3 rim;
  float reflection; // strength of the reflected scene
  float roughness;  // spread of a reflected light
};

// Longitudinal UV pitch differs by an order of magnitude across the archives.
// Keep the subdivisions integral so the moulding closes at repeat boundaries.
CXFinish cx_finish(uint c) {
  // Story archives have their own UV pitches, even at returning venues.
  if (c == 37u || c == 43u) // Training oval and Grand Prix
    return CXFinish(vec2(2, 5), vec3(0.52, 0.81, 1.0), 0.54, 0.25);
  if (c == 38u) // Red Canyon
    return CXFinish(vec2(3, 5), vec3(1.0, 0.78, 0.55), 0.0, 1.0);
  if (c == 39u) // Casino Palace, very wide panes
    return CXFinish(vec2(12, 5), vec3(1.0, 0.73, 0.24), 0.45, 0.14);
  if (c == 40u) // Downtown expressway
    return CXFinish(vec2(4, 6), vec3(1.0, 0.83, 0.57), 0.11, 0.85);
  if (c == 41u) // Escape tube
    return CXFinish(vec2(3, 16), vec3(0.48, 0.77, 1.0), 0.38, 0.44);
  if (c == 42u) // Rain on blacktop
    return CXFinish(vec2(3, 4), vec3(0.72, 0.84, 1.0), 0.80, 0.13);
  if (c == 44u) // Fire Field
    return CXFinish(vec2(2, 2), vec3(1.0, 0.39, 0.11), 0.23, 0.61);
  if (c == 45u) // Translucent ribbon
    return CXFinish(vec2(1), vec3(0.64, 1.0, 0.92), 0.49, 0.17);
  if (c == 16u || c == 29u) // Casino Palace, lacquer and brass
    return CXFinish(vec2(2, c == 16u ? 2 : 3), vec3(1.0, 0.72, 0.37), 0.39, 0.14);
  if (c == 25u || c == 26u) // Sand Ocean, matte ceramic with violet edging
    return CXFinish(vec2(c == 25u ? 3 : 4, 6), vec3(0.82, 0.72, 1.0), 0.08, 0.87);
  if (c == 8u || c == 9u || c == 34u) // Lightning, dark anodised copper
    return CXFinish(vec2(2, c == 8u ? 3 : 5), vec3(1.0, 0.55, 0.17), 0.53, 0.32);
  if (c == 5u || c == 21u || c == 31u) // Aeropolis, chamfered aluminium
    return CXFinish(vec2(1, 1), vec3(0.58, 0.80, 1.0), 0.40, 0.43);
  if (c == 14u || c == 27u) // Big Blue, glazed aquamarine
    return CXFinish(vec2(c == 14u ? 3 : 4, c == 14u ? 5 : 6), vec3(0.48, 0.99, 1.0), 0.46, 0.22);
  if (c == 7u || c == 13u || c == 33u) // Port Town, grooved carrier deck
    return CXFinish(vec2(1, 3), vec3(0.97, 0.88, 0.66), 0.32, 0.53);
  if (c == 10u || c == 11u || c == 35u) // Green Plant, cellular composite
    return CXFinish(vec2(c == 35u ? 3 : 2, c == 10u ? 3 : 5), vec3(0.52, 1.0, 0.79), 0.21, 0.62);
  if (c == 15u || c == 17u) // Fire Field, refractory steel
    return CXFinish(vec2(2, c == 15u ? 4 : 3), vec3(1.0, 0.47, 0.21), 0.23, 0.61);
  if (c == 24u) // Cosmo Terminal, three machined channels
    return CXFinish(vec2(3, 10), vec3(1.0, 0.79, 0.42), 0.35, 0.46);
  if (c == 32u) // Outer Space, graphite heat shields
    return CXFinish(vec2(12, 12), vec3(0.75, 0.85, 1.0), 0.12, 0.80);
  return CXFinish(vec2(1, 1), vec3(0.50, 0.87, 1.0), 0.43, 0.17); // Phantom Road
}

// Centre the filaments on the lights already drawn by the game. This also
// keeps scrolling or flashing portions dark when their source is switched off.
vec3 cx_circuit_edge(vec3 base, vec2 uv, bool rail, CXFinish f) {
  vec2 pixel = max(fwidth(uv), vec2(0.0001));
  float peak = max(base.r, max(base.g, base.b));
  float light = smoothstep(0.14, 0.93, peak);
  if (rail) {
    vec2 d = abs(fract(uv + 0.5) - 0.5);
    float collar = max(cx_road_line(d.x, 0.012, pixel.x), cx_road_line(d.y, 0.012, pixel.y));
    return (base * (1.14 + 0.43 * light) + 0.21 * peak * light) * (1.0 - 0.43 * collar);
  }
  vec2 q = fract(uv + 0.5) - 0.5;
  float joint = max(cx_road_line(q.x, 0.014, pixel.x), cx_road_line(q.y, 0.010, pixel.y));
  float lip = max(cx_road_line(q.x - 0.021, 0.006, pixel.x), cx_road_line(q.y - 0.015, 0.004, pixel.y));
  float grain = cx_road_grain(uv * 256.0, pixel * 256.0);
  float facing = abs(dot(normalize(v_tc[4]), normalize(v_charge.xyz)));
  vec3 metal = base * (0.53 + 0.25 * light + 0.19 * (1.0 - facing) + 0.16 * grain);
  return metal * (1.0 - 0.52 * joint) + f.rim * (0.20 * lip + 0.049 * (1.0 - facing));
}

// Narrow bevel, occlusion and polished edge of a signed cut. Integrate the
// width of each lip before it becomes subpixel at the far end of a straight.
vec2 cx_circuit_cut(float d, float width, float footprint) {
  float pixel = max(footprint, 0.0001);
  float fade = 1.0 - smoothstep(0.13, 0.60, pixel);
  return vec2(cx_road_line(d, width, pixel), cx_road_line(d - width * 1.38, width * 0.36, pixel)) * fade;
}

// Chapter 2. Keep the aggregate fixed to the course, including across
// the four repeats of the paint texture. Only wear follows the lane UVs.
vec3 cx_asphalt(vec3 base, vec2 uv) {
  if ((pu.stage[0].z & (1u << 31)) == 0u) return base;
  vec2 p = v_tc[7].xz;
  vec4 fines = texture(tex[7], p * 0.043);
  vec4 chips = texture(tex[7], p.yx * 0.012);
  vec4 wear = texture(tex[7], uv * vec2(2.0, 0.125));
  vec2 slope = 0.53 * (fines.rg - 0.5) + 0.31 * (chips.gr - 0.5);
  vec3 n = normalize(vec3(slope.x, 1.0, slope.y));
  float sun = dot(n, vec3(-0.49, 0.74, 0.46));
  float grit = 0.76 * (fines.b - 0.5) + 0.45 * (chips.b - 0.5);
  float weathering = (wear.a - 0.55) * 0.54 + (chips.a - 0.55) * 0.30;
  float pits = max(0.0, 0.35 - fines.a) + max(0.0, 0.36 - chips.a);
  // Longitudinal wear in the binder, with intermittent trails of grit.
  float streak = 0.22 * (wear.b - 0.5) - 0.10 * smoothstep(0.53, 0.71, wear.a);
  // Read the original diffuse paint without the GX environment highlight.
  vec3 albedo = texture(tex[1], uv).rgb;
  float stripe = smoothstep(0.08, 0.34, albedo.r - albedo.b);
  vec3 binder = vec3(0.245, 0.254, 0.269) + albedo * 0.12;
  vec3 paint = mix(albedo, vec3(0.94, 0.64, 0.14), 0.42);
  vec3 road = mix(binder, paint, stripe * clamp(0.91 + 1.5 * grit, 0.45, 1.0));
  float shoulder = 1.0 - smoothstep(0.03, 0.53, min(abs(uv.x), abs(4.0 - uv.x)) + weathering);
  road = mix(road, vec3(0.53, 0.32, 0.21), 0.62 * shoulder);
  float diffuse = 0.54 + 0.62 * sun + grit + weathering + streak - 1.22 * pits;
  return road * max(0.32, diffuse) * cx_canyon_fade();
}

vec3 cx_circuit_deck(vec3 base, vec2 uv, uint kind, uint c, CXFinish f) {
  if (c == 38u) return cx_asphalt(base, uv);
  bool charge = kind == 25u;
  bool phantom = c == 28u || c == 45u;
  bool casino = c == 16u || c == 29u || c == 39u;
  bool street = c == 40u || c == 42u;
  if ((c == 37u || c == 43u) && kind == 21u) {
    // Both solid decks use the mirrored 256 x 512 Mute City steel sheet.
    // Keep the training oval's open grate separate so its holes stay open.
    vec2 size = vec2(256, 512);
    vec2 texel = vec2(1.0 - abs(mod(uv.x, 2.0) - 1.0), fract(uv.y)) * size;
    return cx_road_deck(255.0 * base, uv, texel, max(fwidth(uv) * size, vec2(0.01))) / 255.0;
  }
  vec2 p = uv * f.repeatUV;
  if (c == 41u && kind == 22u) p.y = uv.y * 8.0;
  if (charge) p = uv * vec2(4, 3);
  // Phantom Road has two independently scrolling textures. Cut the prism
  // facets in model space so the animation stays behind the stationary glass.
  if (phantom && !charge) {
    vec3 pos = v_tc[7] * 0.10;
    p = vec2(pos.x + 0.57735 * pos.y, pos.z - 0.57735 * pos.y);
  }
  vec2 fw = max(fwidth(p), vec2(0.0001));
  vec2 q = fract(p + 0.5) - 0.5;
  vec2 a = abs(q);
  float grain = cx_road_grain(p * vec2(64, 512), fw * vec2(64, 512));
  float cavity = 0.0;
  vec2 cut;
  if (charge || c == 10u || c == 11u || c == 35u) {
    // Offset honeycomb. Backlit recharge cells share the material's glass,
    // with the GX animated bands left intact beneath the seals.
    vec2 h = p * vec2(2, 3);
    vec2 u = fract(h + 0.5) - 0.5;
    vec2 v = fract(h) - 0.5;
    u.y *= 1.7320508;
    v.y *= 1.7320508;
    vec2 cell = abs(dot(u,u) < dot(v,v) ? u : v);
    float edge = 0.5 - max(cell.x, dot(cell, vec2(0.5, 0.8660254)));
    cut = cx_circuit_cut(edge, 0.028, 2.0 * fw.x + 3.0 * fw.y);
    // Flatter ends on the transverse supports of the honeycomb.
    cut = max(cut, cx_circuit_cut(a.x, 0.012, fw.x));
    if (charge) {
      f.rim = mix(base, vec3(1.0, 0.66, 0.86), 0.6);
      f.reflection = 0.24;
      f.roughness = 0.16;
    }
  } else if (street) {
    // Both highways have aggregate. Only Black Shadow's Trap has rain.
    // Anchor the water in the asphalt UVs as the camera and lamps move.
    float grit = cx_road_grain(p.yx * vec2(192, 2560), fw.yx * vec2(192, 2560));
    if (c == 42u) {
      float film = smoothstep(-0.54, 0.64, grain + 0.32 * grit);
      f.reflection *= mix(0.56, 1.18, film);
      f.roughness += 0.24 * (1.0 - film);
    }
    grain = 0.48 * grain + 0.76 * grit;
    // Two steel expansion strips bridge each span of the elevated highways.
    float span = abs(fract(uv.y + 0.5) - 0.5) * f.repeatUV.y;
    cut = cx_circuit_cut(span - 0.022, 0.010, fw.y);
  } else if (casino || phantom) {
    // Two interlocking diamond cuts. Both halves of a diamond wrap at
    // integer U and V, including on the banked Casino Palace walls.
    float d = 0.5 - a.x - a.y;
    cut = cx_circuit_cut(d, 0.011, fw.x + fw.y);
    cut = max(cut, cx_circuit_cut(abs(d) - 0.048, 0.004, fw.x + fw.y) * 0.62);
    float stud = cx_road_line(a.x + a.y, 0.044, fw.x + fw.y);
    cut.y += 0.76 * stud;
    if (phantom) f.rim = mix(f.rim, base, 0.68);
  } else {
    // Aluminium faceplates, a recessed perimeter, and a second machined
    // facet where the corners meet. Open slots only on the industrial decks.
    float corner = c == 32u ? 0.18 : 0.085;
    vec2 border = 0.5 - a;
    float bevel = border.x + border.y - corner;
    cut = max(cx_circuit_cut(border.x, 0.014, fw.x), cx_circuit_cut(border.y, 0.008, fw.y));
    cut = max(cut, cx_circuit_cut(bevel, 0.012, fw.x + fw.y));
    cavity = 1.0 - smoothstep(-fw.x - fw.y, fw.x + fw.y, bevel);
    if (c == 41u) {
      // Circumferential ribs with paired fasteners. Align each band on
      // both the solid and perforated sections of the escape tunnel.
      float band = a.y - 0.44;
      cut = max(cut, cx_circuit_cut(band, 0.009, fw.y));
      float stud = length(vec2(a.x - 0.40, band - 0.026));
      cut = max(cut, cx_circuit_cut(stud - 0.013, 0.006, fw.x + fw.y));
      cavity += 0.36 * smoothstep(-fw.y, fw.y, band);
    } else if (c == 7u || c == 13u || c == 33u || c == 15u || c == 17u || c == 24u || c == 44u) {
      bool fire = c == 15u || c == 17u || c == 44u;
      float count = c == 24u ? 3.0 : (fire ? 6.0 : 9.0);
      float slot = fract(q.x * count + 0.5) - 0.5;
      float mask = 1.0 - smoothstep(0.39 - fw.y, 0.39 + fw.y, a.y);
      vec2 channel = cx_circuit_cut(slot, fire ? 0.17 : 0.076, fw.x * count);
      cut = max(cut, channel * mask);
      if (fire) {
        float tooth = fract(q.y * 16.0 + 0.5) - 0.5;
        float fin = cx_road_line(tooth, 0.13, fw.y * 16.0);
        cavity += channel.x * (1.0 - fin) * mask;
        cut.y += 0.67 * channel.x * fin * mask;
      }
    } else if (c == 8u || c == 9u || c == 34u || c == 25u || c == 26u) {
      bool sand = c == 25u || c == 26u;
      float count = sand ? 2.0 : 8.0;
      float pitch = sand ? 0.70 : 0.27;
      float groove = fract((q.y + pitch * a.x) * count + 0.5) - 0.5;
      float mask = 1.0 - smoothstep(0.30 - fw.x, 0.30 + fw.x, a.x);
      cut = max(cut, cx_circuit_cut(groove, sand ? 0.024 : 0.10, (fw.y + pitch * fw.x) * count) * mask);
      if (sand) grain *= 1.3;
    } else {
      // Big Blue's twin seals and the close-set fasteners of the Aeropolis
      // flight panels both follow the flanks of the original painted plate.
      float dx = a.x - 0.397;
      if (c == 14u || c == 27u) {
        cut = max(cut, cx_circuit_cut(dx, 0.011, fw.x));
        cut = max(cut, cx_circuit_cut(dx + 0.046, 0.005, fw.x));
      } else {
        float rivet = length(vec2(dx, (a.y - 0.41) * 1.6));
        vec2 head = cx_circuit_cut(rivet - 0.023, 0.009, fw.x + fw.y);
        cut = max(cut, head);
        cut = max(cut, cx_circuit_cut(a.x - 0.44, 0.006, fw.x));
      }
    }
  }

  float shadow = 1.0 - 0.66 * max(cut.x, clamp(cavity, 0.0, 1.0));
  float peak = max(base.r, max(base.g, base.b));
  float facing = abs(dot(normalize(v_charge.xyz), normalize(v_tc[4])));
  // Keep the underlying GX light on rough surfaces. Glass and backlit
  // panels carry a separate animated layer beneath their clear finish.
  bool glass = charge || phantom || casino;
  float bright = smoothstep(0.55, 1.0, peak) * (glass || street ? 1.0 : 0.62);
  float body = glass ? 0.94 : mix(0.54 + 0.20 * facing + 0.14 * peak, 0.88, f.roughness * f.roughness);
  if (street && !charge) body = c == 42u ? 0.62 : 0.80;
  vec3 diffuse = base * mix(body + 0.11 * grain, 1.0, bright);
  float sheen = glass ? 0.0 : 0.041 * (1.0 - facing);
  vec3 chamfer = f.rim * (sheen + (0.22 + 0.21 * peak) * cut.y) * (1.0 - 0.78 * f.roughness);
  vec3 surface = diffuse * shadow + chamfer;
  if ((pu.stage[0].z & (1u << 30)) == 0u) return surface;

  // GX adds this second pass in display space. Limit it to the headroom
  // left by each colour channel so bright lane markings retain detail.
  // The bevel must follow the finish too, even on dry ceramic and graphite.
  vec3 reflected = cx_road_reflections(grain, f.roughness) / 255.0;
  float strength = f.reflection * (shadow + 0.62 * cut.y);
  return reflected * strength * (1.0 - clamp(surface, 0.0, 1.0));
}

ivec3 cx_circuit(ivec3 rgb, uint kind, uint course) {
  vec3 base = vec3(rgb) / 255.0;
  vec2 uv = v_tc[0].xy;
  vec3 result;
  if (kind >= 26u)
    result = cx_venue(base, uv, kind, course);
  else if (kind == 23u || kind == 24u)
    result = cx_circuit_edge(base, uv, kind == 24u, cx_finish(course));
  else
    result = cx_circuit_deck(base, uv, kind, course, cx_finish(course));
  return ivec3(round(clamp(result, 0.0, 1.0) * 255.0));
}
