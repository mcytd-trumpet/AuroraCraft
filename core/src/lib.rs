//! JNI surface of the AuroraCraft native core.

mod atlas;
mod engine;
mod math;
mod pool;
mod world;

use jni::objects::{JClass, JObject, JString};
use jni::sys::{jboolean, jfloat, jint, jlong, jstring, JNI_FALSE, JNI_TRUE};
use jni::JNIEnv;
use std::sync::atomic::Ordering;
use std::sync::{Arc, Mutex};
use std::thread::JoinHandle;

static ENGINE: Mutex<Option<Arc<engine::Engine>>> = Mutex::new(None);
static THREAD: Mutex<Option<JoinHandle<()>>> = Mutex::new(None);
static LAST_SEED: Mutex<u32> = Mutex::new(1337);

#[link(name = "android")]
extern "C" {
    fn ANativeWindow_fromSurface(
        env: *mut std::ffi::c_void,
        surface: *mut std::ffi::c_void,
    ) -> *mut std::ffi::c_void;
    fn ANativeWindow_release(window: *mut std::ffi::c_void);
}

fn engine_ref() -> Option<Arc<engine::Engine>> {
    ENGINE.lock().ok().and_then(|g| g.clone())
}

#[no_mangle]
pub extern "system" fn Java_com_auroracraft_launcher_core_NativeBridge_startGame<'local>(
    env: JNIEnv<'local>,
    _class: JClass<'local>,
    surface: JObject<'local>,
    _instance: JString<'local>,
    mem_mb: jint,
    render_dist: jint,
    seed: jlong,
    width: jint,
    height: jint,
) -> jboolean {
    if let Some(e) = engine_ref() {
        if e.running.load(Ordering::SeqCst) {
            return JNI_TRUE;
        }
    }
    let raw_env = env.get_native_interface() as *mut std::ffi::c_void;
    let raw_surface = surface.as_raw() as *mut std::ffi::c_void;
    let win = unsafe { ANativeWindow_fromSurface(raw_env, raw_surface) };
    if win.is_null() {
        return JNI_FALSE;
    }
    let workers = std::thread::available_parallelism()
        .map(|n| n.get() as u32)
        .unwrap_or(4);
    let eng = Arc::new(engine::Engine::new(mem_mb.max(256) as u32, workers));
    if let Ok(mut g) = ENGINE.lock() {
        *g = Some(eng.clone());
    }
    if let Ok(mut s) = LAST_SEED.lock() {
        *s = seed as u32;
    }
    let win_addr = win as usize;
    let spawned = std::thread::Builder::new()
        .name("ac-render".into())
        .spawn(move || {
            let win = win_addr as *mut std::ffi::c_void;
            engine::run(
                eng,
                win,
                width.max(1),
                height.max(1),
                seed as u32,
                render_dist.max(2),
            );
            unsafe { ANativeWindow_release(win) };
        });
    match spawned {
        Ok(handle) => {
            if let Ok(mut t) = THREAD.lock() {
                *t = Some(handle);
            }
            JNI_TRUE
        }
        Err(_) => {
            unsafe { ANativeWindow_release(win) };
            if let Some(e) = engine_ref() {
                e.running.store(false, Ordering::SeqCst);
            }
            JNI_FALSE
        }
    }
}

#[no_mangle]
pub extern "system" fn Java_com_auroracraft_launcher_core_NativeBridge_stopGame(
    _env: JNIEnv,
    _class: JClass,
) {
    if let Some(e) = engine_ref() {
        e.running.store(false, Ordering::SeqCst);
    }
    let handle = THREAD.lock().ok().and_then(|mut g| g.take());
    if let Some(h) = handle {
        let _ = h.join();
    }
}

#[no_mangle]
pub extern "system" fn Java_com_auroracraft_launcher_core_NativeBridge_isRunning(
    _env: JNIEnv,
    _class: JClass,
) -> jboolean {
    match engine_ref() {
        Some(e) if e.running.load(Ordering::SeqCst) => JNI_TRUE,
        _ => JNI_FALSE,
    }
}

#[no_mangle]
pub extern "system" fn Java_com_auroracraft_launcher_core_NativeBridge_setMove(
    _env: JNIEnv,
    _class: JClass,
    x: jfloat,
    z: jfloat,
) {
    if let Some(e) = engine_ref() {
        if let Ok(mut i) = e.input.lock() {
            i.mx = x;
            i.mz = z;
        }
    }
}

