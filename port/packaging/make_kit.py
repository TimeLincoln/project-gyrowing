#!/usr/bin/env python3
"""Fill the package: the launcher, and its kit with all that making the program from the player's copy takes.

  make_kit.py BUILD_DIR OUT_DIR --version V --llvm DIR
  make_kit.py BUILD_DIR OUT_DIR --version V --llvm DIR --windows --gen DIR --cc DIR --translator FILE

After the Cubello port's. BUILD_DIR is a finished build; its objects made from generated/ (the game's) are left
out, and the kit has only the rest. --llvm is an llvm-mingw release for Linux. generated/ is read for which system
headers and libraries its files need: only those are packed.
"""
import argparse, hashlib, os, pathlib, shlex, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

ap = argparse.ArgumentParser()
ap.add_argument("build"); ap.add_argument("out")
ap.add_argument("--version", required=True); ap.add_argument("--llvm", required=True)
ap.add_argument("--windows", action="store_true", help="a Windows package: --llvm and --cc are one llvm-mingw release")
ap.add_argument("--cc", help="the llvm-mingw that runs on the player's Windows")
ap.add_argument("--translator", help="translator.exe (PyInstaller, built on Windows)")
ap.add_argument("--gen", help="stands in for generated/port-gen when there is no game")
o = ap.parse_args()
WIN = o.windows; EXE = ".exe" if WIN else ""
HERE = pathlib.Path(__file__).resolve().parent; PORT = HERE.parent; ROOT = PORT.parent
GEN = pathlib.Path(o.gen).resolve() if o.gen else ROOT / "generated/port-gen"
BUILD, OUT, LLVM = (pathlib.Path(p).resolve() for p in (o.build, o.out, o.llvm))
KIT = OUT / "kit"
TARGET = "x86_64-w64-windows-gnu" if WIN else "x86_64-linux-gnu"

def run(args, **k):
    p = subprocess.run([str(a) for a in args], text=True, capture_output=True, **k)
    if p.returncode: sys.exit(f"{args[0]} failed:\n{p.stderr[-4000:]}")
    return p.stdout
def put(src, dst):
    dst.parent.mkdir(parents=True, exist_ok=True); shutil.copyfile(src, dst)   # a link is followed
    if os.access(src, os.X_OK): dst.chmod(0o755)
def tree(src, dst):
    for f in sorted(src.rglob("*")):
        if f.is_file(): put(f, dst / f.relative_to(src))
if OUT.exists(): sys.exit(f"{OUT} is there already")
KIT.mkdir(parents=True)

# ---- the game code's compile flags
commands = run(["ninja", "-C", BUILD, "-t", "commands", "starfoxzero" + EXE]).splitlines()
one = shlex.split(next(c for c in commands if c.endswith("/code_000.c")))
flags, skip = ["--no-default-config"], False
for a in one[1:]:
    if skip: skip = False; continue
    if a in ("-MT", "-MF", "-o", "-c"): skip = True; continue
    if a == "-MD" or a.startswith("-I") or a.startswith("-ffile-prefix-map="): continue
    flags.append(a)
flags += ["-I", "include"]
(KIT / "cc.txt").write_text("\n".join(flags) + "\n")
tree(PORT / "runtime/include", KIT / "include")

# ---- the link: the port's objects and libraries, and where the game's objects go
link = shlex.split(commands[-1].split(" && ")[1])
line = ["--no-default-config", "--driver-mode=g++", "-fuse-ld=lld", "-s"]
line += ["-stdlib=libc++", "-rtlib=compiler-rt", "-unwindlib=libunwind", "-mwindows"] if WIN else [
    "-stdlib=libstdc++", "-rtlib=libgcc", "-unwindlib=libgcc", "-static-libstdc++", "-static-libgcc"]
names, used, shared, skip = {}, set(), [], False
for a in link[1:]:
    if skip: skip = False; continue
    if a == "-o": skip = True; continue
    if a.startswith(("-Wl,--dependency-file", "-fuse-ld", "-static-lib")) or a == "-Xlinker" or a.startswith("--dependency-file"): continue
    if a.startswith(("-Wl,-rpath", "-Wl,--out-implib")): continue
    if a.startswith("-"): line.append(a); continue
    if a.endswith("libgamecode.a"): line.append("@GAME@"); continue
    f = (BUILD / a).resolve()
    if not f.is_file(): sys.exit(f"the link names {a}, which is not there")
    if a not in names:
        is_shared = ".so" in f.name                                  # (Windows: import libraries, DLLs below)
        n = pathlib.Path(a).name
        if is_shared:                                               # by the name it is loaded by
            n = next(l.split()[1] for l in run(["objdump", "-p", f]).splitlines() if l.split()[:1] == ["SONAME"])
            shared.append((f, n))
        while n in used: n = "_" + n
        names[a] = n; used.add(n); put(f, KIT / "native" / n)
    line.append("@KIT@/native/" + names[a])
