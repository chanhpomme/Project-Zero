// F-ZERO CX. The optional model uses glTF material inputs in the GX vertex stream.
// Both backends keep the ordinary GX depth, fog, alpha and blending path after this stage.
ivec4 cx_halo(vec2 uv, float facing, float drive, float boost, float surge, float phase) {
  // The lens catches the full discharge looking down the barrels. From the side
  // leave the individual plumes visible, and from the front lose the flare.
  float view = smoothstep(0.10, 0.48, facing) * (0.18 + 0.82 * smoothstep(0.40, 0.92, facing));
  float gain = view * smoothstep(0.025, 0.68, drive) * (0.72 + 0.34 * drive);
  vec2 p = uv / (0.74 + 0.26 * drive + 0.17 * boost + 0.14 * surge);
  float r2 = dot(p, p);
  vec3 ice = mix(vec3(0.26, 0.52, 1.0), vec3(0.54, 0.32, 1.0), boost);
  ice = mix(ice, vec3(0.43, 1.0, 0.83), surge);
  // Soften the white centre into a blue corona. Irregular radial shafts follow
  // the burner clock without spinning the flare or introducing frame noise.
  float angle = atan(p.y, p.x + 0.00001);
  float shaft = sin(17.0 * angle + 0.5 * sin(phase)) + sin(31.0 * angle + 0.4 * cos(phase));
  float radial = r2 * (1.0 + (0.051 - 0.033 * surge) * shaft) / (1.0 + 0.45 * max(-p.y, 0.0));
  vec3 light = vec3(2.35, 2.57, 2.9) * exp2(-16.0 * radial);
  light += ice * (1.18 * exp2(-8.5 * radial) + 0.26 * exp2(-3.9 * r2));
  // Thin diffraction spikes and a longer horizontal flare.
  vec2 diagonal = vec2(p.x + p.y, p.x - p.y);
  float rays = dot(exp2(-260.0 * diagonal * diagonal), vec2(0.24));
  rays += 0.13 * exp2(-415.0 * p.x * p.x);
  float streak = 0.40 * exp2(-950.0 * p.y * p.y) + 0.17 * exp2(-95.0 * p.y * p.y);
  light += mix(ice, vec3(1.0), 0.45) * (streak + rays) * exp2(-3.3 * r2) * (1.0 + 0.06 * sin(phase)) * (1.0 - 0.67 * surge);
  vec3 shoulder = max(light - 0.65, 0.0);
  light = min(light, vec3(0.65)) + 0.35 * (1.0 - exp(-shoulder / 0.35));
  light *= gain * (1.0 - smoothstep(0.65, 1.0, dot(uv, uv)));
  // Zero alpha makes the flare additive over the premultiplied jet pass.
  return ivec4(round(clamp(light, 0.0, 1.0) * (255.0 * pu.efb.w)), 0);
}

