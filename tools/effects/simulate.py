# [CHOSEN, not recovered] docs/effects.md, "Light, movement, soft edges". A burst of earth, a puff of smoke, a fire, a ball of burning fuel, simulated and drawn by Blender (4.2 or
# later): the pictures that sheet.py makes textures of. Copy a recipe below and change its numbers for another one. Nothing of it comes from a game.
#
#   blender -b --factory-startup --python tools/effects/simulate.py -- <folder> <earth|smoke|fire|blast> [cells 128] [pictures 36] [side 256] [samples 32] [seed 3]
#
# Two files for each picture: light from the right, the left and above in red, green and blue, then from below, from the eye and from behind; what the smoke covers in alpha. What burns has
# a third one, its flames alone; a fire has only that one, light from outside is lost in it. It goes round and round: it gets eight pictures more, which sheet.py lays over the first ones.
import math
import os
import random
import shutil
import sys
import tempfile
import time

import bpy
from mathutils import Vector, noise

words = sys.argv[sys.argv.index('--') + 1:]
FOLDER, KIND = words[0], words[1]
CELLS, PICTURES, SIDE, SAMPLES, SEED = [int(w) for w in words[2:]] + [128, 36, 256, 32, 3][len(words) - 2:]
EARTH, FIRE, BLAST = KIND == 'earth', KIND == 'fire', KIND == 'blast'
BURNS = FIRE or BLAST
# Metres of air that are worked out, metres that the picture shows, the pictures that come before the first one (a puff is still a ball then, a fire has yet to rise), pictures a second.
HIGH, SEEN, SKIP, RATE = {'earth': (14.0, 14.0, 0, 15), 'smoke': (8.0, 5.9, 9, 17), 'fire': (6.0, 4.4, 40, 24), 'blast': (13.0, 9.6, 1, 19)}[KIND]
if FIRE:
    PICTURES += 8
os.makedirs(FOLDER, exist_ok=True)
started, chance = time.time(), random.Random(SEED)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.fps = RATE
scene.frame_start, scene.frame_end = 1, PICTURES + 1 + SKIP


def link(thing):
    scene.collection.objects.link(thing)
    return thing


def flow(thing, density, heat=0.0, fuel=0.0):
    modifier = thing.modifiers.new('Flow', 'FLUID')
    modifier.fluid_type = 'FLOW'
    settings = modifier.flow_settings
    settings.flow_type, settings.flow_behavior, settings.fuel_amount = 'BOTH' if fuel and density else 'FIRE' if fuel else 'SMOKE', 'INFLOW', fuel
    settings.density, settings.temperature, settings.use_initial_velocity = density, heat, True
    return settings


def clod():
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=1, location=(0, 0, -80))
    made = bpy.context.object
    for v in made.data.vertices:
        v.co *= 1 + noise.noise(v.co * 1.7) * 0.55
    grey = bpy.data.materials.new('clod')
    grey.use_nodes = True
    grey.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (0.5, 0.5, 0.5, 1)
    grey.node_tree.nodes['Principled BSDF'].inputs['Roughness'].default_value = 1
    made.data.materials.append(grey)
    return made


