# [TEMP] Compiles the engine's shaders (Code/Shaders) as the client does, over the combinations the game's
# permutation files ask for: all of them with the compiler of Windows (RendDX9/EngineShaderCompiler.h), and with those that the
# client goes back to without it, d3dx9_24.dll for these effects and d3dx9_25.dll for the others, one in ten or with -all all.
# Another pair can refuse what the game accepts, accept what it refuses, or take all the memory there is.
# Counts the instructions of the pixel shaders too: ShaderManager.cpp, shortShaders, goes by these lengths.
# Needs a 64-bit Python on Windows; draws nothing.
#   python Code/Tests/engine_shaders.py [-all] [name.fx ...]
import concurrent.futures
import ctypes as C
import itertools
import os
import re
import sys

FOLDER = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'Shaders')
PERMUTED = 'd3dx9_24.dll', 0x100        # Ra/EffectManager.cpp: no preshader
OTHERS = 'd3dx9_25.dll', 0x120          # ShaderManager.cpp: no preshader, partial precision
MOST_MEMORY = 4 << 30                   # for the test and all its processes
LONGEST, SHORT = 1536, 512              # instructions of a pixel shader; the second with OPENBF2_SHORT_SHADERS
WINDOWS_ONLY = ('openbf2_smoke.fx',)     # Direct3D 12 alone uses it
LONG_ONLY = WINDOWS_ONLY + ('openbf2_air.fx', 'openbf2_clouds.fx', 'openbf2_weather.fx')       # the weather itself: there is none with the short ones


class Limits(C.Structure):              # JOBOBJECT_EXTENDED_LIMIT_INFORMATION, 64 bits
    _fields_ = [('times', C.c_int64 * 2), ('flags', C.c_uint32), ('sets', C.c_size_t * 2), ('processes', C.c_uint32),
                ('affinity', C.c_size_t), ('priority', C.c_uint32 * 2), ('io', C.c_uint64 * 6), ('process', C.c_size_t),
                ('job', C.c_size_t), ('peaks', C.c_size_t * 2)]


def limit_memory():
    kernel = C.WinDLL('kernel32', use_last_error=True)
    kernel.CreateJobObjectW.restype = kernel.GetCurrentProcess.restype = C.c_void_p
    job = C.c_void_p(kernel.CreateJobObjectW(None, None))
    limits = Limits(flags=0x200 | 0x2000, job=MOST_MEMORY)      # memory of the job; its end ends its processes
    if not (kernel.SetInformationJobObject(job, 9, C.byref(limits), C.sizeof(limits))
            and kernel.AssignProcessToJobObject(job, C.c_void_p(kernel.GetCurrentProcess()))):
        sys.exit('no memory limit: %s' % C.WinError(C.get_last_error()))

OPEN = C.WINFUNCTYPE(C.c_long, C.c_void_p, C.c_int, C.c_char_p, C.c_void_p, C.POINTER(C.c_void_p), C.POINTER(C.c_uint))
CLOSE = C.WINFUNCTYPE(C.c_long, C.c_void_p, C.c_void_p)
kept = {}
settings = {}                   # what RaDefines.fx answers


def open_include(this, kind, name, parent, data, size):
    path = os.path.join(FOLDER, os.path.basename(name.decode()))
    if os.path.basename(path).lower() == 'radefines.fx':
        # The effects made from a permutation file get the engine's settings this way and no other.
        buffer = C.create_string_buffer(''.join('#define %s %s\n' % item for item in settings.items()).encode())
    elif os.path.exists(path):
        buffer = C.create_string_buffer(open(path, 'rb').read())
    else:
        print('missing include', name)
        return -2147467259
    kept[C.addressof(buffer)] = buffer
    data[0] = C.addressof(buffer)
    size[0] = len(buffer) - 1
    return 0


def close_include(this, data):
    kept.pop(data, None)
    return 0


class Table(C.Structure):
    _fields_ = [('open', OPEN), ('close', CLOSE)]


class Include(C.Structure):
    _fields_ = [('table', C.POINTER(Table))]


class Macro(C.Structure):
    _fields_ = [('name', C.c_char_p), ('value', C.c_char_p)]


table = Table(OPEN(open_include), CLOSE(close_include))
include = Include(C.pointer(table))


def method(this, index, *types):
    slots = C.cast(C.cast(this, C.POINTER(C.c_void_p))[0], C.POINTER(C.c_void_p))
    return C.WINFUNCTYPE(C.c_long, C.c_void_p, *types)(slots[index])


