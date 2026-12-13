# Flatdeck porttest (offline, synthetic donor)
Scratch copy: ~/.hermes/cache/scratch/or-copy (OpenRage rsync, originals untouched; test appended to model/tests.rs, see porttest_serviceluik.patch).
Reproduce:
cd ~/.hermes/cache/scratch/or-copy
PORTTEST_OUT=~/.hermes/cache/scratch/porttest PORTTEST_GLTF=/path/to/home/projects/gta6-cruiseschipmod/proeven/portproef/serviceluik/serviceluik.gltf cargo test -p or-cli --lib porttest_ -- --nocapture
Result: 3 vertices/1 triangle donor -> 380 vertices/188 triangles; readback min=[-0.38,-0.39,-4.9e-8] max=[0.38,0.39,0.004] (glTF Y-up -> RAGE Z-up swap).
