"""Generate a pearlescent ceramic material through Luma's editor API.

Copy this file into a project's Assets/Scripts/Python folder, open it in the
Code Editor, then use Run. The editor writes the material through its native API.
"""

from luma.materials import create


MATERIAL_PATH = "/Game/Materials/PearlescentCeramic/M_PearlescentCeramic_EditorTry"
MATERIAL_OUTPUT = 1


def add_scalar(material, name, default, minimum, maximum, x, y):
    return material.add_node(
        "ScalarParameter",
        x,
        y,
        {
            "name": name,
            "group": "Ceramic",
            "default": default,
            "sliderMin": minimum,
            "sliderMax": maximum,
        },
    )


def generate():
    material = create(MATERIAL_PATH)

    core = material.add_node(
        "VectorParameter",
        -850,
        -280,
        {
            "name": "Core Color",
            "group": "Ceramic",
            "default": [0.12, 0.025, 0.32, 1.0],
        },
    )
    edge = material.add_node(
        "VectorParameter",
        -850,
        -100,
        {
            "name": "Edge Color",
            "group": "Ceramic",
            "default": [0.025, 0.65, 0.55, 1.0],
        },
    )
    power = add_scalar(material, "Edge Falloff", 3.0, 0.5, 10.0, -1100, 100)
    fresnel = material.add_node(
        "Fresnel",
        -820,
        100,
        {"in.BaseReflectFractionIn": 0.02},
    )
    blend = material.add_node("Lerp", -380, -120)
    roughness = add_scalar(material, "Roughness", 0.18, 0.04, 1.0, -350, 180)
    specular = add_scalar(material, "Specular", 0.5, 0.0, 1.0, -350, 360)

    material.connect(power, 0, fresnel, 0)
    material.connect(core, 0, blend, 0)
    material.connect(edge, 0, blend, 1)
    material.connect(fresnel, 0, blend, 2)
    material.connect(blend, 0, MATERIAL_OUTPUT, 0)
    material.connect(specular, 0, MATERIAL_OUTPUT, 2)
    material.connect(roughness, 0, MATERIAL_OUTPUT, 3)

    material.save()
    print(f"[Material] Submitted {MATERIAL_PATH} to the editor.")
    print("[Material] It will be saved under Assets/Materials/PearlescentCeramic.")
    print("[Material] Check the editor log for the save result, then open it to compile and preview.")


if __name__ == "__main__":
    generate()
