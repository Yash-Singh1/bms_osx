"""Select portable translation units from the existing VPC project graph."""

import json
from pathlib import Path
import sys

here = Path(__file__).resolve().parent
root = here.parents[3]
data = json.loads((here.parent / "macos/build/projects.json").read_text())
skip = {"BlackMesaUI", "GameUI2", "bugreporter_filequeue", "bugreporter_public", "serverplugin_empty", "bsppack",
        "vtex_dll", "video_quicktime", "sourcevr", "dedicated", "replay", "shaderapiempty"}
omit = {"PROTECTED_THINGS_ENABLE", "sprintf", "strncpy", "USE_BREAKPAD_HANDLER", "USE_WEBM_FOR_REPLAY", "DEV_BUILD", "BINK_VIDEO", "VOICE_OVER_IP"}
lines = []

for name, spec in data.items():
    if spec["dedicated"] or name in skip or spec["kind"] == "program":
        continue
    base = root / spec["dir"]
    sources = []
    for path in spec["sources"]:
        source = (base / path).resolve()
        if name == "vaudio_vorbis" and source.name == "VorbisStream.cpp":
            source = here / "vorbis.cpp"
        if source.name in ("memoverride.cpp", "bzip2.c", "processor_detect_linux.cpp", "voice_record_openal.cpp", "host_phonehome.cpp", "sv_uploadgamestats.cpp",
                           "pathmatch.cpp", "cpu_posix.cpp", "coroutine.cpp", "downloadthread.cpp", "crypto.cpp"):
            continue
        if not source.exists():
            source = source.with_name(source.name.lower())
        if not source.is_file():
            raise SystemExit(f"Missing {source}")
        sources.append(source.relative_to(root))
    if not sources:
        continue
    target   = f"bms-{name}"
    includes = [f'"${{bms_root}}/{(base / path).resolve().relative_to(root).as_posix()}"' for path in spec["includes"]]
    defines  = [d for d in spec["defines"] if d.split("=")[0] not in omit]
    units    = [f'"${{bms_root}}/{p.as_posix()}"' for p in sources]
    lines += [f"add_library({target} STATIC EXCLUDE_FROM_ALL {' '.join(units)})",
              f"target_compile_definitions({target} PRIVATE {' '.join(defines)})",
              f"target_include_directories({target} PRIVATE {' '.join(includes)})",
              f"target_compile_options({target} PRIVATE -w $<$<COMPILE_LANGUAGE:CXX>:-frtti>)",
              f"target_link_libraries({target} PRIVATE bms-platform)",
              f"add_dependencies(bms-components {target})"]

# link private copies of the tier libraries just as Waf does for each DLL.
registry = []
for name, spec in data.items():
    if spec["kind"] != "shlib" or spec["dedicated"] or name in skip or name in ("libtier0", "libvstdlib", "libtogl"):
        continue
    libraries = [name, *(n for n in spec["links"] if data[n]["kind"] == "stlib")]
    inputs    = " ".join(f"$<TARGET_FILE:bms-{n}>" for n in libraries)
    deps      = " ".join(f"bms-{n}" for n in libraries)
    output    = f"${{CMAKE_CURRENT_BINARY_DIR}}/{name}.o"
    lines += [f'add_custom_command(OUTPUT "{output}"',
              f'    COMMAND "${{Python3_EXECUTABLE}}" -B "${{CMAKE_CURRENT_SOURCE_DIR}}/modules.py" "${{bms_ld}}" "{output}" {name} {inputs}',
              f'    DEPENDS {deps} modules.py VERBATIM)',
              f'list(APPEND bms_objects "{output}")']
    registry.append(f'BMS_MODULE({name})')
dest = Path(sys.argv[1])
for path, entries in ((dest, lines), (dest.with_name("factories.inc"), registry)):
    contents = "\n".join(entries) + "\n"
    if not path.is_file() or path.read_text() != contents:
        path.write_text(contents)