#[no_mangle]
pub extern "system" fn Java_com_auroracraft_launcher_core_NativeBridge_addLook(
    _env: JNIEnv,
    _class: JClass,
    dx: jfloat,
    dy: jfloat,
) {
    if let Some(e) = engine_ref() {
        if let Ok(mut i) = e.input.lock() {
            i.dx += dx;
            i.dy += dy;
        }
    }
}

#[no_mangle]
pub extern "system" fn Java_com_auroracraft_launcher_core_NativeBridge_setJump(
    _env: JNIEnv,
    _class: JClass,
    down: jboolean,
) {
    if let Some(e) = engine_ref() {
        if let Ok(mut i) = e.input.lock() {
            i.jump = down == JNI_TRUE;
        }
    }
}

#[no_mangle]
pub extern "system" fn Java_com_auroracraft_launcher_core_NativeBridge_setPaused(
    _env: JNIEnv,
    _class: JClass,
    paused: jboolean,
) {
    if let Some(e) = engine_ref() {
        e.paused.store(paused == JNI_TRUE, Ordering::SeqCst);
    }
}

#[no_mangle]
pub extern "system" fn Java_com_auroracraft_launcher_core_NativeBridge_setMemory(
    _env: JNIEnv,
    _class: JClass,
    mb: jint,
) {
    if let Some(e) = engine_ref() {
        e.mem_budget_kb
            .store((mb.max(256) as u32) * 1024, Ordering::SeqCst);
    }
}

#[no_mangle]
pub extern "system" fn Java_com_auroracraft_launcher_core_NativeBridge_stats<'local>(
    env: JNIEnv<'local>,
    _class: JClass<'local>,
) -> jstring {
    let s = match engine_ref() {
        Some(e) => {
            let p = e.pos.lock().map(|p| *p).unwrap_or([0.0; 3]);
            format!(
                "fps={};chunks={};tris={};mem={};x={:.1};y={:.1};z={:.1};workers={};run={}",
                e.fps.load(Ordering::Relaxed),
                e.chunk_count.load(Ordering::Relaxed),
                e.triangles.load(Ordering::Relaxed),
                e.mem_kb.load(Ordering::Relaxed) / 1024,
                p[0],
                p[1],
                p[2],
                e.workers.load(Ordering::Relaxed),
                if e.running.load(Ordering::SeqCst) { 1 } else { 0 }
            )
        }
        None => String::from("fps=0;chunks=0;tris=0;mem=0;x=0;y=0;z=0;workers=0;run=0"),
    };
    env.new_string(s)
        .map(|s| s.into_raw())
        .unwrap_or(std::ptr::null_mut())
}

#[no_mangle]
pub extern "system" fn Java_com_auroracraft_launcher_core_NativeBridge_glVersion<'local>(
    env: JNIEnv<'local>,
    _class: JClass<'local>,
) -> jstring {
    let s = engine_ref()
        .and_then(|e| e.gl_info.lock().ok().map(|s| s.clone()))
        .unwrap_or_else(|| String::from("OpenGL ES 3.2"));
    env.new_string(s)
        .map(|s| s.into_raw())
        .unwrap_or(std::ptr::null_mut())
}

#[no_mangle]
pub extern "system" fn Java_com_auroracraft_launcher_core_NativeBridge_workerCount(
    _env: JNIEnv,
    _class: JClass,
) -> jint {
    engine_ref()
        .map(|e| e.workers.load(Ordering::Relaxed) as jint)
        .unwrap_or_else(|| {
            std::thread::available_parallelism()
                .map(|n| n.get() as jint)
                .unwrap_or(4)
        })
}

#[no_mangle]
pub extern "system" fn Java_com_auroracraft_launcher_core_NativeBridge_coreVersion<'local>(
    env: JNIEnv<'local>,
    _class: JClass<'local>,
) -> jstring {
    let s = format!("auroracraft-core {} ({})", env!("CARGO_PKG_VERSION"), std::env::consts::ARCH);
    env.new_string(s)
        .map(|s| s.into_raw())
        .unwrap_or(std::ptr::null_mut())
}
