"""The upscaler's pass (the engine's temporal.frag) in cut-down versions, to time its steps on a headset: docs/QUEST.md, "The upscaler, step by step".

  python tools/render/upscaler_steps.py <out folder>      (needs glslangValidator and spirv-opt)

Each version is <name>.still.spv and <name>.moves.spv, for where nothing moves by itself and where something does; here both are the same, so that the times compare. Put them into the app's `up` folder; a line `up=<name>` of
the tune file (src/render/live.h) then uses them. They are made from the shader as it is: if a place they change is no longer there, this stops.
"""
import importlib.util, pathlib, sys, tempfile
ENGINE = pathlib.Path(__file__).resolve().parents[2] / 'engine/revisited-engine/src/render/shaders'
spec = importlib.util.spec_from_file_location('compile_shaders', ENGINE / 'compile_shaders.py')
shaders = importlib.util.module_from_spec(spec); spec.loader.exec_module(shaders)

def ends(color, depth='1.0'):
    return ' { o_color = vec4(%s, 1.0); o_history = vec4(%s, %s); return; }\n' % (color, color, depth)

NOISE = 'fract(gl_FragCoord.xyx * vec3(0.7548777, 0.5698403, 0.3819660) + gl_FragCoord.yxy * vec3(0.2451223, 0.6180340, 0.1380340))'
MAIN = 'void main() {\n'
OWN = '    mediump vec4 own = LOOK(0, 0);\n'
FIVE = '    mediump vec4 n = LOOK(0, -1), s = LOOK(0, 1), e = LOOK(1, 0), w = LOOK(-1, 0);\n'
WAY = '        const vec4 last = was_at[v_layer]'
SAME = '            // The same surface when one of the four depths'
GATHER = 'then = textureGather(u_history, vec3(clamp(was * before.xy, vec2(1.0), before.xy - 1.0) * before.zw, float(v_layer)), 3)'
ONE = 'if (reach.w < 0.5) return'
THIN = 'if (thin.x > 0.0) {'
MOVED = 'if (movers.x > 0.0) there'
LEFT = 'if (left.x > 0.0) {'
HELD = 'clamp(to_ycc(history_at(was)), mean - most, mean + most)'
LOOK = 'texelFetch(u_color, ivec3(clamp(here + ivec2(x, y), ivec2(part.xy), ivec2(part.zw)), v_layer), 0)'
AFTER = 'mediump vec3 seen(vec3 c)'

# The same reads with the same instructions, but all from 16 x 16 texels, which stay in the first cache.
HOT_HISTORY = [('textureLod(u_history, vec3(', 'textureLod(u_history, hot(', 6), ('textureGather(u_history, vec3(', 'textureGather(u_history, hot(', 1),
               ('// Catmull-Rom', 'vec3 hot(vec2 p, float l) { return vec3(fract(p * 126.0) / 126.0 + 0.25, l); }\nvec3 hot(float x, float y, float l) { return hot(vec2(x, y), l); }\n// Catmull-Rom', 1)]
HOT_FRAME = [(LOOK, 'texelFetch(u_color, ivec3((clamp(here + ivec2(x, y), ivec2(part.xy), ivec2(part.zw)) & 15) + 512, v_layer), 0)', 1)]
HOT_MOVERS = [('textureGather(movers, vec3(at * picture.zw, layer), 3)', 'textureGather(movers, vec3(fract(at * picture.zw * 60.0) / 60.0 + 0.2, layer), 3)', 1),
              ('textureGather(u_left, vec3(clamp(was * left.xy, vec2(1.0), left.xy - 1.0) * left.zw, float(v_layer)), 3)', 'textureGather(u_left, vec3(fract(was * left.xy * left.zw * 60.0) / 60.0 + 0.2, float(v_layer)), 3)', 1)]

FORMS = { # name: (the shader for what moves by itself, over all of the view?, changes); without `up=`: as in the game, that one only where something does
    # built up, each to its end; without what is for moving things
    'a-flat': (0, [(MAIN, MAIN + ends('vec3(0.5)'), 1)]),
    'a-noise': (0, [(MAIN, MAIN + ends(NOISE, 'fract(gl_FragCoord.x * 0.7548777)'), 1)]),
    'b-one': (0, [(OWN, OWN + ends('own.rgb', 'own.a'), 1)]),
    'c-five': (0, [(FIVE, FIVE + ends('(own.rgb + n.rgb + s.rgb + e.rgb + w.rgb) * 0.2', 'own.a'), 1)]),
    'd-frame': (0, [(WAY, ends('c', 'depth') + WAY, 1)]),
    'e-history1': (0, [(SAME, ends('mix(history_at(was), c, 0.1)', 'depth') + SAME, 1), (ONE, 'if (true) return', 1)]),
    'f-history5': (0, [(SAME, ends('mix(history_at(was), c, 0.1)', 'depth') + SAME, 1)]),
    'g-nothin': (0, [(THIN, 'if (false) {', 1)]),
    'h-still': (0, []),
    # all of it, with what is for moving things, and all but one thing
    'full': (1, []),
    'no-thin': (1, [(THIN, 'if (false) {', 1)]),
    'no-movers': (1, [(MOVED, 'if (false) there', 1)]),
    'no-left': (1, [(LEFT, 'if (false) {', 1)]),
    'no-gather': (1, [(GATHER, 'then = vec4(sqrt(max(expected, 0.0)))', 1)]),
    'one-tap': (1, [(ONE, 'if (true) return', 1)]),
    'no-history': (1, [(HELD, 'clamp(mean, mean - most, mean + most)', 1)]),
    # what the memory costs
    'hot-frame': (1, HOT_FRAME),
    'hot-history': (1, HOT_HISTORY),
    'hot-movers': (1, HOT_MOVERS),
    'hot-all': (1, HOT_FRAME + HOT_HISTORY + HOT_MOVERS),
}

def main():
    to = pathlib.Path(sys.argv[1]); to.mkdir(parents=True, exist_ok=True)
    source = (ENGINE / 'temporal.frag').read_text().replace('#include "movers.glsl"\n', (ENGINE / 'movers.glsl').read_text())
    for name, (moves, changes) in FORMS.items():
        text = source
        for old, new, times in changes:
            if text.count(old) != times: raise SystemExit('%s: "%s" is there %d times, not %d' % (name, old[:60], text.count(old), times))
            text = text.replace(old, new)
        with tempfile.TemporaryDirectory() as tmp:
            at = pathlib.Path(tmp) / 'form.frag'; at.write_text(text)
            for way in ('still', 'moves'):
                defines = ['UPSCALE'] + ([] if moves else ['STILL'])
                (to / ('%s.%s.spv' % (name, way))).write_bytes(shaders.vulkan_spirv(tmp, way, at, defines))
        print(name)

main()