def text(buffer):
    if not buffer:
        return ''
    pointer = C.WINFUNCTYPE(C.c_void_p, C.c_void_p)(C.cast(C.cast(buffer, C.POINTER(C.c_void_p))[0], C.POINTER(C.c_void_p))[3])
    return C.string_at(pointer(buffer)).decode('latin-1')


def longest(blob):
    """Instructions of the longest pixel shader in a compiled effect."""
    pointer = C.WINFUNCTYPE(C.c_void_p, C.c_void_p)(C.cast(C.cast(blob, C.POINTER(C.c_void_p))[0], C.POINTER(C.c_void_p))[3])
    size = C.WINFUNCTYPE(C.c_size_t, C.c_void_p)(C.cast(C.cast(blob, C.POINTER(C.c_void_p))[0], C.POINTER(C.c_void_p))[4])
    data = C.string_at(pointer(blob), size(blob) & ~3)
    most = 0
    for start in range(0, len(data), 4):
        if data[start:start + 4] != b'\x00\x03\xff\xff':       # ps_3_0
            continue
        at = start + 4
        while at < len(data) and data[at:at + 4] != b'\xff\xff\x00\x00':
            token = int.from_bytes(data[at:at + 4], 'little')
            at += 4 + 4 * ((token >> 16 & 0x7FFF) if token & 0xFFFF == 0xFFFE else (token >> 24 & 0xF))
        listing, code = C.c_void_p(), data[start:at + 4]
        if C.WinDLL('d3dcompiler_47.dll').D3DDisassemble(code, C.c_size_t(len(code)), 0, None, C.byref(listing)) >= 0:
            count = re.search(r'approximately (\d+) instruction', text(listing))
            most = max(most, int(count.group(1)) if count else 0)
    return most


def compile_effect(source, defines, library, compile_flags, windows, room):
    if windows:
        defines = dict(defines, OPENBF2_COMPILER=47)
    macros = (Macro * (len(defines) + 1))()
    for i, (name, value) in enumerate(defines.items()):
        macros[i] = Macro(name.encode(), str(value).encode())
    data = source.encode()
    compiler, errors = C.c_void_p(), C.c_void_p()
    if windows:
        code = C.WinDLL('d3dcompiler_47.dll').D3DCompile(data, C.c_size_t(len(data)), None, macros, C.byref(include), None, b'fx_2_0',
                                                         compile_flags, 0, C.byref(compiler), C.byref(errors))
        if code < 0:
            return False, text(errors)
        count = longest(compiler)
        return count <= room, '%d instructions, %d at most' % (count, room)
    d3dx = C.WinDLL(library)
    code = d3dx.D3DXCreateEffectCompiler(data, len(data), macros, C.byref(include), compile_flags,
                                         C.byref(compiler), C.byref(errors))
    message = text(errors)
    if code >= 0:
        blob, errors = C.c_void_p(), C.c_void_p()
        # ID3DXEffectCompiler::CompileEffect follows ID3DXBaseEffect's 57 methods, SetLiteral and GetLiteral.
        code = method(compiler, 57 + 2, C.c_uint, C.POINTER(C.c_void_p), C.POINTER(C.c_void_p))(
            compiler, compile_flags, C.byref(blob), C.byref(errors))
        message += text(errors)
    return code >= 0, message


COMMON = {'NVIDIA': 1, 'ATI': 0, 'SM30': 1, 'SM20': 1, 'RAPATH': 0, 'IS_NV4X': 0,
          'FILTER_STM_DIFF_MIN': 'ANISOTROPIC', 'FILTER_STM_DIFF_MAG': 'LINEAR', 'FILTER_STM_NORM_MIP': 'LINEAR',
          'FILTER_BM_DIFF_MIN': 'ANISOTROPIC', 'FILTER_BM_DIFF_MAG': 'LINEAR', 'FILTER_BM_NORM_MIP': 'LINEAR',
          'FILTER_TRN_DIFF_MIN': 'ANISOTROPIC', 'FILTER_TRN_DIFF_MAG': 'LINEAR', 'FILTER_TRN_MIP': 'LINEAR',
          'FILTER_ROAD_DIFF_MIN': 'ANISOTROPIC', 'FILTER_ROAD_DIFF_MAG': 'LINEAR'}


def engine_names():
    """The names of Direct3D that the engine gives as macros to the effects without a permutation file."""
    path = os.path.join(FOLDER, '..', 'BF2', 'RendDX9', 'ShaderManagerDefines.inc')
    names = dict(re.findall(r'\{ "(\w+)", "([^"]*)" \}', open(path, encoding='utf-8').read()))
    return dict((name, names[name]) for name in names if name not in COMMON)


