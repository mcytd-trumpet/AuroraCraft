//! EGL + OpenGL ES 3.2 renderer and the game loop.
//! The render thread owns all GL objects; worker threads only produce CPU data.

use crate::atlas;
use crate::math::*;
use crate::pool::Pool;
use crate::world::*;
use glow::HasContext;
use khronos_egl as egl;
use std::os::raw::c_void;

extern "C" {
    fn dlopen(filename: *const std::os::raw::c_char, flag: i32) -> *mut c_void;
    fn dlsym(handle: *mut c_void, symbol: *const std::os::raw::c_char) -> *mut c_void;
}
use std::collections::{HashMap, HashSet};
use std::sync::atomic::{AtomicBool, AtomicU32, Ordering};
use std::sync::mpsc::channel;
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

pub struct Input {
    pub mx: f32,
    pub mz: f32,
    pub dx: f32,
    pub dy: f32,
    pub jump: bool,
}

pub struct Engine {
    pub running: AtomicBool,
    pub paused: AtomicBool,
    pub mem_budget_kb: AtomicU32,
    pub fps: AtomicU32,
    pub chunk_count: AtomicU32,
    pub triangles: AtomicU32,
    pub mem_kb: AtomicU32,
    pub pos: Mutex<[f32; 3]>,
    pub gl_info: Mutex<String>,
    pub input: Mutex<Input>,
    pub workers: AtomicU32,
}

impl Engine {
    pub fn new(mem_mb: u32, workers: u32) -> Self {
        Self {
            running: AtomicBool::new(true),
            paused: AtomicBool::new(false),
            mem_budget_kb: AtomicU32::new(mem_mb.max(256) * 1024),
            fps: AtomicU32::new(0),
            chunk_count: AtomicU32::new(0),
            triangles: AtomicU32::new(0),
            mem_kb: AtomicU32::new(0),
            pos: Mutex::new([0.0, 80.0, 0.0]),
            gl_info: Mutex::new(String::from("OpenGL ES 3.2")),
            input: Mutex::new(Input {
                mx: 0.0,
                mz: 0.0,
                dx: 0.0,
                dy: 0.0,
                jump: false,
            }),
            workers: AtomicU32::new(workers),
        }
    }

    pub fn take_input(&self) -> Input {
        let mut g = self.input.lock().unwrap();
        let out = Input {
            mx: g.mx,
            mz: g.mz,
            dx: g.dx,
            dy: g.dy,
            jump: g.jump,
        };
        g.dx = 0.0;
        g.dy = 0.0;
        out
    }
}

enum Job {
    Gen { cx: i32, cz: i32, seed: u32 },
    Mesh {
        cx: i32,
        cz: i32,
        center: Chunk,
        nb: [Option<Chunk>; 4],
    },
}

enum Msg {
    Gen {
        cx: i32,
        cz: i32,
        chunk: Chunk,
    },
    Mesh {
        cx: i32,
        cz: i32,
        data: MeshData,
    },
}

struct GpuMesh {
    vao: glow::VertexArray,
    vbo: glow::Buffer,
    ebo: glow::Buffer,
    count: i32,
}

