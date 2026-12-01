#!/bin/bash
# Render every Mermaid diagram (*.mmd) in this folder to a PNG next to it.
# Needs the Mermaid CLI: npm install -g @mermaid-js/mermaid-cli
# (Current mmdc versions have no --width option; --scale 2 gives sharp images.)
cd "$(dirname "$0")" || exit 1

for f in *.mmd; do
    name="${f%.mmd}"
    echo "GENERATING: $name.mmd"
    mmdc -i "$name.mmd" -o "$name.png" --scale 2
done