ivec4 cx_exhaust() {
  vec3 ray = normalize(v_tc[1]);
  float drive = v_tc[2].x, boost = v_tc[2].y, len = v_tc[2].z, phase = v_tc[3].x;
  // Short ignition flashes stay below 0.5. Boost and the strongest launches
  // wash the blue into the original machine's green-white burner colour.
  float surge = smoothstep(0.5, 1.0, boost);
  if (v_tc[3].y > 0.5) return cx_halo(v_tc[0].xy, ray.z, drive, boost, surge, phase);
  // Point on the eye ray nearest this aperture. Clip the integration interval to a
  // narrow cylinder, so even a side view samples the hot centre of the plume.
  vec3 q = v_tc[0] - ray * dot(v_tc[0], ray);
  float a = max(dot(ray.xy, ray.xy), 1.0e-7);
  float axis = -dot(q.xy, ray.xy) / a;
  vec2 nearest = q.xy + axis * ray.xy;
  float span = sqrt(max(0.0, (0.155 * 0.155 - dot(nearest, nearest)) / a));
  float dz = abs(ray.z) > 1.0e-6 ? ray.z : 1.0e-6;
  vec2 ends = (vec2(0.0, len) - q.z) / dz;
  float lo = max(axis - span, min(ends.x, ends.y));
  float hi = min(axis + span, max(ends.x, ends.y));
  vec2 density = vec2(0.0);
  if (hi > lo) {
    float stepSize = (hi - lo) / 10.0;
    for (int i = 0; i < 10; ++i) {
      vec3 p = q + ray * (lo + (float(i) + 0.5) * stepSize);
      float s = p.z / len;
      // Stationary shock cells with a smaller, travelling ripple and a wispy tail.
      float cell = 0.5 + 0.5 * cos(25.0 * s - 0.32 * sin(phase));
      vec2 wave = sin(vec2(31.0, 49.0) * s - vec2(2.0, 3.0) * phase);
      p.xy += (0.009 + 0.009 * boost) * s * wave;
      float radius = (0.048 + 0.019 * drive) * (1.0 - 0.50 * s) * (1.0 - 0.21 * cell + 0.055 * wave.y);
      float r2 = dot(p.xy, p.xy) / (radius * radius);
      float falloff = (1.0 - 0.62 * s) * (1.0 - smoothstep(0.60, 1.0, s));
      density += exp2(-vec2(2.7, 0.78) * r2) * vec2(0.55 + cell, 0.95 + 0.05 * wave.x) * falloff;
    }
    // Limit the optical depth looking straight down the four jets.
    density = 1.0 - exp2(-density * stepSize * vec2(22.0, 10.5));
  }
  vec3 sheath = mix(vec3(0.015, 0.34, 1.0), vec3(0.30, 0.09, 1.0), boost);
  vec3 core = mix(vec3(0.42, 0.85, 1.0), vec3(0.74, 0.94, 1.0), boost);
  sheath = mix(sheath, vec3(0.15, 0.72, 0.76), surge);
  core = mix(core, vec3(0.91, 1.0, 0.97), surge);
  float brightness = drive * (0.9 + 0.1 * boost);
  vec3 light = brightness * (sheath * density.y + core * density.x);
  // Local bloom and a narrow horizontal glint stay centred on the physical rim.
  float r2 = dot(q, q);
  float bloom = exp2(-145.0 * r2);
  float glint = exp2(-85.0 * r2 - 6900.0 * q.y * q.y) * max(0.0, ray.z);
  light += brightness * (0.36 * bloom * sheath + 0.23 * glint * core);
  float opacity = brightness * (0.50 * density.y + 0.38 * density.x);
  return ivec4(round(clamp(vec4(light, opacity), 0.0, 1.0) * (255.0 * pu.efb.w)));
}

// Orange light wraps over the hull. A curved leading edge reaches the centre
// first, followed by a wider amber wake. Keep the paint visible under the glow.
ivec3 cx_recharge(ivec3 color) {
  float d = v_charge.y + 0.28 * v_charge.x * v_charge.x;
  float edge = v_charge.z * v_charge.z;
  float hot = exp2(-95.0 * d * d);
  float wave = exp2(-6.0 * d * d);
  float wake = exp2(-2.2 * (d + 0.47) * (d + 0.47));
  float echo = exp2(-180.0 * (d + 0.36) * (d + 0.36));
  vec3 base = vec3(color) / 255.0;
  float shine = dot(base, vec3(0.23, 0.67, 0.10));
  vec3 amber = vec3(1.0, 0.27, 0.012);
  float glow = 0.15 + 0.64 * edge + 0.63 * wave + 0.42 * wake;
  vec3 light = amber * glow + vec3(1.0, 0.59, 0.20) * (hot + 0.31 * echo) * (0.62 + edge + shine);
  light += vec3(1.0, 0.55, 0.09) * wave * (edge + shine);
  vec3 lit = base * (1.0 - 0.63 * min(glow, 1.0)) + light;
  return ivec3(round(255.0 * clamp(mix(base, lit, v_charge.w), 0.0, 1.0)));
}

// Reuse the pit effect's original quads and flickering orange K0 colour.
// The travelling lights use source-alpha addition, the other layers are additive.
ivec4 cx_recharge_particle(uint layer) {
  vec2 p = v_tc[0].xy * 2.0 - 1.0;
  float rr = dot(p, p);
  float r = sqrt(rr);
  vec3 tint = vec3(pu.konst[0].rgb);
  vec3 light;
  float alpha = 1.0;
  if (layer == 1u) {
    float wash = (0.50 + 0.26 * exp2(-5.0 * rr)) * (1.0 - smoothstep(0.35, 1.0, r));
    light = tint * wash;
  } else if (layer == 2u) {
    // Keep the GX radius and filter the filament as each ring turns edge-on.
    float d = r - 0.70;
    float width = max(0.011, 0.65 * fwidth(r));
    float core = exp2(-d*d / (width*width)) * (0.011 / width);
    float halo = 0.49 * exp2(-145.0*d*d) + 0.22 * exp2(-780.0*d*d);
    float rim = exp2(-18000.0 * (d + 0.044) * (d + 0.044));
    vec3 hot = vec3(tint.r, 1.5 * tint.g + 0.16 * tint.r, 0.24 * tint.r);
    light = tint * halo + hot * (0.77 * core + 0.16 * rim * (0.011 / width));
  } else {
    float spot = exp2(-155.0 * rr);
    float glint = exp2(-18.0 * rr - 2900.0 * p.y*p.y);
    alpha = min(1.0, 0.46 * exp2(-8.0 * rr) + 0.48 * exp2(-44.0 * rr) + 0.55 * spot + 0.6 * glint);
    light = tint + vec3(0.0, 0.25, 0.32) * tint.r * (spot + 0.48 * glint);
  }
  return ivec4(round(clamp(vec4(light, alpha * 255.0), 0.0, 255.0)));
}

