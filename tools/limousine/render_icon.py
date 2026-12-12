"""Blender (5.x, background): render the textured Meshy limousine for its spell icon (front three-quarter, transparent).

  blender -b --factory-startup --python render_icon.py -- <textured.glb> <out icon.png>
"""
import sys
import bpy
from mathutils import Vector

TEXTURED, OUT = sys.argv[sys.argv.index('--') + 1:][:2]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=TEXTURED)
scene = bpy.context.scene
scene.render.engine = 'BLENDER_WORKBENCH'
scene.display.shading.color_type = 'TEXTURE'
scene.display.shading.light = 'STUDIO'
scene.render.film_transparent = True
scene.render.resolution_x = scene.render.resolution_y = 256
camera = bpy.data.objects.new('icon', bpy.data.cameras.new('icon'))
scene.collection.objects.link(camera)
scene.camera = camera
camera.data.type = 'ORTHO'
camera.data.ortho_scale = 2.0
camera.location = (-3.0, -2.6, 1.7)  # front three-quarter (front is -X)
camera.rotation_euler = (Vector((0, 0, -0.05)) - camera.location).to_track_quat('-Z', 'Y').to_euler()
scene.render.filepath = OUT
bpy.ops.render.render(write_still=True)
