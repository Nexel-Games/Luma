"""Generates the engine's built-in LumeX particle textures.

Writes to Content/Engine/Textures/Particles (virtual path /Engine/Textures/Particles):

  T_Smoke_8x8.png         billowing smoke puff, 64 frames over life (colour + opacity)
  T_Smoke_8x8_Normal.png  matching tangent-space normal map (OpenGL convention, +Y up)
  T_Fire_8x8.png          looping ragged flame tongues, 64 frames at 256 px (holds up on large fires)
  T_Spark.png             hot point with glow
  T_Debris.png            irregular rock chunk (colour + opacity)
  T_Debris_Normal.png     its normal map

Procedural (value-noise fBm with domain warping), deterministic (fixed seeds).
Requires numpy + Pillow:  python Scripts/Content/generate_particle_textures.py
"""

from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "Content" / "Engine" / "Textures" / "Particles"


# --- noise -----------------------------------------------------------------------

class ValueNoise3D:
    """Trilinear value noise on a periodic random lattice (period `size`)."""

    def __init__(self, seed: int, size: int = 64):
        self.size = size
        self.grid = np.random.default_rng(seed).random((size, size, size)).astype(np.float32)

    def __call__(self, x, y, z):
        n = self.size
        xi, yi, zi = np.floor(x), np.floor(y), np.floor(z)
        fx, fy, fz = x - xi, y - yi, z - zi
        fx, fy, fz = (f * f * (3 - 2 * f) for f in (fx, fy, fz))
        xi = xi.astype(np.int64) % n
        yi = yi.astype(np.int64) % n
        zi = zi.astype(np.int64) % n
        x1, y1, z1 = (xi + 1) % n, (yi + 1) % n, (zi + 1) % n
        g = self.grid
        c000, c100 = g[xi, yi, zi], g[x1, yi, zi]
        c010, c110 = g[xi, y1, zi], g[x1, y1, zi]
        c001, c101 = g[xi, yi, z1], g[x1, yi, z1]
        c011, c111 = g[xi, y1, z1], g[x1, y1, z1]
        c00 = c000 + (c100 - c000) * fx
        c10 = c010 + (c110 - c010) * fx
        c01 = c001 + (c101 - c001) * fx
        c11 = c011 + (c111 - c011) * fx
        c0 = c00 + (c10 - c00) * fy
        c1 = c01 + (c11 - c01) * fy
        return c0 + (c1 - c0) * fz


def fbm(noise, x, y, z, octaves=5, lacunarity=2.03, gain=0.5):
    total = np.zeros_like(x)
    amp, freq, norm = 1.0, 1.0, 0.0
    for o in range(octaves):
        total += amp * noise(x * freq + o * 17.3, y * freq - o * 9.1, z * freq + o * 5.7)
        norm += amp
        amp *= gain
        freq *= lacunarity
    return total / norm


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def normals_from_height(h, strength):
    """Tangent-space normals, OpenGL convention (+Y = image up)."""
    dx = (np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)) * 0.5
    dy = (np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)) * 0.5  # +y = image down
    nx = -dx * strength
    ny = dy * strength
    nz = np.ones_like(h)
    inv = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz)
    return np.stack([nx * inv, ny * inv, nz * inv], axis=-1)


