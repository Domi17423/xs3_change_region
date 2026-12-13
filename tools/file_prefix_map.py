from pathlib import Path

Import("env")

project = Path(env.subst("$PROJECT_DIR")).resolve()
core = Path(env.subst("$PROJECT_CORE_DIR")).resolve() if env.subst("$PROJECT_CORE_DIR") else None

maps = ["-ffile-prefix-map=%s=." % project]
if core and core != project:
    maps.append("-ffile-prefix-map=%s=.pio-core" % core)

env.Append(CCFLAGS=maps, CXXFLAGS=maps, CFLAGS=maps, ASFLAGS=maps, LINKFLAGS=maps)
print("file_prefix_map: " + " ".join(maps))
