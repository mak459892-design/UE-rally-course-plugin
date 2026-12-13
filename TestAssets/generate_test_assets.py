from pathlib import Path

OUT = Path(__file__).resolve().parent

MATERIALS = {
    "M_Post_Blue": (0.05, 0.20, 0.95),
    "M_Rail_Red": (0.95, 0.05, 0.05),
    "M_Sidewalk_Green": (0.05, 0.85, 0.15),
    "M_RetainingWall_Gray": (0.45, 0.45, 0.45),
    "M_Tunnel_Orange": (1.00, 0.35, 0.02),
}


def write_mtl(name: str):
    r, g, b = MATERIALS[name]
    (OUT / f"{name}.mtl").write_text(
        "newmtl {0}\nKd {1:.4f} {2:.4f} {3:.4f}\nKa 0.05 0.05 0.05\nKs 0.1 0.1 0.1\nNs 32.0\nd 1.0\n".format(name, r, g, b),
        encoding="utf-8",
    )


def write_cube(filename: str, material: str, min_xyz, max_xyz):
    x0, y0, z0 = min_xyz
    x1, y1, z1 = max_xyz
    vertices = [
        (x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
        (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1),
    ]
    faces = [
        (1, 3, 2, 1), (1, 4, 3, 1),
        (5, 6, 7, 1), (5, 7, 8, 1),
        (1, 2, 6, 1), (1, 6, 5, 1),
        (2, 3, 7, 1), (2, 7, 6, 1),
        (3, 4, 8, 1), (3, 8, 7, 1),
        (4, 1, 5, 1), (4, 5, 8, 1),
    ]
    lines = [f"mtllib {material}.mtl", f"usemtl {material}"]
    lines += [f"v {x:.4f} {y:.4f} {z:.4f}" for x, y, z in vertices]
    lines += [f"f {a} {b} {c}" for a, b, c, _ in faces]
    (OUT / filename).write_text("\n".join(lines) + "\n", encoding="utf-8")


def write_profile(filename: str, material: str, y0, y1, z0, z1):
    # A triangulated planar section in the YZ plane. The plugin extrudes its open boundary.
    vertices = [(0.0, y0, z0), (0.0, y1, z0), (0.0, y1, z1), (0.0, y0, z1)]
    lines = [f"mtllib {material}.mtl", f"usemtl {material}"]
    lines += [f"v {x:.4f} {y:.4f} {z:.4f}" for x, y, z in vertices]
    lines += ["f 1 2 3", "f 1 3 4"]
    (OUT / filename).write_text("\n".join(lines) + "\n", encoding="utf-8")


OUT.mkdir(parents=True, exist_ok=True)
for material in MATERIALS:
    write_mtl(material)

# Full meshes for the discrete Fence post and rail paths.
write_cube("FencePost_Blue.obj", "M_Post_Blue", (-25, -25, 0), (25, 25, 300))
write_cube("FenceRail_Red.obj", "M_Rail_Red", (-150, -15, -15), (150, 15, 15))

# Planar section meshes for continuous accessories.
write_profile("SidewalkProfile_Green.obj", "M_Sidewalk_Green", 0, 150, 0, 40)
write_profile("RetainingWallProfile_Gray.obj", "M_RetainingWall_Gray", 0, 250, -150, 0)
write_profile("TunnelProfile_Orange.obj", "M_Tunnel_Orange", -400, 400, 0, 500)

(OUT / "test_assets_manifest.txt").write_text(
    "Rally Course UE5.9 Test Assets\n"
    "================================\n"
    "FencePost_Blue.obj       青: Fence PostMesh\n"
    "FenceRail_Red.obj        赤: Fence RailMesh\n"
    "SidewalkProfile_Green.obj 緑: Sidewalk ImportedProfile\n"
    "RetainingWallProfile_Gray.obj 灰: RetainingWall ImportedProfile\n"
    "TunnelProfile_Orange.obj 橙: Tunnel ImportedProfile\n\n"
    "Import each OBJ into Unreal Engine. Enable Import Materials and Textures, or assign the matching M_*.mtl color manually.\n",
    encoding="utf-8",
)
print(f"Generated test assets in {OUT}")
