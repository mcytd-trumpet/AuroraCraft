// Minimal linear algebra used by the renderer / player physics.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Vec3 {
    pub x: f32,
    pub y: f32,
    pub z: f32,
}

impl Vec3 {
    pub const fn new(x: f32, y: f32, z: f32) -> Self {
        Self { x, y, z }
    }
    pub fn add(self, o: Vec3) -> Vec3 {
        Vec3::new(self.x + o.x, self.y + o.y, self.z + o.z)
    }
    pub fn sub(self, o: Vec3) -> Vec3 {
        Vec3::new(self.x - o.x, self.y - o.y, self.z - o.z)
    }
    pub fn mul(self, s: f32) -> Vec3 {
        Vec3::new(self.x * s, self.y * s, self.z * s)
    }
    pub fn length(self) -> f32 {
        (self.x * self.x + self.y * self.y + self.z * self.z).sqrt()
    }
    pub fn normalize(self) -> Vec3 {
        let l = self.length().max(1e-6);
        self.mul(1.0 / l)
    }
    pub fn cross(self, o: Vec3) -> Vec3 {
        Vec3::new(
            self.y * o.z - self.z * o.y,
            self.z * o.x - self.x * o.z,
            self.x * o.y - self.y * o.x,
        )
    }
    pub fn lerp(self, o: Vec3, t: f32) -> Vec3 {
        self.add(o.sub(self).mul(t))
    }
}

/// Column major 4x4 matrix (same layout as OpenGL).
#[derive(Clone, Copy)]
pub struct Mat4(pub [f32; 16]);

impl Mat4 {
    pub fn identity() -> Self {
        let mut m = [0.0; 16];
        m[0] = 1.0;
        m[5] = 1.0;
        m[10] = 1.0;
        m[15] = 1.0;
        Mat4(m)
    }

    pub fn perspective(fovy: f32, aspect: f32, near: f32, far: f32) -> Self {
        let f = 1.0 / (fovy * 0.5).tan();
        let mut m = [0.0; 16];
        m[0] = f / aspect.max(1e-4);
        m[5] = f;
        m[10] = (far + near) / (near - far);
        m[11] = -1.0;
        m[14] = (2.0 * far * near) / (near - far);
        Mat4(m)
    }

    pub fn look_at(eye: Vec3, center: Vec3, up: Vec3) -> Self {
        let f = center.sub(eye).normalize();
        let s = f.cross(up).normalize();
        let u = s.cross(f);
        let mut m = Mat4::identity();
        m.0[0] = s.x;
        m.0[1] = u.x;
        m.0[2] = -f.x;
        m.0[4] = s.y;
        m.0[5] = u.y;
        m.0[6] = -f.y;
        m.0[8] = s.z;
        m.0[9] = u.z;
        m.0[10] = -f.z;
        m.0[12] = -s.dot(eye);
        m.0[13] = -u.dot(eye);
        m.0[14] = f.dot(eye);
        m
    }

    pub fn mul(&self, o: &Mat4) -> Mat4 {
        let mut r = [0.0f32; 16];
        for c in 0..4 {
            for row in 0..4 {
                let mut v = 0.0;
                for k in 0..4 {
                    v += self.0[k * 4 + row] * o.0[c * 4 + k];
                }
                r[c * 4 + row] = v;
            }
        }
        Mat4(r)
    }

    /// Extract 6 frustum planes (a,b,c,d) from a view-projection matrix.
    pub fn frustum_planes(&self) -> [[f32; 4]; 6] {
        let m = &self.0;
        let row = |r: usize| [m[r], m[4 + r], m[8 + r], m[12 + r]];
        let r0 = row(0);
        let r1 = row(1);
        let r2 = row(2);
        let r3 = row(3);
        let mut p = [[0.0f32; 4]; 6];
        for i in 0..4 {
            p[0][i] = r3[i] + r0[i];
            p[1][i] = r3[i] - r0[i];
            p[2][i] = r3[i] + r1[i];
            p[3][i] = r3[i] - r1[i];
            p[4][i] = r3[i] + r2[i];
            p[5][i] = r3[i] - r2[i];
        }
        for plane in p.iter_mut() {
            let len = (plane[0] * plane[0] + plane[1] * plane[1] + plane[2] * plane[2]).sqrt();
            if len > 1e-6 {
                for v in plane.iter_mut() {
                    *v /= len;
                }
            }
        }
        p
    }
}

pub fn aabb_in_frustum(planes: &[[f32; 4]; 6], min: Vec3, max: Vec3) -> bool {
    for plane in planes.iter() {
        let px = if plane[0] >= 0.0 { max.x } else { min.x };
        let py = if plane[1] >= 0.0 { max.y } else { min.y };
        let pz = if plane[2] >= 0.0 { max.z } else { min.z };
        if plane[0] * px + plane[1] * py + plane[2] * pz + plane[3] < 0.0 {
            return false;
        }
    }
    true
}

impl Vec3 {
    pub fn dot(self, o: Vec3) -> f32 {
        self.x * o.x + self.y * o.y + self.z * o.z
    }
}