impl GpuMesh {
    unsafe fn upload(gl: &glow::Context, data: &[f32]) -> Option<GpuMesh> {
        if data.is_empty() {
            return None;
        }
        let vao = gl.create_vertex_array().ok()?;
        let vbo = gl.create_buffer().ok()?;
        let ebo = gl.create_buffer().ok()?;
        gl.bind_vertex_array(Some(vao));
        gl.bind_buffer(glow::ARRAY_BUFFER, Some(vbo));
        let bytes = std::slice::from_raw_parts(
            data.as_ptr() as *const u8,
            data.len() * std::mem::size_of::<f32>(),
        );
        gl.buffer_data_u8_slice(glow::ARRAY_BUFFER, bytes, glow::STATIC_DRAW);
        let quads = (data.len() / 7 / 4) as u32;
        let mut idx: Vec<u32> = Vec::with_capacity(quads as usize * 6);
        for q in 0..quads {
            let b = q * 4;
            idx.extend_from_slice(&[b, b + 1, b + 2, b, b + 2, b + 3]);
        }
        let ibytes =
            std::slice::from_raw_parts(idx.as_ptr() as *const u8, idx.len() * 4);
        gl.bind_buffer(glow::ELEMENT_ARRAY_BUFFER, Some(ebo));
        gl.buffer_data_u8_slice(glow::ELEMENT_ARRAY_BUFFER, ibytes, glow::STATIC_DRAW);
        let stride = 7 * 4;
        gl.enable_vertex_attrib_array(0);
        gl.vertex_attrib_pointer_f32(0, 3, glow::FLOAT, false, stride, 0);
        gl.enable_vertex_attrib_array(1);
        gl.vertex_attrib_pointer_f32(1, 2, glow::FLOAT, false, stride, 12);
        gl.enable_vertex_attrib_array(2);
        gl.vertex_attrib_pointer_f32(2, 1, glow::FLOAT, false, stride, 20);
        gl.enable_vertex_attrib_array(3);
        gl.vertex_attrib_pointer_f32(3, 1, glow::FLOAT, false, stride, 24);
        gl.bind_vertex_array(None);
        Some(GpuMesh {
            vao,
            vbo,
            ebo,
            count: idx.len() as i32,
        })
    }

    unsafe fn destroy(&self, gl: &glow::Context) {
        gl.delete_vertex_array(self.vao);
        gl.delete_buffer(self.vbo);
        gl.delete_buffer(self.ebo);
    }
}

struct Entry {
    blocks: Chunk,
    opaque: Option<GpuMesh>,
    water: Option<GpuMesh>,
    tris: u32,
}

struct Player {
    pos: Vec3,
    vel: Vec3,
    yaw: f32,
    pitch: f32,
    on_ground: bool,
}

const VS_TERRAIN: &str = r#"#version 320 es
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in float aLayer;
layout(location = 3) in float aShade;
uniform mat4 uVP;
out vec2 vUV;
out float vLayer;
out float vShade;
out vec3 vWorld;
void main() {
    vUV = aUV;
    vLayer = aLayer;
    vShade = aShade;
    vWorld = aPos;
    gl_Position = uVP * vec4(aPos, 1.0);
}
"#;

const FS_TERRAIN: &str = r#"#version 320 es
precision highp float;
precision highp sampler2DArray;
in vec2 vUV;
in float vLayer;
in float vShade;
in vec3 vWorld;
uniform sampler2DArray uTex;
uniform vec3 uFogColor;
uniform float uFogStart;
uniform float uFogEnd;
uniform vec3 uCam;
out vec4 fragColor;
void main() {
    vec4 c = texture(uTex, vec3(vUV, vLayer));
    if (c.a < 0.05) discard;
    vec3 col = c.rgb * vShade;
    float d = distance(vWorld, uCam);
    float f = clamp((d - uFogStart) / max(uFogEnd - uFogStart, 1.0), 0.0, 1.0);
    col = mix(col, uFogColor, f * f);
    fragColor = vec4(col, c.a);
}
"#;

const VS_SKY: &str = r#"#version 320 es
out vec2 vNdc;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vNdc = p * 2.0 - 1.0;
    gl_Position = vec4(vNdc, 1.0, 1.0);
}
"#;

const FS_SKY: &str = r#"#version 320 es
precision highp float;
in vec2 vNdc;
uniform vec3 uFwd;
uniform vec3 uRight;
uniform vec3 uUp;
uniform float uAspect;
uniform float uTanHalf;
uniform vec3 uSun;
out vec4 fragColor;
void main() {
    vec3 dir = normalize(uFwd + uRight * (vNdc.x * uTanHalf * uAspect) + uUp * (vNdc.y * uTanHalf));
    float y = max(dir.y, 0.0);
    vec3 horizon = vec3(0.72, 0.83, 0.95);
    vec3 zenith = vec3(0.20, 0.44, 0.82);
    vec3 sky = mix(horizon, zenith, pow(y, 0.55));
    float sun = pow(max(dot(dir, uSun), 0.0), 380.0);
    sky += vec3(1.0, 0.93, 0.74) * sun * 1.1;
    float glow = pow(max(dot(dir, uSun), 0.0), 8.0);
    sky += vec3(1.0, 0.85, 0.6) * glow * 0.10;
    fragColor = vec4(sky, 1.0);
}
"#;