if "@GAME@" not in line: sys.exit("the link does not name the game's library")
line += [] if WIN else ["-lm", "-Wl,-rpath,$ORIGIN"]
(KIT / "link.txt").write_text("\n".join(line) + "\n")

deps = run(["ninja", "-C", BUILD, "-t", "deps"])
for block in deps.split("\n\n"):                                    # nothing packed was made from the game
    obj = block.split(":")[0]
    if "port-gen" in block and obj in names: sys.exit(f"{obj} is made from the game")
for f in (KIT / "native").iterdir():
    if f.suffix in (".a", ".o"): subprocess.run([LLVM / "bin/llvm-strip", "--strip-debug", f], check=False, stderr=subprocess.DEVNULL)

if WIN:
    # ---- the programs, and what goes beside the made program
    CC = pathlib.Path(o.cc).resolve()
    runtime = [CC / "bin/libc++.dll", CC / "bin/libunwind.dll"]
    put(pathlib.Path(o.translator), KIT / "bin/translator.exe")
    put(BUILD / "wwhd-extract.exe", KIT / "bin/wwhd-extract.exe")
    for f in runtime: put(f, KIT / "bin" / f.name)
    sdl_dll = BUILD / "_deps/sdl3-build/SDL3.dll"
    for f in [sdl_dll, *runtime]: put(f, KIT / "files" / f.name)
    put(sdl_dll, OUT / "SDL3.dll")
    # ---- the toolchain: clang, lld, and the 64-bit Windows headers and libraries, whole
    major = next(p.name for p in (CC / "lib/clang").iterdir())
    put(CC / f"bin/clang-{major}.exe", KIT / "cc/bin/clang.exe")
    put(CC / "bin/ld.lld.exe", KIT / "cc/bin/ld.lld.exe")
    for f in (CC / "bin").glob("*.dll"):
        if f.name.startswith(("libLLVM", "libclang-cpp", "libc++", "libunwind")): put(f, KIT / "cc/bin" / f.name)
    tree(CC / "lib/clang" / major / "include", KIT / "cc/lib/clang" / major / "include")
    for f in (CC / "lib/clang" / major / "lib/windows").glob("*x86_64*"): put(f, KIT / "cc/lib/clang" / major / "lib/windows" / f.name)
    shared_headers = CC / "include" if (CC / "include/windows.h").is_file() else CC / "generic-w64-mingw32/include"
    for f in sorted(shared_headers.rglob("*")):
        if f.is_file() and "c++" not in f.relative_to(shared_headers).parts: put(f, KIT / "cc/sysroot/include" / f.relative_to(shared_headers))
    tree(CC / "x86_64-w64-mingw32/lib", KIT / "cc/sysroot/x86_64-w64-mingw32/lib")
    # ---- the launcher
    run([LLVM / "bin/x86_64-w64-mingw32-clang", "-std=gnu17", "-O2", "-s", "-Wall", "-mwindows",
         "-I", BUILD / "_deps/sdl3-src/include", *sorted((PORT / "launcher").glob("*.c")), BUILD / "_deps/sdl3-build/libSDL3.dll.a",
         "-o", OUT / "StarFoxZero.exe"])