// The AX steering hub, two strafe levers and stationary console
// have no texture maps. U identifies a lamp or a lens radius. All reflections
// are evaluated from the current view-space normals and venue lighting.
float cx_grain(vec3 pos) {
  vec3 q = fract(floor(pos) * vec3(0.1031,0.1030,0.0973));
  q += dot(q,q.yzx+33.33);
  return fract((q.x+q.y)*q.z)-0.5;
}

// Both energy gauges use the same level and change palette together.
float cx_energy() {
  return float(pu.regs[0].b)*0.001;
}

vec3 cx_energy_colour(int slot) {
  const vec3 spectrum[7] = vec3[7](vec3(1.0,0.045,0.01),vec3(1.0,0.31,0.015),
    vec3(1.0,0.83,0.005),vec3(0.04,0.95,0.015),vec3(0.0,0.94,0.62),
    vec3(0.025,0.29,1.0),vec3(1.0,0.027,0.74));
  return pu.konst[0].r != 0 ? spectrum[slot] : vec3(1.0,0.012,0.006);
}

// Both the lens and its spill use the same live lamp intensity. Slots count
// from the bottom. Each speed slot represents a complete 200 km/h.
vec3 cx_arc_lamp(bool speed, int slot) {
  if (speed)
    return vec3(0.0,0.78,1.0)*step(float((slot+1)*200),float(pu.regs[1].a));
  return cx_energy_colour(slot)*clamp(cx_energy()*7.0-float(slot),0.0,1.0);
}

vec3 cx_energy_ramp(float u) {
  float band = clamp(u*7.0-0.5,0.0,6.0);
  int i = int(band);
  return mix(cx_energy_colour(i),cx_energy_colour(min(i+1,6)),fract(band));
}

// A continuous fill, with a bright leading edge and three dark quarter marks.
// The unlit part stays visible even when the tank is nearly empty.
vec3 cx_energy_bar(float u, float y) {
  float pixel = max(fwidth(u),0.001);
  float level = cx_energy();
  float fill = smoothstep(-0.5*pixel,0.5*pixel,level-u);
  float tip = 1.0-smoothstep(0.010,0.010+pixel,abs(level-u));
  float tick = abs(u-0.25*clamp(round(4.0*u),1.0,3.0));
  float mark = 1.0-smoothstep(0.002,0.002+pixel,tick);
  float core = exp2(-0.034*y*y);
  vec3 lit = cx_energy_ramp(u)*(0.86+0.52*core)+0.04*core;
  vec3 dark = vec3(0.006,0.010,0.018)*(1.0+0.6*core+1.6*mark);
  return mix(dark,lit*(1.0-0.70*mark)+vec3(0.82)*tip,fill);
}

// Evaluate the glow on the surrounding 3D surfaces, in the same local
// coordinates as cockpit_hub.py. Steering and head movement carry it along.
float cx_slot_distance2(vec2 point, int slot) {
  float angle = radians(10.4)*float(3-slot);
  vec2 axis = vec2(cos(angle),sin(angle));
  float end = clamp(dot(point,axis),81.0,107.0);
  vec2 d = point-end*axis;
  return dot(d,d);
}