def switches(base, extras):
    for flags in base:
        for more in extras:
            yield dict((name, 1) for name in flags.split() + more.split())


def static_meshes():
    base = ['_BASE_', '_BASE_ _NBASE_', '_BASE_ _DETAIL_', '_BASE_ _DETAIL_ _NDETAIL_', '_BASE_ _DETAIL_ _DIRT_ _NDETAIL_',
            '_BASE_ _DETAIL_ _DIRT_ _CRACK_ _NDETAIL_ _NCRACK_', '_BASE_ _DETAIL_ _CRACK_', '_BASE_ _PARALLAXDETAIL_',
            '_BASE_ _DETAIL_ _DIRT_ _CRACK_ _NDETAIL_ _NCRACK_ _PARALLAXDETAIL_']
    extras = ['', '_ALPHATEST_', '_LIGHTMAP_', '_SHADOW_', '_POINTLIGHT_', '_LIGHTMAP_ _SHADOW_',
              '_ALPHATEST_ _LIGHTMAP_ _SHADOW_', '_ALPHATEST_ _POINTLIGHT_']
    for flags in switches(base, extras):
        sets = 0
        for switch, name in (('_BASE_', 'TexBasePackedInd'), ('_DETAIL_', 'TexDetailPackedInd'),
                             ('_DIRT_', 'TexDirtPackedInd'), ('_CRACK_', 'TexCrackPackedInd'),
                             ('_LIGHTMAP_', 'TexLightMapPackedInd')):
            if switch in flags or (switch == '_DETAIL_' and ('_PARALLAXDETAIL_' in flags or '_NDETAIL_' in flags)):
                flags[name] = sets
                sets += 1
        flags.update(NUM_TEXSETS=max(sets, 1), NUM_LIGHTS=1)
        yield flags


def bundled_meshes():
    base = [' '.join(c) for n in range(4) for c in itertools.combinations(
        ['_HASNORMALMAP_', '_HASGIMAP_', '_HASENVMAP_', '_USEHEMIMAP_'], n)]
    return switches(base, ['', '_HASUVANIMATION_', '_HASCOLORMAPGLOSS_', '_HASSTATICGLOSS_ _HASDOT3ALPHATEST_',
                           '_HASCOCKPIT_', '_POINTLIGHT_', '_HASCOLORMAPGLOSS_ _POINTLIGHT_', '_HASSHADOW_ _HASSHADOWOCCLUSION_'])


def skinned_meshes():
    base = ['', '_HASNORMALMAP_', '_HASNORMALMAP_ _OBJSPACENORMALMAP_']
    return switches(base, ['', '_USEHEMIMAP_', '_USEHEMIMAP_ _HASENVMAP_', '_POINTLIGHT_', '_USEHEMIMAP_ _HASSHADOW_'])


SETS = {'rashaderstm.fx': static_meshes, 'rashaderbm.fx': bundled_meshes, 'rashadersm.fx': skinned_meshes,
        'terrainshader.fx': lambda: [{'HIGHTERRAIN': 1, 'MIDTERRAIN': 0}, {'HIGHTERRAIN': 0, 'MIDTERRAIN': 1},
                                     {'HIGHTERRAIN': 0, 'MIDTERRAIN': 0}],
        'rashaderleafog.fx': lambda: [{'HASALPHA2MASK': 0}, {'HASALPHA2MASK': 1}]}
# What the engine finds changed in the shaders of some mods: looksOfTheMod of RendDX9/EngineShaderCompiler.h.
LOOKS = {'OPENBF2_GRASS_BOTH_SIDES': 1, 'OPENBF2_GRASS_ALPHA': 127, 'OPENBF2_THICK_GRASS': 1, 'OPENBF2_GRASS_LAMPS': '0.0',
         'OPENBF2_CALM_TREES': 1, 'OPENBF2_FAINT_LAMPS': 1, 'OPENBF2_WATER_EDGES': 1}
for changed in ('undergrowth.fx', 'rashaderleaf.fx', 'rashaderleafpointlight.fx', 'rashaderwater3d.fx'):
    SETS[changed] = lambda: [{}, LOOKS]