else:
    # ---- the programs, and what goes beside the made program
    put(BUILD / "translator/translator", KIT / "bin/translator")
    put(BUILD / "wwhd-extract", KIT / "bin/wwhd-extract")
    for f, n in shared:
        put(f, KIT / "files" / n); put(f, OUT / "lib" / n)
    (KIT / "files").mkdir(exist_ok=True)

    # ---- the toolchain: clang and lld, and of its headers and the system's libraries those that are read
    real = next(p for p in sorted((LLVM / "bin").glob("clang-[0-9]*")) if p.name.split("-")[1].isdigit())
    major = real.name.split("-")[1]
    put(real, KIT / "cc/bin/clang"); put(LLVM / "bin/lld", KIT / "cc/bin/ld.lld")
    for f in list((LLVM / "lib").glob("libLLVM*.so*")) + list((LLVM / "lib").glob("libclang-cpp.so*")):
        if not f.is_symlink(): put(f, KIT / "cc/lib" / f.name)
    for f in ("libz.so.1", "libzstd.so.1", "libstdc++.so.6", "libgcc_s.so.1", "libssl.so.3", "libcrypto.so.3"):
        put(pathlib.Path("/lib/x86_64-linux-gnu") / f, KIT / "cc/lib" / f)
    clang = [real, "--target=" + TARGET]
    resource = os.path.realpath(LLVM / "lib/clang" / major)

    def toolchain(p):                                                   # a file of the toolchain to its place in the kit
        p = pathlib.Path(p)
        for base, to in ((pathlib.Path(resource), f"lib/clang/{major}"), (LLVM / "lib/clang" / major, f"lib/clang/{major}"),
                         ("/usr", "sysroot/usr"), ("/lib", "sysroot/lib"), ("/lib64", "sysroot/lib64")):
            if p.is_relative_to(base): put(p, KIT / "cc" / to / p.relative_to(base)); return True
        return False

    def headers(s):
        t = run(clang + [f for f in flags if f not in ("-I", "include")] + ["-I", PORT / "runtime/include", "-I", GEN, "-M", s])
        return shlex.split(t.replace("\\\n", " "))[1:]
    reads = set()
    with ThreadPoolExecutor(8) as ex:
        for h in ex.map(headers, sorted(GEN.glob("*.c"))): reads |= {os.path.normpath(x) for x in h}
    for h in sorted(reads):
        if not toolchain(h) and not pathlib.Path(h).is_relative_to(ROOT): sys.exit(f"where does {h} go?")

    objects = sorted((BUILD / "CMakeFiles/gamecode.dir").rglob("*.o"))
    if len(objects) < 10: sys.exit("the build's game objects are not there")
    words = []
    for l in line:
        if l == "@GAME@": words += objects
        else: words.append(l.replace("@KIT@", str(KIT)))
    probe, d = OUT / "probe", OUT / "probe.d"
    run(clang + words + ["-o", probe, "-Wl,--dependency-file=" + str(d)], env=dict(os.environ, PATH=f"{LLVM}/bin:" + os.environ["PATH"]))
    for f in shlex.split(d.read_text().split("\n\n")[0].replace("\\\n", " "))[1:]:
        f = os.path.normpath(f)
        if not f.startswith((str(BUILD), str(KIT))) and not toolchain(f): sys.exit(f"where does {f} go?")
    probe.unlink(); d.unlink()
    for f in ("crtbegin.o", "crtbeginS.o", "crtend.o", "crtendS.o"):     # by these clang knows the folder
        toolchain("/usr/lib/gcc/x86_64-linux-gnu/12/" + f)

    # ---- the launcher
    sdl = next(f for f, n in shared if n.startswith("libSDL3"))
    run([real, "--target=" + TARGET, "--no-default-config", "-fuse-ld=lld", "-rtlib=libgcc", "-std=gnu17", "-O2", "-s", "-Wall",
         "-I", BUILD / "_deps/sdl3-src/include", *sorted((PORT / "launcher").glob("*.c")), sdl,
         "-lm", "-ldl", "-lpthread", "-Wl,-rpath,$ORIGIN/lib", "-o", OUT / "launcher"],
        env=dict(os.environ, PATH=f"{LLVM}/bin:" + os.environ["PATH"]))

# ---- licences, and the version
L = KIT / "licenses"
put(ROOT / "LICENSE", L / "GPL-3.0.txt"); put(PORT / "LICENSE", L / "MPL-2.0-host.txt")
put(PORT / "assets/glyphs/LICENSE.txt", L / "Kenney-CC0.txt"); put(HERE / "NOTICES.md", L / "NOTICES.md")
for f in (LLVM / "LICENSE.TXT", pathlib.Path(o.cc or o.llvm) / "LICENSE.TXT"):
    if f.is_file(): put(f, L / "LLVM.txt")
for dep in sorted((BUILD / "_deps").glob("*-src")):
    for n in ("LICENSE", "LICENSE.txt", "LICENSE.md", "COPYING"):
        if (dep / n).is_file(): put(dep / n, L / f"{dep.name[:-4]}.txt"); break
here = str(ROOT).encode()
for f in OUT.rglob("*"):
    if f.is_file() and f.parent.name != "bin" and here in f.read_bytes(): print(f"warning: {f} names this computer's folder")
digest = hashlib.sha256()
for f in sorted(KIT.rglob("*")):
    if f.is_file(): digest.update(str(f.relative_to(KIT)).encode() + b"\0" + hashlib.sha256(f.read_bytes()).digest())
(KIT / "ID").write_text(f"{o.version} {digest.hexdigest()[:12]}\n")
print((KIT / "ID").read_text().strip(), sum(f.stat().st_size for f in OUT.rglob("*") if f.is_file()) >> 20, "MB")
