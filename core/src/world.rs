//! Chunk storage, procedural terrain generation and greedy-ish face meshing.
//! Everything here runs on worker threads; results are plain owned buffers.

pub const CHUNK: usize = 16;
pub const HEIGHT: usize = 128;
pub const SEA: i32 = 42;

pub const AIR: u8 = 0;
pub const GRASS: u8 = 1;
pub const DIRT: u8 = 2;
pub const STONE: u8 = 3;
pub const SAND: u8 = 4;
pub const WATER: u8 = 5;
pub const LOG: u8 = 6;
pub const LEAVES: u8 = 7;
pub const PLANKS: u8 = 8;
pub const COBBLE: u8 = 9;
pub const SNOW: u8 = 10;
pub const GRAVEL: u8 = 11;
pub const BEDROCK: u8 = 12;

pub const LAYER_COUNT: i32 = 14;

#[derive(Clone)]
pub struct Chunk {
    pub cx: i32,
    pub cz: i32,
    pub blocks: Vec<u8>,
}

pub fn idx(x: usize, y: usize, z: usize) -> usize {
    x + z * CHUNK + y * CHUNK * CHUNK
}

pub fn is_solid(id: u8) -> bool {
    id != AIR && id != WATER
}

pub fn is_opaque(id: u8) -> bool {
    id != AIR && id != WATER
}

fn hash2(x: i32, z: i32, seed: u32) -> f32 {
    let mut h = (x as u32).wrapping_mul(0x27d4_eb2d)
        ^ (z as u32).wrapping_mul(0x1656_67b1)
        ^ seed;
    h ^= h >> 15;
    h = h.wrapping_mul(0x2545_f491);
    h ^= h >> 13;
    (h & 0xffff) as f32 / 65535.0
}

fn smooth(t: f32) -> f32 {
    t * t * (3.0 - 2.0 * t)
}

fn value_noise(x: f32, z: f32, seed: u32) -> f32 {
    let x0 = x.floor();
    let z0 = z.floor();
    let fx = smooth(x - x0);
    let fz = smooth(z - z0);
    let (ix, iz) = (x0 as i32, z0 as i32);
    let a = hash2(ix, iz, seed);
    let b = hash2(ix + 1, iz, seed);
    let c = hash2(ix, iz + 1, seed);
    let d = hash2(ix + 1, iz + 1, seed);
    let ab = a + (b - a) * fx;
    let cd = c + (d - c) * fx;
    ab + (cd - ab) * fz
}

pub fn height_at(wx: i32, wz: i32, seed: u32) -> i32 {
    let x = wx as f32;
    let z = wz as f32;
    let base = value_noise(x * 0.012, z * 0.012, seed) * 26.0;
    let hills = value_noise(x * 0.035, z * 0.035, seed ^ 0x9e37) * 12.0;
    let detail = value_noise(x * 0.11, z * 0.11, seed ^ 0x51ed) * 3.0;
    let h = 30.0 + base + hills + detail;
    h as i32
}

pub fn generate(cx: i32, cz: i32, seed: u32) -> Chunk {
    let mut blocks = vec![AIR; CHUNK * CHUNK * HEIGHT];
    for lz in 0..CHUNK {
        for lx in 0..CHUNK {
            let wx = cx * CHUNK as i32 + lx as i32;
            let wz = cz * CHUNK as i32 + lz as i32;
            let h = height_at(wx, wz, seed).clamp(4, HEIGHT as i32 - 20);
            let beach = h <= SEA + 2;
            let snowy = h > 62;
            for y in 0..=h {
                let id = if y == 0 {
                    BEDROCK
                } else if y < h - 3 {
                    if y < h - 8 && hash2(wx, wz ^ (y as i32), seed ^ 0x77) < 0.012 {
                        GRAVEL
                    } else {
                        STONE
                    }
                } else if y < h {
                    DIRT
                } else if beach {
                    SAND
                } else if snowy {
                    SNOW
                } else {
                    GRASS
                };
                blocks[idx(lx, y as usize, lz)] = id;
            }
            for y in (h + 1)..=SEA {
                blocks[idx(lx, y as usize, lz)] = WATER;
            }
        }
    }
    // Trees: keep a 3 block margin so canopies never cross chunk borders.
    for lz in 3..(CHUNK as i32 - 3) {
        for lx in 3..(CHUNK as i32 - 3) {
            let wx = cx * CHUNK as i32 + lx;
            let wz = cz * CHUNK as i32 + lz;
            if hash2(wx, wz, seed ^ 0xabc) > 0.006 {
                continue;
            }
            let h = height_at(wx, wz, seed);
            if h <= SEA + 1 || h > 60 {
                continue;
            }
            let top = h as usize;
            if blocks[idx(lx as usize, top, lz as usize)] != GRASS {
                continue;
            }
            let trunk = 4 + (hash2(wx, wz, seed ^ 0x551) * 3.0) as usize;
            for t in 1..=trunk {
                if top + t < HEIGHT {
                    blocks[idx(lx as usize, top + t, lz as usize)] = LOG;
                }
            }
            let cy = top + trunk;
            for dy in -2i32..=1 {
                let r = if dy <= -1 { 2 } else { 1 };
                for dz in -r..=r {
                    for dx in -r..=r {
                        if dx * dx + dz * dz > r * r + 1 {
                            continue;
                        }
                        let yy = cy as i32 + dy;
                        let xx = lx + dx;
                        let zz = lz + dz;
                        if xx < 0 || zz < 0 || xx >= CHUNK as i32 || zz >= CHUNK as i32 {
                            continue;
                        }
                        if yy < 1 || yy >= HEIGHT as i32 {
                            continue;
                        }
                        let i = idx(xx as usize, yy as usize, zz as usize);
                        if blocks[i] == AIR || blocks[i] == LEAVES {
                            blocks[i] = LEAVES;
                        }
                    }
                }
            }
        }
    }
    Chunk { cx, cz, blocks }
}