# The parameters the game's permutation files list. The engine fills no other: a shader that needs one more
# gives it a value of its own, which a mod that lists it can replace.
LISTED = {
    'rashaderstm.fx': 'FogColor FogRange ShadowMap SinglePointColor StaticGloss StaticSkyColor StaticSpecularColor AlphaTest '
                      'LightMap LightMapOffset Lights ObjectSpaceCamPos ShadowProjMat ShadowTrapMat Transparency '
                      'WorldViewProjection CrackMap CrackNormalMap DetailMap DiffuseMap DirtMap NormalMap NormalUnpack '
                      'ParallaxScaleBias PosUnpack TexUnpack',
    'rashaderbm.fx': 'FogColor FogRange HemiMap HemiMapConstants ShadowMap ShadowOccluderMap SpecularPower ViewProjection '
                     'WorldSpaceCamPos AlphaBlendEnable AlphaTest AlphaTestRef DepthWrite GeomBones HeightOverTerrain '
                     'HemiMapSkyColor Lights ShadowOccProjMat ShadowProjMat ShadowTrapMat Transparency UserData CubeMap '
                     'DiffuseMap GIMap InvHemiHeightScale NormalMap NormalUnpack PosUnpack StaticGloss TexUnpack',
    'rashadersm.fx': 'FogColor FogRange HemiMap HemiMapConstants ShadowMap ShadowOccluderMap SpecularPower AlphaBlendEnable '
                     'AlphaTest AlphaTestRef DepthWrite HeightOverTerrain HemiMapSkyColor Lights MatBones ObjectSpaceCamPos '
                     'ShadowOccProjMat ShadowProjMat ShadowTrapMat Transparency World WorldViewProjection CubeMap DiffuseMap '
                     'NormalMap Reflectivity StaticGloss'}


ENGINE = {'Soaked', 'MeshWorld'}         # set by RaShader::applyInstanceParameters itself, for every permutation


def unlisted(name):
    source = open(os.path.join(FOLDER, name), encoding='utf-8').read()
    declared = re.findall(r'^(?:float|bool|int|Light|texture)[0-9x]*\s+(\w+)(?:\[\d+\])?\s*;', source, re.M)
    declared += re.findall(r'^SURFACE_MAP\(\w+,\s*(\w+)', source, re.M)
    return [item for item in declared if name in LISTED and item not in ENGINE and item not in LISTED[name].split()]


def check(job):
    name, flags, reality, windows, short, depth = job
    source = open(os.path.join(FOLDER, name), encoding='utf-8').read()
    defines = dict(COMMON, OPENBF2_LOG_DEPTH=reality, OPENBF2_DEPTH=depth, OPENBF2_THERMAL=reality, OPENBF2_SHORT_SHADERS=short)
    if name.startswith('rashader'):
        settings.clear()
        settings.update(defines)
        source = ''.join('#define %s %s\n' % item for item in flags.items()) + source
        return job, compile_effect(source, {}, *PERMUTED, windows, SHORT if short else LONGEST)
    return job, compile_effect(source, dict(engine_names(), **dict(defines, **flags)), *OTHERS, windows, SHORT if short else LONGEST)


if __name__ == '__main__':
    limit_memory()
    names = [word for word in sys.argv[1:] if word != '-all'] or sorted(f for f in os.listdir(FOLDER) if f.endswith('.fx'))
    jobs = [(name, flags, reality, True, short, reality) for name in names for flags in SETS.get(name, lambda: [{}])()
            for reality, short in ((0, 0), (1, 0), (1, 1)) if not (short and name in LONG_ONLY)]
    for name in names:
        mine = [job[:3] + (False,) + job[4:] for job in jobs if job[0] == name and job[3] and name not in WINDOWS_ONLY]
        reversed_depth = [job[:5] + (2,) for job in jobs if job[0] == name and not job[4]]       # Direct3D 11 and 12: compiler of Windows only
        jobs += mine if '-all' in sys.argv else mine[::10 if len(mine) > 8 else 1]     # 10: three kinds follow each other
        jobs += reversed_depth if '-all' in sys.argv else reversed_depth[::9 if len(reversed_depth) > 8 else 1]
    failed, most = dict.fromkeys(names, 0), dict.fromkeys(names, 0)
    with concurrent.futures.ProcessPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
        for (name, flags, reality, windows, short, depth), (ok, message) in pool.map(check, jobs):
            count = re.match(r'(\d+) instructions', message)
            most[name] = max(most[name], int(count.group(1)) if count else 0)
            if ok:
                continue
            failed[name] += 1
            if failed[name] <= 3:
                print(name, sorted(k for k in flags if k.startswith('_')), 'reality', reality, 'depth', depth, '' if windows else 'without the compiler of Windows')
                print('   ' + '\n   '.join(message.strip().split('\n')[:12]))
    for name in names:
        for item in unlisted(name):
            failed[name] += 1
            print(name, 'the engine never fills', item)
        print('%s: %d combinations, %d failed, %d instructions at most' % (name, sum(job[0] == name for job in jobs), failed[name], most[name]))
    sys.exit(1 if any(failed.values()) else 0)
