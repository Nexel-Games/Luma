from luma.materials import create


def generate():
    material = create("/Game/Materials/M_PythonGenerated")
    base_color = material.add_node("VectorParameter", -320, -40, {
        "name": "BaseColor",
        "default": [0.82, 0.82, 0.85, 1.0],
    })
    roughness = material.add_node("ScalarParameter", -320, 120, {
        "name": "Roughness",
        "default": 0.5,
        "sliderMin": 0.0,
        "sliderMax": 1.0,
    })
    material.connect(base_color, 0, 1, 0)
    material.connect(roughness, 0, 1, 3)
    material.save()


generate()