def to_u8(a):
    return (np.clip(a, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8)


def tile_coords(res):
    c = (np.arange(res, dtype=np.float32) + 0.5) / res * 2.0 - 1.0
    x, y = np.meshgrid(c, c)  # y: -1 top .. +1 bottom
    return x, y


def sheet(frames, cols):
    rows = (len(frames) + cols - 1) // cols
    res = frames[0].shape[0]
    out = np.zeros((rows * res, cols * res) + frames[0].shape[2:], dtype=frames[0].dtype)
    for i, f in enumerate(frames):
        r, c = divmod(i, cols)
        out[r * res:(r + 1) * res, c * res:(c + 1) * res] = f
    return out


# --- smoke -----------------------------------------------------------------------

def smoke_frame(noise, t, res, seedOffset):
    x, y = tile_coords(res)
    z = np.full_like(x, t * 1.4 + seedOffset)
    # Domain warp: billows roll outward and churn as the puff ages.
    wx = fbm(noise, x * 1.6 + 3.1, y * 1.6, z, 4) - 0.5
    wy = fbm(noise, x * 1.6, y * 1.6 - 4.7, z + 2.0, 4) - 0.5
    warp = 0.7 + 0.5 * t
    px, py = x + wx * warp, y + wy * warp
    r = np.sqrt(px * px + py * py)
    lumps = fbm(noise, px * 2.2 + 8.0, py * 2.2, z, 5)
    detail = fbm(noise, px * 5.0, py * 5.0, z * 1.3 + 4.0, 5)
    radius = 0.72 + 0.22 * smoothstep(0.0, 1.0, t)
    # Coverage threshold rises toward the rim: dense lumpy core, wispy broken edge.
    threshold = 0.02 + 0.58 * smoothstep(0.1, radius, r) + 0.08 * t
    field = lumps * 0.75 + detail * 0.4
    density = smoothstep(threshold, threshold + 0.38, field)
    density *= 1.0 - smoothstep(0.80, 0.98, np.sqrt(x * x + y * y))  # stay inside the tile
    alpha = np.clip(density, 0.0, 1.0) * (0.95 - 0.35 * t)
    shade = 0.80 + 0.20 * detail  # albedo variation only; lighting comes from the normal map
    color = np.stack([shade, shade * 0.985, shade * 0.965], axis=-1)
    height = density * (0.7 + 0.6 * lumps)
    return color, alpha, height


def make_smoke(res=128, cols=8):
    noise = ValueNoise3D(1337)
    colors, normals = [], []
    for i in range(cols * cols):
        t = i / (cols * cols - 1)
        color, alpha, height = smoke_frame(noise, t, res, 0.0)
        # Soften the height before deriving normals (smooth, cloud-like shading).
        hb = height.copy()
        for _ in range(2):
            hb = (hb + np.roll(hb, 1, 0) + np.roll(hb, -1, 0) + np.roll(hb, 1, 1) + np.roll(hb, -1, 1)) / 5.0
        n = normals_from_height(hb * res / 128.0, strength=14.0)
        colors.append(np.dstack([to_u8(color), to_u8(alpha)]))
        normals.append(np.dstack([to_u8(n * 0.5 + 0.5), to_u8(alpha)]))
    Image.fromarray(sheet(colors, cols), "RGBA").save(OUT / "T_Smoke_8x8.png", optimize=True)
    Image.fromarray(sheet(normals, cols), "RGBA").save(OUT / "T_Smoke_8x8_Normal.png", optimize=True)


# --- fire ------------------------------------------------------------------------

def fire_field(noise, x, v, t):
    """Heat field of one frame: a ragged cluster of separate tongues, not a cone.

    Flames are built from vertically stretched noise (streaks that become
    individual licks), bent sideways by a rising warp field, with the upper
    part broken into detached wisps by a threshold that climbs with height.
    """
    z = np.full_like(x, t * 0.7)
    # Rising, swaying warp (stronger higher up, where flames whip around).
    wx = fbm(noise, x * 1.8 + 5.0, v * 1.6 - t * 2.2, z, 3) - 0.5
    wy = fbm(noise, x * 1.8 - 7.0, v * 1.6 - t * 2.2, z + 1.7, 3) - 0.5
    xs = x + wx * (0.35 + 0.9 * v)
    vs = v + wy * 0.25 * v
    # Vertical streaks -> distinct tongues of varying width.
    tongues = fbm(noise, xs * 5.5 + 21.0, vs * 1.3 - t * 3.4, z + 4.0, 4)
    # Fine flicker detail that scrolls up faster than the tongues.
    detail = fbm(noise, xs * 11.0 - 9.0, vs * 6.0 - t * 7.5, z * 1.6 + 8.0, 4)
    # Broad, lumpy footprint (wide, uneven base; no single apex).
    lobes = fbm(noise, xs * 1.4 + 2.0, np.full_like(x, 0.5), z * 0.5 + 12.0, 2)
    width = 0.42 + 0.35 * lobes
    foot = np.exp(-(xs / width) ** 4)  # flat-topped, so several tongues share the base
    # Licks reach different heights; the threshold climbs with v so the tops tear off.
    reach = 0.8 + 0.75 * tongues
    # Base: fuel-starved and irregular, so the bottom breaks up instead of a hard line.
    base = smoothstep(0.02, 0.30, v + (detail - 0.5) * 0.18)
    heat = foot * base * (tongues * 1.15 + detail * 0.55) - smoothstep(0.0, 1.0, v / reach) * 1.05
    return heat, detail


def fire_frame(noise, t, res):
    x, y = tile_coords(res)
    v = (1.0 - y) * 0.5  # 0 bottom .. 1 top
    # Seamless loop: cross-fade the field at t with the field one period earlier.
    h0, d0 = fire_field(noise, x, v, t)
    h1, d1 = fire_field(noise, x, v, t - 1.0)
    heat = (1.0 - t) * h0 + t * h1
    heat = np.clip((heat - 0.22) * 1.7, 0.0, 1.0)
    # No card edges: fades well inside every border of the tile.
    heat *= smoothstep(0.0, 0.12, v) * (1.0 - smoothstep(0.80, 0.96, v))
    heat *= 1.0 - smoothstep(0.62, 0.92, np.abs(x))
    # Black-body-ish ramp: deep red -> orange -> yellow -> white core.
    r = smoothstep(0.0, 0.3, heat)
    g = smoothstep(0.15, 0.95, heat) * 0.85
    b = smoothstep(0.85, 1.0, heat) * 0.45
    color = np.stack([r, g, b], axis=-1)
    alpha = smoothstep(0.0, 0.75, heat)
    return color, alpha


def make_fire(res=256, cols=8):
    noise = ValueNoise3D(4242)
    frames = []
    for i in range(cols * cols):
        t = i / (cols * cols)
        color, alpha = fire_frame(noise, t, res)
        frames.append(np.dstack([to_u8(color), to_u8(alpha)]))
    Image.fromarray(sheet(frames, cols), "RGBA").save(OUT / "T_Fire_8x8.png", optimize=True)


# --- spark -------------------------------------------------------------------------

def make_spark(res=64):
    x, y = tile_coords(res)
    r = np.sqrt(x * x + y * y)
    core = np.exp(-(r / 0.12) ** 2)
    glow = np.exp(-(r / 0.45) ** 2) * 0.45
    a = np.clip(core + glow, 0.0, 1.0) * (1.0 - smoothstep(0.85, 1.0, r))
    c = np.ones_like(a)
    img = np.dstack([to_u8(c), to_u8(c * (0.9 + 0.1 * core)), to_u8(c * (0.75 + 0.25 * core)), to_u8(a)])
    Image.fromarray(img, "RGBA").save(OUT / "T_Spark.png", optimize=True)


# --- debris ------------------------------------------------------------------------

def make_debris(res=128):
    noise = ValueNoise3D(777)
    x, y = tile_coords(res)
    ang = np.arctan2(y, x)
    r = np.sqrt(x * x + y * y)
    z = np.zeros_like(x)
    # Angular outline noise -> irregular chipped silhouette.
    outline = 0.62 + 0.22 * (fbm(noise, np.cos(ang) * 1.5 + 4, np.sin(ang) * 1.5 + 4, z, 4) - 0.5) * 2
    mask = 1.0 - smoothstep(outline - 0.04, outline, r)
    rough = fbm(noise, x * 6.0, y * 6.0, z + 3.0, 6)
    dome = np.sqrt(np.clip(1.0 - (r / np.maximum(outline, 1e-3)) ** 2, 0.0, 1.0))
    height = (dome * 0.8 + rough * 0.35) * mask
    tone = 0.32 + 0.28 * rough
    color = np.stack([tone * 1.05, tone * 0.92, tone * 0.78], axis=-1)
    n = normals_from_height(height, strength=10.0)
    Image.fromarray(np.dstack([to_u8(color), to_u8(mask)]), "RGBA").save(OUT / "T_Debris.png", optimize=True)
    Image.fromarray(np.dstack([to_u8(n * 0.5 + 0.5), to_u8(mask)]), "RGBA").save(
        OUT / "T_Debris_Normal.png", optimize=True)


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    make_smoke()
    make_fire()
    make_spark()
    make_debris()
    for p in sorted(OUT.glob("*.png")):
        print(p.relative_to(ROOT), Image.open(p).size)
