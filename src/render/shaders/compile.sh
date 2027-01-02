#!/bin/sh
# Compiles our shaders into compiled/*.h (SPIR-V, as arrays): needs glslangValidator and, for its optimizer, spirv-tools.
cd "$(dirname "$0")"
T=$(mktemp -d) && trap 'rm -r "$T"' EXIT; k=0
EYES='sea.vert sea.frag sea.frag:MARK globe.vert globe.frag globe.frag:AIR ring.vert ring.frag impostor.vert impostor.frag rock.vert rock.frag effects.vert mesh.vert mesh.vert:MANY mesh.vert:SKINNED mesh.vert:CAST mesh.vert:MANY:CAST mesh.frag mover.vert mover.vert:MANY mover.vert:SKINNED ground.vert ground.frag glow.frag nook.frag smoke.frag sky.vert sky.frag sky.frag:OVER stars.vert stars.frag particles.vert particles.frag line.vert line.frag grid.vert grid.frag scan.frag panel.vert panel.vert:SKINNED haze.vert haze_soft.frag galaxy.frag dark.vert sun.vert path.vert shown.frag effects.frag effects.frag:READS unsampled.frag ghost.frag decal.vert decal.frag' # (these for one eye, and for both in one pass)
LEAN='sea.frag globe.frag globe.frag:AIR ring.frag impostor.frag rock.frag mesh.frag mesh.frag:DARK mesh.frag:COVER mesh.frag:DARK:COVER mesh.frag:WHOLE mesh.frag:WHOLE:DARK mesh.frag:WHOLE:MEADOW mesh.frag:WHOLE:DARK:MEADOW mesh.vert:MANY:LIT ground.vert:RATED ground.frag ground.frag:DARK sky.frag sky.frag:OVER stars.frag particles.frag particles.frag:HALF line.frag grid.frag scan.frag ghost.frag decal.frag' # (and for both eyes, a headset's own GPU)
for f in $(for e in $EYES; do echo $e:EYES; done) $(for e in $LEAN; do echo $e:EYES:LEAN; done) plants.comp theirs.frag ghost.frag decal.vert decal.frag heights.frag bake.frag caustics.frag sea.vert sea.frag sea.frag:MARK globe.vert globe.frag globe.frag:AIR ring.vert ring.frag impostor.vert impostor.frag mesh.vert mesh.vert:MANY mesh.vert:SKINNED mesh.vert:CAST mesh.vert:MANY:CAST mesh.frag mover.vert mover.vert:MANY mover.vert:SKINNED ground.vert ground.vert:CAST ground.frag rock.vert rock.frag around.vert around.frag shadow.frag shadow.frag:COVER shadow_solid.frag clouds.vert waves.frag clouds.frag clouds_even.frag space.frag glow.frag nook.frag sky.vert sky.frag sky.frag:OVER stars.vert stars.frag particles.vert particles.frag line.vert line.frag grid.vert grid.frag scan.frag panel.vert panel.vert:SKINNED panel.frag haze.frag dark.frag sun.frag path.frag; do
    {
    n=$(echo $f | tr . _ | sed "s/:MANY/_many/; s/:SKINNED/_skinned/; s/:CAST/_cast/; s/:WHOLE/_whole/; s/:DARK/_dark/; s/:COVER/_cover/; s/:READS/_reads/; s/:MEADOW/_meadow/; s/:LIT/_lit/; s/:AIR/_air/; s/:MARK/_mark/; s/:OVER/_over/; s/:HALF/_half/; s/:RATED/_rated/; s/:EYES/_eyes/; s/:LEAN/_lean/"); D=$(echo $f | sed "s/^[^:]*//; s/:/ -D/g"); f=${f%%:*}
    glslangValidator -V --target-env vulkan1.1 $D -Os $f -o "$T/$n.spv" >/dev/null || glslangValidator -V --target-env vulkan1.1 $D $f -o "$T/$n.spv" || touch "$T/failed"
    { echo "// Made by compile.sh from $f. Do not edit."; echo "#pragma once"; echo "alignas(4) inline constexpr unsigned char ${n}_spv[] = {"; od -An -v -tx1 "$T/$n.spv" | sed 's/ \([0-9a-f][0-9a-f]\)/0x\1,/g'; echo "};"; } > compiled/$n.h
    } &
    k=$((k + 1)); [ $((k % 12)) != 0 ] || wait
done
wait
[ ! -e "$T/failed" ]