/// A padded 18xHx18 block view so meshing can see the four neighbours.
pub struct Padded {
    data: Vec<u8>,
}

impl Padded {
    pub fn new(center: &Chunk, neighbors: [Option<&Chunk>; 4]) -> Self {
        let mut data = vec![AIR; 18 * HEIGHT * 18];
        let at = |x: usize, y: usize, z: usize| x + z * 18 + y * 18 * 18;
        for y in 0..HEIGHT {
            for z in 0..16usize {
                for x in 0..16usize {
                    data[at(x + 1, y, z + 1)] = center.blocks[idx(x, y, z)];
                }
            }
            // -X border
            if let Some(n) = neighbors[0] {
                for z in 0..16usize {
                    data[at(0, y, z + 1)] = n.blocks[idx(15, y, z)];
                }
            }
            // +X border
            if let Some(n) = neighbors[1] {
                for z in 0..16usize {
                    data[at(17, y, z + 1)] = n.blocks[idx(0, y, z)];
                }
            }
            // -Z border
            if let Some(n) = neighbors[2] {
                for x in 0..16usize {
                    data[at(x + 1, y, 0)] = n.blocks[idx(x, y, 15)];
                }
            }
            // +Z border
            if let Some(n) = neighbors[3] {
                for x in 0..16usize {
                    data[at(x + 1, y, 17)] = n.blocks[idx(x, y, 0)];
                }
            }
        }
        Self { data }
    }

    #[inline]
    pub fn get(&self, x: i32, y: i32, z: i32) -> u8 {
        if y < 0 || y >= HEIGHT as i32 || x < -1 || x > 16 || z < -1 || z > 16 {
            return AIR;
        }
        self.data[(x + 1) as usize + (z + 1) as usize * 18 + y as usize * 18 * 18]
    }
}

struct Face {
    normal: [i32; 3],
    verts: [[f32; 3]; 4],
    u_axis: usize,
    v_axis: usize,
    shade: f32,
}

const FACES: [Face; 6] = [
    Face {
        normal: [1, 0, 0],
        verts: [[1.0, 0.0, 1.0], [1.0, 0.0, 0.0], [1.0, 1.0, 0.0], [1.0, 1.0, 1.0]],
        u_axis: 2,
        v_axis: 1,
        shade: 0.80,
    },
    Face {
        normal: [-1, 0, 0],
        verts: [[0.0, 0.0, 0.0], [0.0, 0.0, 1.0], [0.0, 1.0, 1.0], [0.0, 1.0, 0.0]],
        u_axis: 2,
        v_axis: 1,
        shade: 0.80,
    },
    Face {
        normal: [0, 1, 0],
        verts: [[0.0, 1.0, 1.0], [1.0, 1.0, 1.0], [1.0, 1.0, 0.0], [0.0, 1.0, 0.0]],
        u_axis: 0,
        v_axis: 2,
        shade: 1.0,
    },
    Face {
        normal: [0, -1, 0],
        verts: [[0.0, 0.0, 0.0], [1.0, 0.0, 0.0], [1.0, 0.0, 1.0], [0.0, 0.0, 1.0]],
        u_axis: 0,
        v_axis: 2,
        shade: 0.58,
    },
    Face {
        normal: [0, 0, 1],
        verts: [[0.0, 0.0, 1.0], [1.0, 0.0, 1.0], [1.0, 1.0, 1.0], [0.0, 1.0, 1.0]],
        u_axis: 0,
        v_axis: 1,
        shade: 0.88,
    },
    Face {
        normal: [0, 0, -1],
        verts: [[1.0, 0.0, 0.0], [0.0, 0.0, 0.0], [0.0, 1.0, 0.0], [1.0, 1.0, 0.0]],
        u_axis: 0,
        v_axis: 1,
        shade: 0.88,
    },
];

