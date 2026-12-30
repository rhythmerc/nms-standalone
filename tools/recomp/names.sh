#!/bin/sh
# Puts names to the frames nms_pc prints: names.sh <nms_pc> < its output. N_, M_ and L_ are the game's functions, by address.
while IFS= read -r line; do case $line in
    *" frames:"*) echo "${line%%:*}:"; llvm-symbolizer --obj="$1" --functions=linkage --no-inlines --relative-address $(echo "$line" | grep -o '0x[0-9a-f]*') | awk 'NF && !/:[0-9]+:[0-9]+$/' | awk '{print "  " $0}' | head -44 ;;
    *) printf '%s\n' "$line" ;;
esac; done