// Inside the smoked sapphire canopy. The centre stays nearly clear while
// the angled sides catch reflected light. Both folds are part of the glass.
ivec4 cx_windscreen() {
  vec3 eye = normalize(v_tc[4]);
  vec3 n = normalize(v_tc[1]);
  vec3 r = reflect(-eye,n);
  vec3 angles = vec3(pu.regs[1].g,pu.regs[1].b,pu.regs[2].a)*(6.2831853/65536.0);
  float lateral = smoothstep(0.10,0.68,abs(eye.x));
  float sky = smoothstep(0.15,0.62,-eye.y);
  float periphery = max(lateral,sky);
  float grazing = 1.0-clamp(abs(dot(n,eye)),0.0,1.0);
  float u = abs(v_tc[0].x)-1.0;
  float side = smoothstep(-0.02,0.05,u);
  float tint = v_c0.a*(0.17+0.38*sky+0.27*lateral+0.56*side+0.46*grazing*grazing*periphery);

  // The change in rake picks up a fine, intermittent highlight. Filter it
  // across a pixel and let it disappear towards the driver's line of sight.
  float width = max(0.006,1.15*fwidth(u));
  float fold = exp2(-u*u/(width*width))+0.23*exp2(-230.0*u*u);
  float shift = 0.13*sin(angles.z+angles.x)+0.10*sin(angles.y);
  float catchLight = 0.56+0.44*sin(angles.z + 4.0*eye.x + 7.0*eye.y);
  float edge = fold*lateral*(0.055+0.11*catchLight);

  // Reflections use the live pane normal, pilot lean and venue lighting.
  float band = abs(r.x+0.24*r.y+shift)-0.58;
  float sheen = 0.055*exp2(-46.0*band*band)+0.058*exp2(-940.0*band*band);
  float key = max(0.0,dot(r,normalize(v_tc[6])));
  float glint = edge+periphery*(sheen+0.09*pow(key,48.0));
  vec3 light = mix(vec3(0.68,0.89,1.0),v_tc[7],0.25);
  float alpha = tint+glint;
  vec3 colour = (tint*v_c0.rgb+glint*light)/max(alpha,0.001);
  float power = float(pu.regs[0].r)*0.001;
  if (power > 0.0) {
    // The glass UV runs from the roof to the nose. A bright reflection
    // climbs the two folds, spreading into the blue side panes as it passes.
    float age = 1.0-float(pu.regs[0].g)*0.001;
    float along = 1.0-v_tc[0].y;
    float d = along-1.42*age+0.07*max(u,0.0);
    float crest = exp2(-42.0*d*d);
    float sides = smoothstep(0.13,0.78,abs(eye.x));
    float glow = power*(sides*sides*(0.095+0.32*crest)+fold*lateral*(0.06+0.26*crest));
    vec3 reflection = mix(vec3(0.08,0.46,1.0),vec3(0.25,1.0,0.90),crest);
    float opacity = min(alpha,0.23);
    colour = (opacity*colour+glow*reflection)/max(opacity+glow,0.001);
    return ivec4(round(vec4(colour,min(opacity+glow,0.50))*255.0));
  }
  return ivec4(round(vec4(colour,min(alpha,0.23))*255.0));
}