fn tile_for(id: u8, face: usize) -> i32 {
    // Layers: 0 grass_top, 1 grass_side, 2 dirt, 3 stone, 4 sand, 5 log_side,
    // 6 log_top, 7 leaves, 8 water, 9 planks, 10 cobble, 11 snow, 12 gravel, 13 bedrock
    match id {
        GRASS => match face {
            2 => 0,
            3 => 2,
            _ => 1,
        },
        DIRT => 2,
        STONE => 3,
        SAND => 4,
        WATER => 8,
        LOG => match face {
            2 | 3 => 6,
            _ => 5,
        },
        LEAVES => 7,
        PLANKS => 9,
        COBBLE => 10,
        SNOW => 11,
        GRAVEL => 12,
        BEDROCK => 13,
        _ => 3,
    }
}

pub struct MeshData {
    pub opaque: Vec<f32>,
    pub water: Vec<f32>,
    pub triangles: u32,
}

const UV: [[f32; 2]; 4] = [[0.0, 1.0], [1.0, 1.0], [1.0, 0.0], [0.0, 0.0]];

pub fn mesh(pad: &Padded, origin_x: i32, origin_z: i32) -> MeshData {
    let mut opaque = Vec::with_capacity(4096);
    let mut water = Vec::with_capacity(1024);
    let mut triangles = 0u32;
    for y in 0..HEIGHT as i32 {
        for z in 0..CHUNK as i32 {
            for x in 0..CHUNK as i32 {
                let id = pad.get(x, y, z);
                if id == AIR {
                    continue;
                }
                let is_water = id == WATER;
                let out = if is_water { &mut water } else { &mut opaque };
                for (fi, face) in FACES.iter().enumerate() {
                    let nb = pad.get(
                        x + face.normal[0],
                        y + face.normal[1],
                        z + face.normal[2],
                    );
                    if is_water {
                        if nb != AIR {
                            continue;
                        }
                    } else if is_opaque(nb) {
                        continue;
                    }
                    let layer = tile_for(id, fi) as f32;
                    let base = [x as f32 + origin_x as f32, y as f32, z as f32 + origin_z as f32];
                    for (vi, v) in face.verts.iter().enumerate() {
                        let px = base[0] + v[0];
                        let py = base[1] + v[1];
                        let pz = base[2] + v[2];
                        // Ambient occlusion from the three blocks around the vertex.
                        let du = if v[face.u_axis] > 0.5 { 1 } else { -1 };
                        let dv = if v[face.v_axis] > 0.5 { 1 } else { -1 };
                        let mut su = [0i32; 3];
                        su[face.u_axis] = du;
                        let mut sv = [0i32; 3];
                        sv[face.v_axis] = dv;
                        let s1 = is_solid(pad.get(
                            x + face.normal[0] + su[0],
                            y + face.normal[1] + su[1],
                            z + face.normal[2] + su[2],
                        ));
                        let s2 = is_solid(pad.get(
                            x + face.normal[0] + sv[0],
                            y + face.normal[1] + sv[1],
                            z + face.normal[2] + sv[2],
                        ));
                        let cr = is_solid(pad.get(
                            x + face.normal[0] + su[0] + sv[0],
                            y + face.normal[1] + su[1] + sv[1],
                            z + face.normal[2] + su[2] + sv[2],
                        ));
                        let ao = if s1 && s2 {
                            0
                        } else {
                            3 - (s1 as i32 + s2 as i32 + cr as i32)
                        };
                        let shade = face.shade * (0.62 + 0.127 * ao as f32);
                        out.extend_from_slice(&[px, py, pz, UV[vi][0], UV[vi][1], layer, shade]);
                    }
                    triangles += 2;
                }
            }
        }
    }
    MeshData {
        opaque,
        water,
        triangles,
    }
}