fn compile(gl: &glow::Context, vs: &str, fs: &str) -> Result<glow::Program, String> {
    unsafe {
        let program = gl.create_program().map_err(|e| e.to_string())?;
        let mut shaders = Vec::new();
        for (kind, src) in [(glow::VERTEX_SHADER, vs), (glow::FRAGMENT_SHADER, fs)] {
            let sh = gl.create_shader(kind).map_err(|e| e.to_string())?;
            gl.shader_source(sh, src);
            gl.compile_shader(sh);
            if !gl.get_shader_compile_status(sh) {
                let log = gl.get_shader_info_log(sh);
                return Err(format!("shader: {log}"));
            }
            gl.attach_shader(program, sh);
            shaders.push(sh);
        }
        gl.link_program(program);
        if !gl.get_program_link_status(program) {
            let log = gl.get_program_info_log(program);
            return Err(format!("link: {log}"));
        }
        for sh in shaders {
            gl.detach_shader(program, sh);
            gl.delete_shader(sh);
        }
        Ok(program)
    }
}

pub fn run(
    engine: Arc<Engine>,
    native_window: *mut std::ffi::c_void,
    w: i32,
    h: i32,
    seed: u32,
    render_dist: i32,
) {
    if let Err(e) = render_loop(engine.clone(), native_window, w, h, seed, render_dist) {
        *engine.gl_info.lock().unwrap() = format!("渲染失败: {e}");
        engine.running.store(false, Ordering::SeqCst);
    }
}