ivec4 cx_cockpit() {
  vec2 uv = v_tc[0].xy;
  bool wheel = uv.y > 0.25;
  bool ready = pu.regs[1].r != 0;
  int phase = pu.regs[0].a;
  // Surface IDs match extras.cxSurface in cockpit_model.py.
  int id = int(v_tc[5].z+0.5);
  const int shell=1, alloy=2, glass=3, rubber=4, grip=5, paddle=6, dome=7,
            energy=8, carbon=9, titanium=10, panelLight=12,
            speed=13, recess=14, legend=15, windscreen=16;
  if (id == windscreen) return cx_windscreen();
  vec3 local = v_charge.xyz;
  vec3 view = normalize(v_tc[4]);
  vec3 n = normalize(v_tc[1]);
  if (dot(n,view) < 0.0) n = -n;
  float pixel = length(fwidth(local));
  float grain = cx_grain(local*1440.0)*(1.0-smoothstep(0.0011,0.0026,pixel));
  vec3 base = v_c0.rgb*v_c0.rgb;
  float metal = v_tc[5].x, rough = v_tc[5].y, coat = v_tc[0].z;
  float weave = 0.0;
  if (id == carbon) {
    // Two-over-two twill. Alternate the direction of the exposed carbon
    // bundles at each crossing and soften the strands below one pixel.
    vec2 p = vec2(local.x,local.y-0.36*local.z)*440.0;
    float visible = 1.0-smoothstep(0.45,1.14,pixel*440.0);
    bool over = mod(floor(p.x)-floor(p.y),4.0) < 2.0;
    float thread = over ? p.x : p.y;
    weave = ((over ? 0.26 : -0.22) - 0.19*cos(6.2831853*thread))*visible;
    base *= 1.0+weave+0.20*grain;
    n = normalize(n+vec3(over ? vec2(weave,0.0) : vec2(0.0,weave),0.0)*0.064);
  } else if (id == grip) {
    vec2 pebble = vec2(grain,cx_grain(local.zyx*1370.0));
    // The lip rolls down on one side of the finger cut and up on the other.
    float lip = uv.x*smoothstep(0.69,1.0,abs(uv.x));
    n = normalize(n+vec3(pebble,0.0)*0.068+v_tc[3]*(0.60*lip));
    base *= 1.0+grain*0.30;
  } else if (id == alloy || id == titanium) {
    float tool = 0.043*sin(3640.0*(local.y+0.3*local.z))*(1.0-smoothstep(0.001,0.002,pixel));
    base *= 1.0+grain*0.09+tool;
  }

  vec3 r = reflect(-view,n);
  float rim = pow(1.0-clamp(dot(view,n),0.0,1.0),3.0);
  vec3 key = normalize(v_tc[6]);
  vec3 light = mix(vec3(1.0),v_tc[7],0.57);
  vec3 venue = mix(vec3(0.74,0.80,1.0),vec3(pu.regs[2].rgb)/255.0,0.36);
  // Long canopy highlights pass across the curved lenses and polished
  // casings. Their direction follows heading, roll and distance, even in reverse.
  vec3 angles = vec3(pu.regs[1].g,pu.regs[1].b,pu.regs[2].a)*(6.2831853/65536.0);
  float sweep = 0.28*sin(angles.z+angles.x)+0.22*sin(angles.x)+0.15*sin(angles.y);
  vec3 fill = normalize(vec3(-0.56+sweep,0.89,0.48));
  float sky = clamp(0.48+0.5*n.y,0.0,1.0);
  float sun = max(0.0,dot(n,key));
  float top = max(0.0,dot(n,fill));
  vec3 diffuse = vec3(0.055,0.072,0.10)+venue*(0.14*sky+0.78*top)+light*sun*0.85;
  float width = 0.014+0.38*rough*rough;
  float strip = abs(abs(r.x - sweep + r.y*0.2)-0.53);
  float line = abs(r.y - 0.11*r.x - 0.36 - 0.22*cos(angles.z));
  float soft = exp2(-34.0*strip*strip)+0.7*exp2(-24.0*line*line);
  float hard = exp2(-strip*strip/(width*width))+exp2(-line*line/(width*width));
  float glint = exp2((min(dot(r,key),1.0)-1.0)*5.0/width);
  vec3 env = venue*(0.035+0.20*max(r.y,0.0)+0.29*soft+2.35*hard+1.50*rim)
             + light*(7.0*glint+0.15*sun*sun);
  vec3 reflectance = mix(vec3(0.017),base,metal)+vec3(0.044*coat+0.12*rim);
  vec3 colour = base*diffuse*(1.0-0.57*metal)+env*reflectance*(1.0-rough)*(0.18+0.82*sky);

  // Undo the hub pivot before projecting back into the modelling coordinates.
  vec3 rest = wheel ? local-vec3(0.0,0.13560345,0.312) : local;
  vec2 point = vec2(abs(rest.x),-rest.y)*(-696.0/rest.z);
  point.y += wheel ? -302.5 : 524.5;
  // Undo the left fascia's rake in cockpit_console.py.
  float railY = point.y-747.0+0.14*(598.0-point.x);
  if (id == energy && !wheel) {
    colour = cx_energy_bar(uv.x,railY);
  } else if (id == energy || id == speed) {
    int slot = clamp(int(uv.x*25.6+0.5)-1,0,6);
    vec3 lamp = cx_arc_lamp(id == speed,slot);
    float core = exp2(-0.15*cx_slot_distance2(point,slot));
    float intensity = max(lamp.r,max(lamp.g,lamp.b));
    colour = vec3(0.003,0.005,0.013)+lamp*(1.0+0.48*core)+0.085*core*intensity+0.012*env;
  } else if (id == dome) {
    // An absorbing blue rim surrounds the two illuminated switch cores.
    // The soft panel reflection is specular and moves with the curved normal.
    float radius = clamp(uv.x*3.2,0.0,1.0);
    float core = 1.0-radius*radius;
    vec3 card = normalize(vec3(-0.45+0.6*sweep,0.94,0.24));
    vec3 across = normalize(cross(card,vec3(0,0,1)));
    vec3 up = cross(across,card);
    vec2 offset = abs(vec2(dot(r,across),dot(r,up)));
    float panel = (1.0-smoothstep(0.08,0.16,offset.x))*(1.0-smoothstep(0.13,0.20,offset.y));
    float h = max(0.0,dot(r,card));
    float sunspot = pow(clamp(dot(r,key),0.0,1.0),96.0);
    vec3 lens = ready ? vec3(0.0,0.84,1.92) : vec3(0.001,0.011,0.30);
    colour = vec3(0.001,0.004,0.105)+lens*core*core+vec3(0.044,0.32,0.24)*pow(core,8.0)*float(ready);
    colour += venue*(0.66*panel*h+0.095*pow(h,24.0))+light*0.25*sunspot;
    colour += vec3(0.016,0.038,0.25)*max(0.0,r.y)*core;
  } else if (id == panelLight) {
    colour = vec3(0.007,1.27,0.18);
  } else if (id == legend) {
    colour = base*(0.83+0.12*top);
  } else if (id == glass) {
    colour = base*vec3(0.4,1.1,0.7)+0.00065*env;
  } else if (id == rubber || id == recess) {
    colour = base*(0.30+0.42*top)+0.00055*env;
  } else if (id == grip) {
    float across = r.x-0.25*sign(local.x)-0.52*sweep;
    float sheen = exp2(-7.0*across*across)*(0.35+0.65*sky);
    float leather = 0.17*pow(max(0.0,dot(r,fill)),8.0)+0.037*sheen*sky;
    colour = base*(0.12+0.28*top+0.26*sun)+vec3(1.0,0.96,0.94)*(leather+0.007*rim)*(1.0+grain*0.85);
    colour += vec3(0.032*pow(top,4.0))*(1.0+grain);
  } else if (id == carbon) {
    float satin = exp2(-15.0*(r.x-0.17*r.y-sweep)*(r.x-0.17*r.y-sweep));
    colour = base*diffuse+env*(0.003+0.004*sky)*(1.0+weave);
    colour += venue*0.029*satin*(1.0+weave);
  } else if (id == shell) {
    float highlight = pow(max(0.0,dot(r,fill)),32.0);
    float edge = exp2(-31.0*(r.y-0.83)*(r.y-0.83));
    colour = colour*0.73+venue*(0.34*highlight+0.080*edge*sky);
  } else if (id == paddle) {
    // Broad yellow enamel highlights travel around the edge with each pull.
    colour = base*(0.18+0.35*top+0.31*sun)+vec3(1.0,0.62,0.15)*(0.16*soft+0.21*rim);
    colour *= 0.43+0.57*smoothstep(0.05,0.098,abs(local.x));
  } else {
    colour *= 0.72+0.23*rim+0.15*glint;
    if (wheel && id == alloy) {
      colour *= vec3(1.08,1.0,0.91);
      colour += vec3(0.13*top+0.12*top*top);
    }
  }

  if (wheel && (id == shell || id == titanium || id == alloy)) {
    vec3 delta = local-vec3(0.0,0.009,0.021);
    float spill = exp2(-1850.0*dot(delta,delta));
    vec3 thumb = local-vec3(0.074,0.015,0.0);
    spill += 0.56*exp2(-7000.0*dot(thumb,thumb));
    colour += vec3(0.012,0.50,1.0)*spill*(ready ? 0.17 : 0.016);
  } else if (!wheel && id != glass && id != panelLight && id != energy) {
    bool nearby = (local.x < 0.0 ? pu.regs[3].b : pu.regs[3].a) != 0;
    if (nearby) colour += vec3(1.0,0.38,0.055)*0.12*smoothstep(0.27,0.38,abs(local.x))*top;
    float turn = float(pu.regs[3].r)*0.000366519;
    vec2 gripPos = mat2(cos(turn),sin(turn),-sin(turn),cos(turn))*(local.xy-vec2(0,-0.16));
    vec2 shadow = vec2(abs(gripPos.x+0.025*key.x)-0.117,max(0.0,abs(gripPos.y+0.028)-0.068));
    colour *= 1.0-0.72*exp2(-400.0*dot(shadow,shadow));
  }
  if (!wheel && rest.x < 0.0 && point.x > 505.0 && abs(railY)<28.0 && id != energy) {
    // Soft light from just the filled portion on the lip and metal surround.
    float x = 666.0-point.x+0.62*railY;
    float end = 136.0*cx_energy();
    float dx = x-clamp(x,0.0,end);
    float dy = max(0.0,abs(railY)-7.0);
    colour += cx_energy_ramp(min(x,end)/136.0)*0.14*min(end/6.0,1.0)*exp2(-0.026*(dx*dx+dy*dy));
  }
  if (!wheel && point.x > 382.0 && point.x < 538.0 && abs(point.y-729.0)<28.0) {
    // The dash has five short green segments on the left and four on the right.
    float x = 750.0-point.x;
    float y = point.y-734.0+0.135*(x-253.5);
    float pitch = rest.x < 0.0 ? 16.0 : 20.0;
    float first = 253.5+0.5*(pitch-6.0);
    float center = first+clamp(round((x-first)/pitch)*pitch,0.0,80.0-pitch);
    float dx = max(0.0,abs(x-center+0.62*y)-0.5*(pitch-8.0));
    float d2 = dx*dx+y*y;
    colour += vec3(0.025,1.0,0.25)*(0.13*exp2(-0.034*d2)+0.034*exp2(-0.005*d2));
    if (id == panelLight) colour += vec3(0.10,0.22,0.12)*exp2(-0.14*d2);
  }
  if (wheel && point.x>57.0 && point.x<135.0 && abs(point.y)<80.0 &&
      (id == alloy || id == recess || id == titanium || id == shell)) {
    vec3 glow = vec3(0.0);
    for (int i=0; i<7; ++i) {
      float d2 = cx_slot_distance2(point,i);
      glow += cx_arc_lamp(rest.x>0.0,i)*(0.16*exp2(-0.036*d2)+0.074*exp2(-0.007*d2));
    }
    // Keep a dark divider between adjacent lenses.
    colour += glow*(id == recess ? 0.38 : 1.0);
  }
  // The same light passes the far dash before it catches the nearer
  // yoke and grips. Use actual view depth so steering carries the glint.
  float power = float(pu.regs[0].r)*0.001;
  if (power > 0.0) {
    float pulse = float(pu.regs[0].g)*0.001;
    float path = clamp((0.72-v_tc[4].z)*2.0,0.0,1.0);
    float delta = 1.42*(1.0-pulse)-path;
    float wave = exp2(-43.0*delta*delta)*smoothstep(0.0,0.18,pulse);
    vec3 tint = mix(vec3(0.035,0.59,1.0),vec3(0.10,1.0,0.76),smoothstep(0.1,0.68,path));
    if (id == dome) {
      float radius = clamp(uv.x*3.2,0.0,1.0);
      colour += power*(0.50+1.85*pulse)*vec3(0.82,1.45,1.85)*(1.0-radius*radius);
    } else if (id == panelLight) {
      colour += power*(0.51+1.82*wave)*vec3(1.0,1.2,1.9);
    } else if (id == shell || id == alloy || id == titanium || id == carbon || id == grip || id == paddle) {
      // Grazing light from the glass catches the bevels as they turn.
      float edge = pow(max(0.0,dot(n,normalize(vec3(-view.x,0.75,-0.38)))),2.0);
      float shine = 0.003+0.07*edge+0.055*rim+0.025*top*top;
      float wash = (0.25+0.8*metal+0.65*coat)*(0.65+0.86*pulse+6.6*wave);
      colour += tint*power*shine*wash;
    }
  }
  if (phase>=2 && (id == shell || id == titanium || id == alloy || id == carbon || id == grip))
    colour += (phase==3 ? vec3(1.0,0.36,0.035) : vec3(0.10,0.75,1.0))*(0.005+0.095*top*top)*(0.012+metal);
  colour = sqrt(max(colour,vec3(0.0)));
  colour = min(colour,vec3(0.78))+0.22*(1.0-exp(-max(colour-0.78,vec3(0.0))/0.22));
  return ivec4(round(clamp(colour,0.0,1.0)*255.0),255);
}

