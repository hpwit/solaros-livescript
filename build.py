#!/usr/bin/env python3
"""Build livescript.app.elf, the ESPLiveScript 2 native module for SolarOS.

    python3 build.py --firmware PATH/TO/solar_os [--cc xtensa-esp32s3-elf-gcc] [--output build]

The compiler is compiler/ (a git submodule: hpwit/new-parser); the
SolarOS side is adapter/. Like SolarOS's Lua module, the ELF links newlib for
the pure parts of the C library and defines the stateful ones (heap, stdio,
errno) on the public services, so it imports only what SolarOS exports. It is
then checked with SolarOS's own ELF validator, from the firmware checkout.
"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import tomllib

HERE = Path(__file__).resolve().parent


def run(*args, **kw):
    subprocess.run([str(a) for a in args], check=True, **kw)


def compiler_source(stage):
    source = HERE / "compiler" / "src"
    if not any(source.glob("*.cpp")):
        raise SystemExit("compiler/src is empty: git submodule update --init")
    compiler = stage / "compiler"
    shutil.copytree(source, compiler / "src")
    patches = sorted((HERE / "patches" / "compiler").glob("*.patch"))
    if patches:  # git apply with no file would read stdin
        run("git", "apply", "--no-index", "--whitespace=error", *patches, cwd=compiler,
            env={**os.environ, "GIT_CEILING_DIRECTORIES": str(stage)})
    return compiler / "src"


def build(firmware, output, cc, jobs):
    sys.path.insert(0, str(firmware / "scripts"))
    from build_native_component import HOST_IMPORTS, support_module

    verify = support_module("livescript_elf_verify", firmware / "modules/espdl/verify.py")
    package = tomllib.loads((HERE / "module.toml").read_text())
    sdk = firmware / "include"
    prefix = str(cc).removesuffix("gcc")
    cxx = prefix + "g++"
    common = [
        "-Os", "-g0", "-fPIC", "-fvisibility=hidden", "-ffunction-sections", "-fdata-sections",
        "-fno-common", "-fno-unwind-tables", "-fno-asynchronous-unwind-tables",
    ]
    adapter_sources = sorted((HERE / "adapter").glob("*.cpp"))
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".livescript-", dir=output) as staging:
        stage = Path(staging)
        compiler = compiler_source(stage)
        compiler_sources = sorted(compiler.glob("*.cpp"))
        cxxflags = [
            "-std=gnu++17", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics",
            # Keep diagnostic filenames stable across staging directories.
            f"-ffile-prefix-map={HERE}=.", f"-ffile-prefix-map={stage}=.",
            # Use Xtensa code generation with adapter/idf/ standing in for ESP-IDF.
            "-DESP32=1", "-DESP_PLATFORM=1",
            "-I" + str(HERE / "adapter/idf"), "-I" + str(HERE / "adapter"),
            "-I" + str(compiler), "-I" + str(sdk),
        ]
        compiles = []
        for source in compiler_sources + adapter_sources:
            obj = stage / (source.parent.name + "_" + source.stem + ".o")
            warnings = ["-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter"] if source.parent.name == "adapter" else ["-w"]
            compiles.append(([cxx, *common, *cxxflags, *warnings, "-c", str(source), "-o", str(obj)], obj))
        # compile in parallel
        pending = list(compiles)
        running = []
        while pending or running:
            while pending and len(running) < jobs:
                command, obj = pending.pop(0)
                running.append((subprocess.Popen(command), command))
            process, command = running.pop(0)
            if process.wait() != 0:
                raise SystemExit("compile failed: " + command[-3])
        objects = [obj for _, obj in compiles]

        bundle = stage / "livescript.o"
        local = stage / "livescript-local.o"
        # no --gc-sections here: nothing refers to the .ctors sections (the
        # compiler's global objects), which the final link keeps (layout.ld)
        run(cc, "-nostdlib", "-r", "-Wl,-u,main", *objects,
            "-Wl,--start-group", "-lm", "-lc", "-lgcc", "-Wl,--end-group", "-o", bundle)
        run(prefix + "objcopy", "--keep-global-symbol=main", "--remove-section=.eh_frame*",
            "--set-section-flags", ".rodata*=alloc,load,data,contents", bundle, local)
        artifact = stage / package["artifact"]
        run(cc, "-nostdlib", "-nostartfiles", "-shared", "-Wl,-Bsymbolic,--gc-sections,-e,main",
            "-Wl,--export-dynamic-symbol=main", "-Wl,-T," + str(firmware / "modules/espdl/layout.ld"),
            local, "-o", artifact)
        run(prefix + "strip", "--strip-unneeded", artifact)
        verify.remove_noop_relocations(artifact)
        imports = verify.verify(artifact, HOST_IMPORTS)
        if "solar_os_native_host_v1" not in imports:
            raise SystemExit("livescript did not import the versioned host ABI")

        # SolarOS's loader checks, built for this computer
        check = stage / "elf-check"
        run("cc", "-std=c11", "-O2", "-include", "stdbool.h",
            "-I" + str(firmware / "tests/host"), "-I" + str(sdk), "-I" + str(firmware / "src/services"),
            firmware / "scripts/native_component_check.c", firmware / "src/services/solar_os_native_elf.c",
            "-o", check)
        run(check, artifact, package["id"], str(package["lifecycle_abi"]))
        artifact.replace(output / artifact.name)
    size = (output / package["artifact"]).stat().st_size
    print("%s: %d bytes, imports %s" % (output / package["artifact"], size, ", ".join(sorted(imports))))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--firmware", type=Path, required=True, help="a SolarOS checkout (nilseuropa/solar_os)")
    parser.add_argument("--cc", default=shutil.which("xtensa-esp32s3-elf-gcc") or "xtensa-esp32s3-elf-gcc")
    parser.add_argument("--output", type=Path, default=HERE / "build")
    parser.add_argument("--jobs", type=int, default=8)
    args = parser.parse_args()
    build(args.firmware.resolve(), args.output.resolve(), args.cc, args.jobs)