fn render_loop(
    engine: Arc<Engine>,
    native_window: *mut std::ffi::c_void,
    width: i32,
    height: i32,
    seed: u32,
    render_dist: i32,
) -> Result<(), String> {
    let egl = unsafe {
        egl::DynamicInstance::<egl::EGL1_5>::load_required()
            .map_err(|e| format!("libEGL 加载失败: {e:?}"))?
    };
    let display = unsafe { egl.get_display(egl::DEFAULT_DISPLAY) }.ok_or("eglGetDisplay 失败")?;
    egl.initialize(display).map_err(|e| format!("eglInitialize: {e:?}"))?;
    let cfg_attrs = [
        egl::SURFACE_TYPE,
        egl::WINDOW_BIT,
        egl::RENDERABLE_TYPE,
        egl::OPENGL_ES3_BIT,
        egl::RED_SIZE,
        8,
        egl::GREEN_SIZE,
        8,
        egl::BLUE_SIZE,
        8,
        egl::ALPHA_SIZE,
        8,
        egl::DEPTH_SIZE,
        24,
        egl::NONE,
    ];
    let mut configs = Vec::new();
    egl.choose_config(display, &cfg_attrs, &mut configs)
        .map_err(|e| format!("eglChooseConfig: {e:?}"))?;
    let config = *configs.first().ok_or("没有可用的 EGL 配置")?;
    let ctx_attrs = [
        egl::CONTEXT_MAJOR_VERSION,
        3,
        egl::CONTEXT_MINOR_VERSION,
        2,
        egl::NONE,
    ];
    let context = match egl.create_context(display, config, None, &ctx_attrs) {
        Ok(c) => c,
        Err(_) => {
            let legacy = [egl::CONTEXT_CLIENT_VERSION, 3, egl::NONE];
            egl.create_context(display, config, None, &legacy)
                .map_err(|e| format!("eglCreateContext: {e:?}"))?
        }
    };
    let surface = unsafe {
        egl.create_window_surface(display, config, native_window, None)
            .map_err(|e| format!("eglCreateWindowSurface: {e:?}"))?
    };
    egl.make_current(display, Some(surface), Some(surface), Some(context))
        .map_err(|e| format!("eglMakeCurrent: {e:?}"))?;
    let _ = egl.swap_interval(display, 1);

    // Some mobile drivers only expose core GL entry points through dlsym.
    let gles_lib = unsafe {
        dlopen(
            b"libGLESv3.so\0".as_ptr() as *const std::os::raw::c_char,
            2, // RTLD_NOW
        )
    };
    let gl = unsafe {
        glow::Context::from_loader_function(|s| {
            if let Some(f) = egl.get_proc_address(s) {
                return f as *const _;
            }
            if !gles_lib.is_null() {
                if let Ok(name) = std::ffi::CString::new(s) {
                    let p = dlsym(gles_lib, name.as_ptr());
                    if !p.is_null() {
                        return p as *const _;
                    }
                }
            }
            std::ptr::null()
        })
    };
    unsafe {
        let version = gl.get_parameter_string(glow::VERSION);
        let renderer = gl.get_parameter_string(glow::RENDERER);
        *engine.gl_info.lock().unwrap() = format!("{version} · {renderer}");
    }
    let terrain = compile(&gl, VS_TERRAIN, FS_TERRAIN)?;
    let sky = compile(&gl, VS_SKY, FS_SKY)?;

    let (u_vp, u_tex, u_fog_color, u_fog_start, u_fog_end, u_cam) = unsafe {
        (
            gl.get_uniform_location(terrain, "uVP"),
            gl.get_uniform_location(terrain, "uTex"),
            gl.get_uniform_location(terrain, "uFogColor"),
            gl.get_uniform_location(terrain, "uFogStart"),
            gl.get_uniform_location(terrain, "uFogEnd"),
            gl.get_uniform_location(terrain, "uCam"),
        )
    };
    let (u_fwd, u_right, u_up, u_aspect, u_tan, u_sun) = unsafe {
        (
            gl.get_uniform_location(sky, "uFwd"),
            gl.get_uniform_location(sky, "uRight"),
            gl.get_uniform_location(sky, "uUp"),
            gl.get_uniform_location(sky, "uAspect"),
            gl.get_uniform_location(sky, "uTanHalf"),
            gl.get_uniform_location(sky, "uSun"),
        )
    };

    let tex = unsafe {
        let t = gl.create_texture().map_err(|e| e.to_string())?;
        gl.bind_texture(glow::TEXTURE_2D_ARRAY, Some(t));
        let data = atlas::build();
        gl.tex_image_3d(
            glow::TEXTURE_2D_ARRAY,
            0,
            glow::RGBA8 as i32,
            16,
            16,
            LAYER_COUNT,
            0,
            glow::RGBA,
            glow::UNSIGNED_BYTE,
            glow::PixelUnpackData::Slice(Some(&data)),
        );
        gl.tex_parameter_i32(glow::TEXTURE_2D_ARRAY, glow::TEXTURE_MIN_FILTER, glow::NEAREST as i32);
        gl.tex_parameter_i32(glow::TEXTURE_2D_ARRAY, glow::TEXTURE_MAG_FILTER, glow::NEAREST as i32);
        gl.tex_parameter_i32(glow::TEXTURE_2D_ARRAY, glow::TEXTURE_WRAP_S, glow::REPEAT as i32);
        gl.tex_parameter_i32(glow::TEXTURE_2D_ARRAY, glow::TEXTURE_WRAP_T, glow::REPEAT as i32);
        t
    };
    let sky_vao = unsafe { gl.create_vertex_array().map_err(|e| e.to_string())? };

    unsafe {
        gl.enable(glow::DEPTH_TEST);
        gl.depth_func(glow::LEQUAL);
        gl.enable(glow::CULL_FACE);
        gl.cull_face(glow::BACK);
        gl.front_face(glow::CCW);
    }

    let render_dist = render_dist.clamp(2, 16);
    let spawn_h = height_at(0, 0, seed).max(SEA + 2) as f32;
    let mut player = Player {
        pos: Vec3::new(0.5, spawn_h + 2.0, 0.5),
        vel: Vec3::new(0.0, 0.0, 0.0),
        yaw: 0.6,
        pitch: -0.15,
        on_ground: false,
    };

    let (tx, rx) = channel::<Msg>();
    let cores = std::thread::available_parallelism()
        .map(|n| n.get() as u32)
        .unwrap_or(4);
    let workers = cores.saturating_sub(1).clamp(1, 8);
    engine.workers.store(workers, Ordering::Relaxed);
    let pool = Pool::<Job, Msg>::new(workers as usize, tx, move |job| match job {
        Job::Gen { cx, cz, seed } => Msg::Gen {
            cx,
            cz,
            chunk: generate(cx, cz, seed),
        },
        Job::Mesh {
            cx,
            cz,
            center,
            nb,
        } => {
            let pad = Padded::new(&center, [nb[0].as_ref(), nb[1].as_ref(), nb[2].as_ref(), nb[3].as_ref()]);
            let data = mesh(&pad, cx * CHUNK as i32, cz * CHUNK as i32);
            Msg::Mesh { cx, cz, data }
        }
    });

    let mut chunks: HashMap<(i32, i32), Entry> = HashMap::new();
    let mut pending: HashSet<(i32, i32)> = HashSet::new();
    let mut meshing: HashSet<(i32, i32)> = HashSet::new();
    let mut last = Instant::now();
    let mut frames: u32 = 0;
    let mut fps_t = Instant::now();
    let mut fps: u32;

    let sun = Vec3::new(0.42, 0.78, 0.32).normalize();

    while engine.running.load(Ordering::Relaxed) {
        if engine.paused.load(Ordering::Relaxed) {
            std::thread::sleep(Duration::from_millis(30));
            last = Instant::now();
            continue;
        }
        let now = Instant::now();
        let dt = (now - last).as_secs_f32().min(0.06);
        last = now;

        // ---- consume worker results ----
        let mut rebuilt = false;
        loop {
            match rx.try_recv() {
                Ok(Msg::Gen { cx, cz, chunk }) => {
                    pending.remove(&(cx, cz));
                    chunks.insert(
                        (cx, cz),
                        Entry {
                            blocks: chunk,
                            opaque: None,
                            water: None,
                            tris: 0,
                        },
                    );
                    rebuilt = true;
                }
                Ok(Msg::Mesh { cx, cz, data }) => {
                    meshing.remove(&(cx, cz));
                    if let Some(e) = chunks.get_mut(&(cx, cz)) {
                        unsafe {
                            if let Some(m) = e.opaque.take() {
                                m.destroy(&gl);
                            }
                            if let Some(m) = e.water.take() {
                                m.destroy(&gl);
                            }
                            e.opaque = GpuMesh::upload(&gl, &data.opaque);
                            e.water = GpuMesh::upload(&gl, &data.water);
                            e.tris = data.triangles;
                        }
                    }
                }
                Err(_) => break,
            }
        }

        // ---- input / physics ----
        let inp = engine.take_input();
        player.yaw -= inp.dx * 0.0028;
        player.pitch = (player.pitch - inp.dy * 0.0028).clamp(-1.52, 1.52);
        let foot_cx = (player.pos.x / CHUNK as f32).floor() as i32;
        let foot_cz = (player.pos.z / CHUNK as f32).floor() as i32;
        if chunks.contains_key(&(foot_cx, foot_cz)) {
            step_player(&mut player, &inp, dt, &chunks);
        }

        // ---- stream chunks ----
        let pcx = (player.pos.x / CHUNK as f32).floor() as i32;
        let pcz = (player.pos.z / CHUNK as f32).floor() as i32;
        let r = render_dist;
        if rebuilt || (frames % 12) == 0 {
            for dz in -r..=r {
                for dx in -r..=r {
                    if dx * dx + dz * dz > r * r + r {
                        continue;
                    }
                    let key = (pcx + dx, pcz + dz);
                    if chunks.contains_key(&key) || pending.contains(&key) {
                        continue;
                    }
                    if pending.len() > 24 {
                        continue;
                    }
                    pending.insert(key);
                    pool.submit(Job::Gen {
                        cx: key.0,
                        cz: key.1,
                        seed,
                    });
                }
            }
            // queue meshes for chunks whose four neighbours are loaded
            for (&key, e) in chunks.iter() {
                if e.opaque.is_some() || meshing.contains(&key) {
                    continue;
                }
                let (cx, cz) = key;
                let n = [
                    chunks.get(&(cx - 1, cz)),
                    chunks.get(&(cx + 1, cz)),
                    chunks.get(&(cx, cz - 1)),
                    chunks.get(&(cx, cz + 1)),
                ];
                if n.iter().any(|x| x.is_none()) {
                    continue;
                }
                meshing.insert(key);
                let center = e.blocks.clone();
                let nb = [
                    n[0].map(|x| x.blocks.clone()),
                    n[1].map(|x| x.blocks.clone()),
                    n[2].map(|x| x.blocks.clone()),
                    n[3].map(|x| x.blocks.clone()),
                ];
                if !pool.submit(Job::Mesh {
                    cx,
                    cz,
                    center,
                    nb,
                }) {
                    meshing.remove(&key);
                }
            }
            // unload distant chunks
            let mut drop_keys = Vec::new();
            for &key in chunks.keys() {
                let dx = key.0 - pcx;
                let dz = key.1 - pcz;
                if dx * dx + dz * dz > (r + 3) * (r + 3) {
                    drop_keys.push(key);
                }
            }
            for key in drop_keys {
                if let Some(e) = chunks.remove(&key) {
                    unsafe {
                        if let Some(m) = e.opaque {
                            m.destroy(&gl);
                        }
                        if let Some(m) = e.water {
                            m.destroy(&gl);
                        }
                    }
                }
            }
        }

        // ---- memory budget: drop farthest meshed chunks when over budget ----
        let mut mem_kb: u64 = 0;
        for e in chunks.values() {
            mem_kb += 32;
            if let Some(m) = &e.opaque {
                mem_kb += m.count as u64 * 4 / 3 / 1024;
            }
            if let Some(m) = &e.water {
                mem_kb += m.count as u64 * 4 / 3 / 1024;
            }
        }
        let budget_now = engine.mem_budget_kb.load(Ordering::Relaxed) as u64;
        if mem_kb > budget_now {
            let mut far: Vec<(i32, (i32, i32))> = chunks
                .iter()
                .filter(|(_, e)| e.opaque.is_some())
                .map(|(&k, _)| {
                    let dx = k.0 - pcx;
                    let dz = k.1 - pcz;
                    (dx * dx + dz * dz, k)
                })
                .collect();
            far.sort_by(|a, b| b.0.cmp(&a.0));
            for (_, key) in far {
                if mem_kb <= budget_now {
                    break;
                }
                if let Some(e) = chunks.remove(&key) {
                    if let Some(m) = e.opaque {
                        unsafe { m.destroy(&gl) };
                        mem_kb = mem_kb.saturating_sub(m.count as u64 * 4 / 3 / 1024 + 32);
                    }
                    if let Some(m) = e.water {
                        unsafe { m.destroy(&gl) };
                    }
                }
            }
        }
        engine.mem_kb.store(mem_kb.min(u32::MAX as u64) as u32, Ordering::Relaxed);

        // ---- draw ----
        unsafe {
            gl.viewport(0, 0, width, height);
            gl.clear_color(0.55, 0.72, 0.9, 1.0);
            gl.clear(glow::COLOR_BUFFER_BIT | glow::DEPTH_BUFFER_BIT);

            let aspect = width as f32 / height.max(1) as f32;
            let eye = player.pos.add(Vec3::new(0.0, 1.62, 0.0));
            let cp = player.pitch.cos();
            let fwd = Vec3::new(
                -player.yaw.sin() * cp,
                player.pitch.sin(),
                -player.yaw.cos() * cp,
            )
            .normalize();
            let right = Vec3::new(player.yaw.cos(), 0.0, -player.yaw.sin());
            let up = right.cross(fwd).normalize();
            let fov = 70f32.to_radians();
            let tan_half = (fov * 0.5).tan();
            let far = (r as f32 * 16.0).max(64.0) + 48.0;
            let proj = Mat4::perspective(fov, aspect, 0.08, far);
            let view = Mat4::look_at(eye, eye.add(fwd), Vec3::new(0.0, 1.0, 0.0));
            let vp = proj.mul(&view);

            // sky
            gl.disable(glow::DEPTH_TEST);
            gl.depth_mask(false);
            gl.use_program(Some(sky));
            gl.uniform_3_f32(u_fwd.as_ref(), fwd.x, fwd.y, fwd.z);
            gl.uniform_3_f32(u_right.as_ref(), right.x, right.y, right.z);
            gl.uniform_3_f32(u_up.as_ref(), up.x, up.y, up.z);
            gl.uniform_1_f32(u_aspect.as_ref(), aspect);
            gl.uniform_1_f32(u_tan.as_ref(), tan_half);
            gl.uniform_3_f32(u_sun.as_ref(), sun.x, sun.y, sun.z);
            gl.bind_vertex_array(Some(sky_vao));
            gl.draw_arrays(glow::TRIANGLES, 0, 3);

            gl.enable(glow::DEPTH_TEST);
            gl.depth_mask(true);
            gl.enable(glow::CULL_FACE);

            let planes = vp.frustum_planes();
            gl.use_program(Some(terrain));
            gl.active_texture(glow::TEXTURE0);
            gl.bind_texture(glow::TEXTURE_2D_ARRAY, Some(tex));
            gl.uniform_1_i32(u_tex.as_ref(), 0);
            gl.uniform_matrix_4_f32_slice(u_vp.as_ref(), false, &vp.0);
            gl.uniform_3_f32(u_cam.as_ref(), eye.x, eye.y, eye.z);
            gl.uniform_3_f32(u_fog_color.as_ref(), 0.70, 0.82, 0.94);
            gl.uniform_1_f32(u_fog_start.as_ref(), r as f32 * 9.0);
            gl.uniform_1_f32(u_fog_end.as_ref(), far * 0.95);

            let mut drawn_tris = 0u32;
            for (&(cx, cz), e) in chunks.iter() {
                let min = Vec3::new(
                    (cx * CHUNK as i32) as f32,
                    0.0,
                    (cz * CHUNK as i32) as f32,
                );
                let max = Vec3::new(min.x + 16.0, HEIGHT as f32, min.z + 16.0);
                if !aabb_in_frustum(&planes, min, max) {
                    continue;
                }
                if let Some(m) = &e.opaque {
                    gl.bind_vertex_array(Some(m.vao));
                    gl.draw_elements(glow::TRIANGLES, m.count, glow::UNSIGNED_INT, 0);
                    drawn_tris += e.tris;
                }
            }
            // transparent water pass
            gl.enable(glow::BLEND);
            gl.blend_func(glow::SRC_ALPHA, glow::ONE_MINUS_SRC_ALPHA);
            gl.depth_mask(false);
            for (&(cx, cz), e) in chunks.iter() {
                let min = Vec3::new(
                    (cx * CHUNK as i32) as f32,
                    0.0,
                    (cz * CHUNK as i32) as f32,
                );
                let max = Vec3::new(min.x + 16.0, HEIGHT as f32, min.z + 16.0);
                if !aabb_in_frustum(&planes, min, max) {
                    continue;
                }
                if let Some(m) = &e.water {
                    gl.bind_vertex_array(Some(m.vao));
                    gl.draw_elements(glow::TRIANGLES, m.count, glow::UNSIGNED_INT, 0);
                }
            }
            gl.depth_mask(true);
            gl.disable(glow::BLEND);
            gl.bind_vertex_array(None);

            engine.chunk_count.store(chunks.len() as u32, Ordering::Relaxed);
            engine.triangles.store(drawn_tris, Ordering::Relaxed);
            if let Ok(mut p) = engine.pos.lock() {
                *p = [player.pos.x, player.pos.y, player.pos.z];
            }
        }

        if egl.swap_buffers(display, surface).is_err() {
            break;
        }
        frames += 1;
        if fps_t.elapsed().as_secs_f32() >= 1.0 {
            fps = frames;
            frames = 0;
            fps_t = Instant::now();
            engine.fps.store(fps, Ordering::Relaxed);
        }
    }

    unsafe {
        gl.delete_program(terrain);
        gl.delete_program(sky);
        gl.delete_texture(tex);
        gl.delete_vertex_array(sky_vao);
        for (_, e) in chunks.iter() {
            if let Some(m) = &e.opaque {
                m.destroy(&gl);
            }
            if let Some(m) = &e.water {
                m.destroy(&gl);
            }
        }
    }
    let _ = egl.destroy_surface(display, surface);
    let _ = egl.destroy_context(display, context);
    let _ = egl.terminate(display);
    engine.running.store(false, Ordering::SeqCst);
    Ok(())
}