def fountain(clods, many, lean, swift, size, seed, density=0.0, thick=1.0, until=10, carried=0.1):
    """Clods thrown up; with a density each one leaves its earth behind it: a finger."""
    dice = random.Random(seed)
    corners, faces = [], []
    for i in range(many):                   # a small face for each clod: its normal is the way it flies
        a, turn = math.radians(dice.uniform(*lean)), dice.uniform(0, 2 * math.pi)
        way = Vector((math.sin(a) * math.cos(turn), math.sin(a) * math.sin(turn), math.cos(a)))
        at = way * 0.25 + Vector((dice.uniform(-0.3, 0.3), dice.uniform(-0.3, 0.3), 0.05))
        u = way.orthogonal().normalized() * 0.02
        w = way.cross(u)
        faces.append(tuple(range(len(corners), len(corners) + 4)))
        corners += [at + u, at + w, at - u, at - w]
    mesh = bpy.data.meshes.new('fountain')
    mesh.from_pydata(corners, [], faces)
    mesh.update()
    source = link(bpy.data.objects.new('fountain', mesh))
    source.modifiers.new('Clods', 'PARTICLE_SYSTEM')
    system = source.particle_systems[0]
    system.seed = seed
    s = system.settings
    s.count, s.frame_start, s.frame_end, s.lifetime = many, 1.5, 2.6 if density else 3.4, 200
    s.emit_from, s.use_emit_random, s.userjit, s.distribution = 'FACE', False, 1, 'JIT'
    s.normal_factor, s.factor_random, s.drag_factor = sum(swift) / 2, (swift[1] - swift[0]) / 5, 0.05
    s.particle_size, s.size_random, s.render_type, s.instance_object = size, 0.85, 'OBJECT', clods
    source.show_instancer_for_render = False
    if density:
        f = flow(source, density)
        f.flow_source, f.particle_system, f.particle_size, f.subframes, f.velocity_factor = 'PARTICLES', system, thick, 9, carried
        for frame, share in ((2, 1.0), (until, 0.35), (until + 4, 0.0)):
            f.density = density * share
            f.keyframe_insert('density', frame=frame)


def ball(at, radius, high, density, heat, way, outward, last, steps=0, fuel=0.0):
    bpy.ops.mesh.primitive_uv_sphere_add(radius=radius, location=at)
    source = bpy.context.object
    source.scale.z, source.hide_render = high / radius, True
    f = flow(source, density, heat, fuel)
    f.velocity_normal, f.velocity_coord, f.surface_distance, f.subframes = outward, way, 0.5, steps
    for frame, on in ((1, True), (last, False)):
        f.use_inflow = on
        f.keyframe_insert('use_inflow', frame=frame)
    return f


# ---- the recipes
if EARTH:
    stones = clod()
    fountain(stones, 6, (0, 9), (14, 25), 0.09, SEED, 2.6, 3.4, 15, 0.16)
    fountain(stones, 9, (8, 27), (11, 22), 0.07, SEED + 1, 2.1, 2.7, 13, 0.15)
    fountain(stones, 9, (28, 55), (6, 14), 0.05, SEED + 4, 1.4, 2.2, 10, 0.12)
    fountain(stones, 40, (0, 40), (5, 24), 0.04, SEED + 5, 1.1, 1.3, 9, 0.10)
    fountain(stones, 3200, (0, 34), (4, 25), 0.028, SEED + 2)
    ball((0, 0, 0.35), 0.85, 0.5, 1.7, 0, (0, 0, 14), 3, 3)
    middle, size = (0, 0, HIGH / 2 - 0.15), (HIGH * 0.96, HIGH * 0.7, HIGH)
elif FIRE:
    for i in range(11):                     # places that flare up and sink again, each in its own time
        a, k = i * 2.4 + chance.uniform(-0.3, 0.3), 0.8 * math.sqrt((i + 0.3) / 11)
        f = ball((k * math.cos(a), k * math.sin(a), 0.16 + 0.1 * (i % 3)), chance.uniform(0.1, 0.24), chance.uniform(0.07, 0.14), 0.0, 2.6, (0, 0, chance.uniform(2.4, 6.0) * (1 - 0.45 * k)), 0.3, 9999, 1, 1.0)
        for frame in range(1, PICTURES + SKIP + 6, 4):
            f.fuel_amount = max(0.0, chance.uniform(-1.4, 2.6)) * (1.15 - 0.6 * k)
            f.keyframe_insert('fuel_amount', frame=frame)
    middle, size = (0, 0, HIGH / 2 - 0.05), (HIGH * 0.8, HIGH * 0.8, HIGH)