ivec4 cx_material(uint flags) {
  if ((flags & 128u) != 0u) {
    vec4 ink = v_c0;
    if (v_tc[0].z > 1.5) {
      // Additive plasma with a hot filament, a coloured sheath and a
      // bright leading tip. Feather the filament at native resolution.
      vec2 p = v_tc[0].xy;
      float tip = exp2(-140.0*(p.x-0.84)*(p.x-0.84));
      float w = 0.074+0.085*tip;
      float aa = max(w,0.48*fwidth(p.y));
      float core = exp2(-p.y*p.y/(aa*aa))*w/aa;
      float trail = smoothstep(0.0,0.78,p.x)*(1.0-smoothstep(0.84,1.0,p.x));
      float halo = 0.36*exp2(-19.0*p.y*p.y)+0.13*exp2(-5.5*p.y*p.y);
      ink.rgb = min(vec3(1.0),ink.rgb*halo*(1.0+tip)+vec3(0.88,1.0,1.0)*core);
      ink.a *= trail;
    } else if (v_tc[0].z > 0.5) {
      ink.a *= exp2(-5.6 * dot(v_tc[0].xy,v_tc[0].xy));
    }
    return ivec4(round(255.0 * ink));
  }
  if ((flags & 256u) != 0u) return cx_cockpit();
  if ((flags & 96u) != 0u) return cx_recharge_particle(flags >> 5);
  if ((flags & 16u) != 0u) return cx_exhaust();
  vec2 uv = v_tc[0].xy;
  float coat = v_tc[0].z;
  vec4 pigment = v_c0;
  if ((flags & 2u) != 0u) pigment *= texture(tex[0], uv);
  vec3 base = mix(pow((pigment.rgb + 0.055) / 1.055, vec3(2.4)), pigment.rgb / 12.92,
                  lessThanEqual(pigment.rgb, vec3(0.04045)));
  // The same four liveries as the GX selector. Only change the blue part of the paint,
  // preserving its wear, silver chips, the gold band, stripes, decals and light colours.
  int variant = pu.regs[1].a;
  if (v_c1.a > 0.5 && variant != 0) {
    float blue = max(0.0, base.b - max(base.r, base.g));
    vec3 paint = variant == 1 ? vec3(0.91, 0.015, 0.012) :
                 variant == 2 ? vec3(0.026, 0.58, 0.014) : vec3(0.043, 0.045, 0.053);
    base = mix(base, vec3(base.r) + blue * paint, smoothstep(0.05, 0.5, blue / max(0.001, base.b)));
  }

  vec3 n = normalize(v_tc[1]);
  if ((flags & 4u) != 0u) {
    vec3 bump = texture(tex[1], uv).xyz * 2.0 - 1.0;
    bump.xy *= v_tc[5].z;
    n = normalize(mat3(normalize(v_tc[2]), normalize(v_tc[3]), n) * bump);
  }
  vec3 orm = (flags & 8u) != 0u ? texture(tex[2], uv).rgb : vec3(1.0);
  float metal = v_tc[5].x * orm.b;
  float rough = clamp(v_tc[5].y * orm.g, 0.08, 1.0);
  vec3 v = normalize(v_tc[4]);
  if (dot(n, v) < 0.0) n = -n;  // the hull and cockpit have double-sided materials
  vec3 r = reflect(-v, n);

  // Follow the venue's key light. Broad sky and ground fill keep the silhouette readable in tunnels.
  vec3 l = normalize(v_tc[6]);
  vec3 key = v_tc[7];
  vec3 fill = mix(vec3(0.14, 0.15, 0.21), vec3(0.68, 0.73, 0.93), n.y * 0.5 + 0.5);
  vec3 diffuse = base * (1.0 - 0.70 * metal) * (fill + key * max(dot(n, l), 0.0));

  // Approximate the studio reflections with a cool sky and two strip lights in view space.
  // Rough surfaces broaden and dim the highlights. A separate clear coat retains a narrow glint.
  float blur = rough * rough;
  float gloss = 1.0 - rough;
  vec3 sky = mix(vec3(0.012, 0.016, 0.028), vec3(0.11, 0.18, 0.34), smoothstep(-0.2, 0.4, r.y));
  float roof = 1.0 - smoothstep(0.018, 0.055 + blur, abs(r.x + 0.29 * r.z - 0.21));
  float rim = 1.0 - smoothstep(0.02, 0.075 + blur, abs(r.y - 0.18 * r.x - 0.27));
  vec3 strips = vec3(0.91, 0.96, 1.0) * roof * max(r.y, 0.0) + vec3(0.48, 0.71, 1.0) * rim * abs(r.x);
  float angle = max(0.0, 1.0 - dot(r, l));
  float spec = 1.0 / (1.0 + angle / (0.008 + blur * blur));
  float edge = pow(max(1.0 - dot(n, v), 0.0), 5.0);
  vec3 fresnel = mix(mix(vec3(0.035), base, metal), vec3(1.0), edge * gloss);
  vec3 reflection = fresnel * (sky + gloss * gloss * (3.0 * strips + 6.0 * key * spec * spec));
  reflection += coat * (0.04 + 0.96 * edge) * (sky + 3.0 * strips + key * (8.0 / (1.0 + 500.0 * angle)));

  // Compress the highlights and emissive lamps into the gamma-encoded EFB, then apply game colour effects.
  vec3 linear = (diffuse + reflection) * orm.r + 4.0 * v_c1.rgb;
  vec3 srgb = pow(1.0 - exp2(-1.75 * linear), vec3(0.50));
  vec3 rgb = srgb * vec3(pu.regs[2].rgb) + vec3(pu.regs[1].rgb);
  return ivec4(round(clamp(vec4(rgb, pigment.a * pu.efb.w * 255.0), 0.0, 255.0)));
}