fn block_at(chunks: &HashMap<(i32, i32), Entry>, x: i32, y: i32, z: i32) -> u8 {
    if y < 0 || y >= HEIGHT as i32 {
        return AIR;
    }
    let cx = x.div_euclid(CHUNK as i32);
    let cz = z.div_euclid(CHUNK as i32);
    if let Some(e) = chunks.get(&(cx, cz)) {
        let lx = x.rem_euclid(CHUNK as i32) as usize;
        let lz = z.rem_euclid(CHUNK as i32) as usize;
        return e.blocks.blocks[idx(lx, y as usize, lz)];
    }
    AIR
}

fn collides(chunks: &HashMap<(i32, i32), Entry>, pos: Vec3) -> bool {
    const HALF: f32 = 0.3;
    const HEIGHT_P: f32 = 1.8;
    let x0 = (pos.x - HALF).floor() as i32;
    let x1 = (pos.x + HALF).floor() as i32;
    let y0 = pos.y.floor() as i32;
    let y1 = (pos.y + HEIGHT_P).floor() as i32;
    let z0 = (pos.z - HALF).floor() as i32;
    let z1 = (pos.z + HALF).floor() as i32;
    for y in y0..=y1 {
        for z in z0..=z1 {
            for x in x0..=x1 {
                if is_solid(block_at(chunks, x, y, z)) {
                    return true;
                }
            }
        }
    }
    false
}