elif BLAST:
    for i in range(34):                     # many small jets to all sides: one large ball has no folds
        a, h = i * 2.4 + chance.uniform(-0.5, 0.5), chance.uniform(-0.5, 1.0)
        k, fast = math.sqrt(max(0, 1 - h * h)), chance.uniform(6.0, 21.0)
        ball((0.8 * k * math.cos(a), 0.8 * k * math.sin(a), 3.3 + h * 0.8), chance.uniform(0.16, 0.4), chance.uniform(0.16, 0.4), chance.uniform(1.2, 3.0), chance.uniform(0.9, 2.2),
             (fast * k * math.cos(a), fast * k * math.sin(a), fast * h + 2.0), chance.uniform(0.0, 1.6), 4, 6, chance.uniform(0.9, 2.8))
    middle, size = (0, 0, HIGH / 2 - 0.2), (HIGH * 0.96, HIGH * 0.8, HIGH)
else:
    for i in range(7):                      # hearts that are driven apart and then roll into each other
        a, h = i * 2.4 + chance.uniform(-0.4, 0.4), chance.uniform(-0.55, 0.75)
        k = math.sqrt(max(0, 1 - h * h)) * 0.62
        ball((k * math.cos(a), k * math.sin(a), HIGH * 0.43 + h * 0.62), chance.uniform(0.42, 0.7), chance.uniform(0.4, 0.65), chance.uniform(1.1, 1.9), chance.uniform(0.3, 1.0),
             (2.6 * math.cos(a), 2.6 * math.sin(a), 2.2 * h + 0.5), chance.uniform(2.2, 4.2), 4, 3)
    middle, size = (0, 0, HIGH / 2), (HIGH * 0.98,) * 3

# ---- the air
bpy.ops.mesh.primitive_cube_add(size=1, location=middle)
air = bpy.context.object
air.scale = size
bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
modifier = air.modifiers.new('Air', 'FLUID')
modifier.fluid_type = 'DOMAIN'
cache = tempfile.mkdtemp(prefix='sheet_', dir=FOLDER)
for name, value in dict(domain_type='GAS', resolution_max=CELLS, cache_type='REPLAY', cache_directory=cache, use_adaptive_timesteps=True, timesteps_max=5, cfl_condition=4.0,
                        alpha=-0.35 if EARTH else -0.05, beta=0.35 if EARTH else 0.22, vorticity=0.45 if EARTH else 0.38, use_dissolve_smoke=True,
                        dissolve_speed=60 if EARTH else 34 if BLAST else 70, use_dissolve_smoke_log=True, use_collision_border_bottom=EARTH or BLAST).items():
    setattr(modifier.domain_settings, name, value)
if BURNS:
    for name, value in dict(beta=3.0 if FIRE else 0.55, vorticity=0.3 if FIRE else 0.75, burning_rate=0.42 if FIRE else 0.3, flame_smoke=0.2 if FIRE else 1.0, flame_vorticity=0.6,
                            flame_ignition=1.3, flame_max_temp=2.6 if FIRE else 2.1, use_noise=True, noise_scale=2, noise_strength=1.6 if FIRE else 2.6, noise_pos_scale=2.0).items():
        setattr(modifier.domain_settings, name, value)
