//! Procedural 16x16 texture atlas (array texture) so the game ships with no
//! binary assets at all.

use crate::world::LAYER_COUNT;

const S: usize = 16;

fn hash(x: i32, y: i32, layer: i32) -> u32 {
    let mut h = (x as u32).wrapping_mul(0x85eb_ca6b)
        ^ (y as u32).wrapping_mul(0xc2b2_ae35)
        ^ (layer as u32).wrapping_mul(0x27d4_eb2d);
    h ^= h >> 13;
    h = h.wrapping_mul(0x5bd1_e995);
    h ^ (h >> 15)
}

fn noise(x: i32, y: i32, layer: i32) -> f32 {
    (hash(x, y, layer) & 0xff) as f32 / 255.0
}

fn put(buf: &mut [u8], layer: i32, x: i32, y: i32, r: u8, g: u8, b: u8, a: u8) {
    let i = ((layer as usize * S * S + y as usize * S + x as usize) * 4) as usize;
    if i + 3 < buf.len() {
        buf[i] = r;
        buf[i + 1] = g;
        buf[i + 2] = b;
        buf[i + 3] = a;
    }
}

fn shade(base: (u8, u8, u8), f: f32) -> (u8, u8, u8) {
    (
        (base.0 as f32 * f).clamp(0.0, 255.0) as u8,
        (base.1 as f32 * f).clamp(0.0, 255.0) as u8,
        (base.2 as f32 * f).clamp(0.0, 255.0) as u8,
    )
}

pub fn build() -> Vec<u8> {
    let mut buf = vec![0u8; S * S * 4 * LAYER_COUNT as usize];
    for y in 0..S as i32 {
        for x in 0..S as i32 {
            let n = noise(x, y, 1);
            // 0 grass top
            let g = shade((106, 170, 64), 0.86 + n * 0.28);
            put(&mut buf, 0, x, y, g.0, g.1, g.2, 255);
            // 1 grass side (dirt with a jagged grass rim)
            let rim = 3 + (noise(x, 0, 2) * 2.0) as i32;
            if y < rim {
                let gg = shade((96, 158, 58), 0.88 + n * 0.22);
                put(&mut buf, 1, x, y, gg.0, gg.1, gg.2, 255);
            } else {
                let d = shade((134, 96, 67), 0.82 + n * 0.3);
                put(&mut buf, 1, x, y, d.0, d.1, d.2, 255);
            }
            // 2 dirt
            let d = shade((134, 96, 67), 0.8 + n * 0.33);
            put(&mut buf, 2, x, y, d.0, d.1, d.2, 255);
            // 3 stone
            let st = shade((128, 128, 132), 0.82 + n * 0.3);
            put(&mut buf, 3, x, y, st.0, st.1, st.2, 255);
            // 4 sand
            let sa = shade((219, 207, 163), 0.9 + n * 0.18);
            put(&mut buf, 4, x, y, sa.0, sa.1, sa.2, 255);
            // 5 log side
            let ring = ((y as f32 * 0.9).sin() * 0.5 + 0.5) * 0.15 + 0.85;
            let lg = shade((104, 78, 47), ring + n * 0.1);
            put(&mut buf, 5, x, y, lg.0, lg.1, lg.2, 255);
            // 6 log top
            let dx = x as f32 - 7.5;
            let dy = y as f32 - 7.5;
            let r = (dx * dx + dy * dy).sqrt();
            let ring = if (r * 1.6).sin() > 0.0 { 1.0 } else { 0.86 };
            let lt = shade((160, 126, 82), ring);
            put(&mut buf, 6, x, y, lt.0, lt.1, lt.2, 255);
            // 7 leaves
            let leaf = 0.62 + n * 0.5;
            let lf = shade((58, 122, 44), leaf);
            put(&mut buf, 7, x, y, lf.0, lf.1, lf.2, 255);
            // 8 water
            let w = 0.82 + n * 0.18;
            let wc = shade((58, 120, 216), w);
            put(&mut buf, 8, x, y, wc.0, wc.1, wc.2, 235);
            // 9 planks
            let seam = if y % 5 == 0 { 0.7 } else { 0.98 };
            let pl = shade((176, 140, 88), seam * (0.92 + n * 0.12));
            put(&mut buf, 9, x, y, pl.0, pl.1, pl.2, 255);
            // 10 cobble
            let c = 0.72 + noise(x / 2, y / 2, 10) * 0.5;
            let cb = shade((132, 132, 136), c);
            put(&mut buf, 10, x, y, cb.0, cb.1, cb.2, 255);
            // 11 snow
            let sn = shade((240, 246, 252), 0.93 + n * 0.07);
            put(&mut buf, 11, x, y, sn.0, sn.1, sn.2, 255);
            // 12 gravel
            let gv = 0.62 + noise(x / 2, y / 2, 12) * 0.55;
            let gvv = shade((140, 132, 126), gv);
            put(&mut buf, 12, x, y, gvv.0, gvv.1, gvv.2, 255);
            // 13 bedrock
            let b = 0.5 + n * 0.55;
            let bd = shade((70, 70, 74), b);
            put(&mut buf, 13, x, y, bd.0, bd.1, bd.2, 255);
        }
    }
    buf
}