fn step_player(
    p: &mut Player,
    inp: &Input,
    dt: f32,
    chunks: &HashMap<(i32, i32), Entry>,
) {
    let in_water = block_at(chunks, p.pos.x.floor() as i32, (p.pos.y + 0.4).floor() as i32, p.pos.z.floor() as i32) == WATER;
    let speed = if in_water { 3.2 } else { 4.6 };
    let fwd = Vec3::new(-p.yaw.sin(), 0.0, -p.yaw.cos());
    let right = Vec3::new(p.yaw.cos(), 0.0, -p.yaw.sin());
    let mut wish = fwd.mul(inp.mz).add(right.mul(inp.mx));
    let len = wish.length();
    if len > 1.0 {
        wish = wish.mul(1.0 / len);
    }
    p.vel.x = wish.x * speed;
    p.vel.z = wish.z * speed;
    if inp.jump {
        if p.on_ground {
            p.vel.y = 8.2;
            p.on_ground = false;
        } else if in_water {
            p.vel.y = 3.2;
        }
    }
    p.vel.y -= if in_water { 8.0 } else { 24.0 } * dt;
    if in_water && p.vel.y < -3.0 {
        p.vel.y = -3.0;
    }
    p.vel.y = p.vel.y.max(-48.0);

    // axis by axis collision
    let dx = p.vel.x * dt;
    let old = p.pos;
    p.pos.x += dx;
    if collides(chunks, p.pos) {
        p.pos.x = old.x;
    }
    let dz = p.vel.z * dt;
    p.pos.z += dz;
    if collides(chunks, p.pos) {
        p.pos.z = old.z;
    }
    let dy = p.vel.y * dt;
    p.pos.y += dy;
    p.on_ground = false;
    if collides(chunks, p.pos) {
        p.pos.y = old.y;
        if p.vel.y < 0.0 {
            p.on_ground = true;
        }
        p.vel.y = 0.0;
    }
    if p.pos.y < -8.0 {
        let h = height_at(0, 0, 1).max(SEA + 2) as f32;
        p.pos = Vec3::new(0.5, h + 2.0, 0.5);
        p.vel = Vec3::new(0.0, 0.0, 0.0);
    }
}