bpy.ops.object.effector_add(type='TURBULENCE', location=(0, 0, 3))
eddies = bpy.context.object.field
eddies.strength, eddies.size, eddies.flow = 14.0 if EARTH else 55.0 if BLAST else 9.0, 0.55 if FIRE else 0.8 if BLAST else 1.1, 0.4
smoke = bpy.data.materials.new('smoke')
smoke.use_nodes = True
smoke.node_tree.nodes.clear()
out, volume = smoke.node_tree.nodes.new('ShaderNodeOutputMaterial'), smoke.node_tree.nodes.new('ShaderNodeVolumePrincipled')
smoke.node_tree.links.new(volume.outputs[0], out.inputs['Volume'])
volume.inputs['Color'].default_value = (0.86, 0.86, 0.86, 1)
volume.inputs['Anisotropy'].default_value = 0.15
volume.inputs['Density'].default_value = 9.0 if EARTH else 0.8 if FIRE else 7.5 if BLAST else 3.4
if BURNS:                               # white where the flames are, however thick they are: sheet.py makes heat of it
    flames, times = smoke.node_tree.nodes.new('ShaderNodeAttribute'), smoke.node_tree.nodes.new('ShaderNodeMath')
    flames.attribute_name, times.operation, times.inputs[1].default_value = 'flame', 'MULTIPLY', 0.0
    smoke.node_tree.links.new(flames.outputs['Fac'], times.inputs[0])
    smoke.node_tree.links.new(times.outputs[0], volume.inputs['Emission Strength'])
    volume.inputs['Emission Color'].default_value = (1, 1, 1, 1)
air.data.materials.append(smoke)

# ---- light and eye
world = bpy.data.worlds.new('dark')
scene.world = world
world.use_nodes = True
world.node_tree.nodes['Background'].inputs[1].default_value = 0


def sun(way, colour):
    lamp = link(bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')))
    lamp.data.energy, lamp.data.angle, lamp.data.color = math.pi, 0.35, colour
    lamp.rotation_euler = Vector(way).to_track_quat('-Z', 'Y').to_euler()
    return lamp


RED, GREEN, BLUE = (1, 0, 0), (0, 1, 0), (0, 0, 1)
passes = [[sun((-1, 0, 0), RED), sun((1, 0, 0), GREEN), sun((0, 0, -1), BLUE)], [sun((0, 0, 1), RED), sun((0, 1, 0), GREEN), sun((0, -1, 0), BLUE)]] + ([[]] if BURNS else [])
eye = link(bpy.data.objects.new('eye', bpy.data.cameras.new('eye')))
eye.data.type, eye.data.ortho_scale = 'ORTHO', SEEN
eye.location, eye.rotation_euler = (0, -40, HIGH / 2 if EARTH else SEEN / 2 - 0.1 if BURNS else HIGH * 0.47), (math.radians(90), 0, 0)
scene.camera = eye
scene.render.engine = 'CYCLES'
cycles = bpy.context.preferences.addons['cycles'].preferences
for way in ('OPTIX', 'CUDA', 'HIP', 'ONEAPI', 'METAL'):
    try:
        cycles.compute_device_type = way
        cycles.get_devices()
    except TypeError:
        continue
    if any(d.type == way for d in cycles.devices):
        for d in cycles.devices:
            d.use = d.type == way
        scene.cycles.device = 'GPU'
        break
scene.cycles.samples, scene.cycles.use_denoising, scene.cycles.max_bounces, scene.cycles.volume_bounces = SAMPLES, True, 8, 6
render = scene.render
render.resolution_x = render.resolution_y = SIDE
render.film_transparent = True
scene.view_settings.view_transform = 'Raw'
render.image_settings.file_format, render.image_settings.color_mode, render.image_settings.color_depth = 'OPEN_EXR', 'RGBA', '16'

for frame in range(1, PICTURES + 2 + SKIP):
    scene.frame_set(frame)
    picture = frame - 2 - SKIP
    if picture < 0:
        continue
    for i, lamps in enumerate(passes):
        if FIRE and i < 2:
            continue
        for j, others in enumerate(passes):
            for lamp in others:
                lamp.hide_render = i != j
        if BURNS:
            times.inputs[1].default_value = (3.0 if FIRE else 9.0) if i == 2 else 0.0      # thick smoke hides most of what burns behind it: folds, dark and bright
        render.filepath = os.path.join(FOLDER, '%s_%03d_%d.exr' % (KIND, picture, i))
        bpy.ops.render.render(write_still=True)
    print('picture %d of %d, %.0f s' % (picture + 1, PICTURES, time.time() - started), flush=True)
shutil.rmtree(cache, ignore_errors=True)
