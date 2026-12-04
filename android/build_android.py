#!/usr/bin/env python3
"""
Builds a complete, zipaligned, v1/v2/v3-signed Android APK (arm64-v8a + armeabi-v7a)
of the standard Card Wars game with uncompressed zero-copy assets/data.pak streaming.
"""
import concurrent.futures
import os
import pathlib
import shutil
import subprocess
import sys
import time
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
ANDROID_DIR = ROOT / "android"
DEFAULT_SDK = pathlib.Path(os.environ.get(
    "ANDROID_SDK_ROOT",
    r"C:\Users\avkj1\.gemini\antigravity\brain\68f771a2-d89b-4124-80d2-847a5dc88463\scratch\android_sdk",
))

SDK = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_SDK
OUT_APK = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else (ROOT / "build" / "CardWars-Android.apk")

NDK = SDK / "ndk" / "27.2.12479018"
TC_BIN = NDK / "toolchains" / "llvm" / "prebuilt" / "windows-x86_64" / "bin"
GLUE_DIR = NDK / "sources" / "android" / "native_app_glue"
BUILD_TOOLS = SDK / "build-tools" / "34.0.0"
ANDROID_JAR = SDK / "platforms" / "android-34" / "android.jar"
RAY_INC = SDK / "raylib-5.5" / "src"
RAY_LIBS = SDK / "raylib_android_libs"

AAPT2 = str(BUILD_TOOLS / "aapt2.exe")
D8 = str(BUILD_TOOLS / "d8.bat")
ZIPALIGN = str(BUILD_TOOLS / "zipalign.exe")
APKSIGNER = str(BUILD_TOOLS / "apksigner.bat")
LLVM_NM = str(TC_BIN / "llvm-nm.exe")
LLVM_READELF = str(TC_BIN / "llvm-readelf.exe")

WORK = pathlib.Path(os.environ.get("TEMP", str(ROOT / "build"))) / "cw_android_build"
WORK.mkdir(parents=True, exist_ok=True)
OUT_APK.parent.mkdir(parents=True, exist_ok=True)

DATA_PAK = ROOT / "build" / "data.pak"
if not DATA_PAK.exists():
    sys.exit(f"Missing {DATA_PAK} — run build/cw_pack.exe first")

CORE = [
    "src/Ability.cpp", "src/CardCatalog.cpp", "src/CardPtLayout.cpp", "src/DeckBuilder.cpp",
    "src/DeckLibrary.cpp", "src/Game.cpp", "src/GameScripts.cpp", "src/Bot.cpp", "src/Decisions.cpp",
    "src/NeuralPolicy.cpp", "src/LearnedPolicy.cpp", "src/StrongBot.cpp", "src/BotLevels.cpp",
    "src/ValueNet.cpp", "src/Priority.cpp", "src/Command.cpp", "src/Settings.cpp",
    "src/PlayerStats.cpp", "src/CardScripts.cpp",
    "src/scripts/Groups.cpp", "src/scripts/FinnJake.cpp", "src/scripts/BmoLady.cpp",
    "src/scripts/IceKingMarceline.cpp", "src/scripts/LemongrabGunter.cpp",
    "src/scripts/FionnaCake.cpp", "src/scripts/FlameFern.cpp",
    "src/scripts/PeppermintMagicMan.cpp", "src/scripts/Doubles.cpp", "src/scripts/DoublesB.cpp",
]
NET = [
    "src/Net.cpp", "src/Online.cpp", "src/HttpClient.cpp", "src/CatalogLoader.cpp",
    "src/ImageCache.cpp", "src/PtCardPatcher.cpp", "src/PakVfs.cpp", "src/AndroidBridge.cpp",
]
UI = [
    "src/ui/Theme.cpp", "src/ui/CardRenderer.cpp", "src/ui/CardBack.cpp", "src/ui/Hud.cpp",
    "src/ui/RoundedCards.cpp", "src/ui/TableArt.cpp", "src/ui/Audio.cpp", "src/ui/WinWindow.cpp",
]
ALL_SRCS = CORE + NET + UI + ["src/gui_main.cpp"]

ABIS = [
    ("arm64-v8a", "aarch64-linux-android24-clang++.cmd", ["-march=armv8-a"], ["-Wl,-z,max-page-size=16384"]),
    ("armeabi-v7a", "armv7a-linux-androideabi24-clang++.cmd", ["-march=armv7-a", "-mfloat-abi=softfp", "-mfpu=vfpv3-d16"], []),
]


def run_cmd(cmd, desc):
    p = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if p.returncode != 0:
        print(f"=== FAILED: {desc} (exit {p.returncode}) ===")
        if p.stdout.strip():
            print(p.stdout)
        if p.stderr.strip():
            print(p.stderr)
        sys.exit(p.returncode)
    return p.stdout


def build_native_abi(abi, cxx_name, extra_cflags, extra_ldflags):
    cxx = str(TC_BIN / cxx_name)
    obj_dir = WORK / "objs" / abi
    obj_dir.mkdir(parents=True, exist_ok=True)
    so_path = WORK / "lib" / abi / "libcardwars.so"
    so_path.parent.mkdir(parents=True, exist_ok=True)
    ray_lib = str(RAY_LIBS / abi / "libraylib.a")

    cflags = [
        cxx, "-c", "-std=c++20", "-O3", "-fomit-frame-pointer", "-fPIC", "-fsigned-char",
        "-ffunction-sections", "-fdata-sections",
        "-DPLATFORM_ANDROID", "-DGRAPHICS_API_OPENGL_ES3", "-D_FILE_OFFSET_BITS=64",
        "-Wall", "-Wextra",
        f"-I{ROOT / 'src'}", f"-I{ROOT / 'third_party'}", f"-I{RAY_INC}", f"-I{GLUE_DIR}",
    ] + extra_cflags

    def compile_one(rel):
        src = ROOT / rel
        obj = obj_dir / (rel.replace("/", "_") + ".o")
        if obj.exists() and obj.stat().st_mtime >= src.stat().st_mtime and obj.stat().st_mtime >= max_hdr_mtime:
            return rel, obj, 0, ""
        p = subprocess.run(cflags + [str(src), "-o", str(obj)],
                           capture_output=True, text=True, encoding="utf-8", errors="replace")
        return rel, obj, p.returncode, p.stderr

    max_hdr_mtime = max((h.stat().st_mtime for h in (ROOT / "src").rglob("*.hpp")), default=0.0)
    t0 = time.time()
    objs = []
    errors = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=min(12, os.cpu_count() or 4)) as ex:
        for rel, obj, rc, err in ex.map(compile_one, ALL_SRCS):
            if rc != 0:
                errors.append((rel, err))
            else:
                objs.append(str(obj))
    if errors:
        for rel, err in errors:
            print(f"[{abi}] COMPILE ERROR in {rel}:\n{err}")
        sys.exit(1)

    link_cmd = [
        cxx, "-shared", "-u", "ANativeActivity_onCreate",
        "-static-libstdc++", "-Wl,--gc-sections",
    ] + extra_ldflags + objs + [
        ray_lib,
        "-llog", "-landroid", "-lEGL", "-lGLESv3", "-lOpenSLES", "-lm", "-ldl",
        "-s", "-o", str(so_path),
    ]
    run_cmd(link_cmd, f"link {abi}/libcardwars.so")
    print(f"[{abi}] Built {so_path.name} ({so_path.stat().st_size:,} bytes) in {time.time() - t0:.1f}s")

    # Audit exported JNI / NativeActivity symbols & DT_NEEDED
    dynsyms = run_cmd([LLVM_NM, "-D", "--defined-only", str(so_path)], f"nm -D {abi}")
    for req_sym in ("ANativeActivity_onCreate", "Java_com_cardwars_game_CardWarsActivity_nativeOnTextInput"):
        if req_sym not in dynsyms:
            sys.exit(f"[{abi}] MISSING REQUIRED EXPORTED SYMBOL: {req_sym}")
    dyn = run_cmd([LLVM_READELF, "-d", str(so_path)], f"readelf -d {abi}")
    needed = [ln.strip() for ln in dyn.splitlines() if "(NEEDED)" in ln]
    print(f"[{abi}] Exported symbols OK; DT_NEEDED: {len(needed)}")
    for n in needed:
        print(f"    {n}")
        if "libc++_shared" in n:
            sys.exit(f"[{abi}] Unexpected dynamic libc++_shared dependency!")
    return so_path


def main():
    t_total = time.time()
    print("=== [1/5] Compiling native Android libraries (arm64-v8a + armeabi-v7a) ===")
    built_sos = {}
    for abi, cxx_name, cflags, ldflags in ABIS:
        built_sos[abi] = build_native_abi(abi, cxx_name, cflags, ldflags)

    print("=== [2/5] Compiling Android resources & manifest (aapt2) ===")
    res_zip = WORK / "res.zip"
    base_apk = WORK / "base.apk"
    gen_dir = WORK / "gen"
    gen_dir.mkdir(parents=True, exist_ok=True)
    run_cmd([AAPT2, "compile", "--dir", str(ANDROID_DIR / "res"), "-o", str(res_zip)], "aapt2 compile")
    run_cmd([
        AAPT2, "link",
        "-o", str(base_apk),
        "-I", str(ANDROID_JAR),
        "--manifest", str(ANDROID_DIR / "AndroidManifest.xml"),
        "--java", str(gen_dir),
        "--min-sdk-version", "24",
        "--target-sdk-version", "34",
        "--version-code", "17",
        "--version-name", "1.7",
        str(res_zip),
    ], "aapt2 link")

    print("=== [3/5] Compiling CardWarsActivity.java -> classes.dex (javac + d8) ===")
    cls_dir = WORK / "classes"
    if cls_dir.exists():
        shutil.rmtree(cls_dir)
    cls_dir.mkdir(parents=True, exist_ok=True)
    dex_dir = WORK / "dex"
    if dex_dir.exists():
        shutil.rmtree(dex_dir)
    dex_dir.mkdir(parents=True, exist_ok=True)
    run_cmd([
        "javac", "-source", "8", "-target", "8", "-Xlint:-options",
        "-bootclasspath", str(ANDROID_JAR),
        "-d", str(cls_dir),
        str(ANDROID_DIR / "java" / "com" / "cardwars" / "game" / "CardWarsActivity.java"),
    ], "javac CardWarsActivity.java")
    class_files = [str(p) for p in cls_dir.rglob("*.class")]
    run_cmd([D8, "--min-api", "24", "--lib", str(ANDROID_JAR), "--output", str(dex_dir)] + class_files, "d8")
    classes_dex = dex_dir / "classes.dex"
    assert classes_dex.exists(), "classes.dex missing!"

    print("=== [4/5] Assembling APK with uncompressed zero-copy assets/data.pak + zipalign ===")
    unaligned_apk = WORK / "unaligned.apk"
    aligned_apk = WORK / "aligned.apk"
    if unaligned_apk.exists():
        unaligned_apk.unlink()
    if aligned_apk.exists():
        aligned_apk.unlink()

    with zipfile.ZipFile(unaligned_apk, "w") as zout:
        with zipfile.ZipFile(base_apk, "r") as zin:
            for item in zin.infolist():
                data = zin.read(item.filename)
                # Android 11+ (API 30+) requires resources.arsc uncompressed and 4-byte aligned
                comp = zipfile.ZIP_STORED if item.filename == "resources.arsc" else zipfile.ZIP_DEFLATED
                zout.writestr(item.filename, data, compress_type=comp)
        zout.write(classes_dex, "classes.dex", compress_type=zipfile.ZIP_DEFLATED)
        for abi, so_path in built_sos.items():
            zout.write(so_path, f"lib/{abi}/libcardwars.so", compress_type=zipfile.ZIP_DEFLATED)
        # Bundle all 5 real vector TTF font pairs (Regular + Bold) so Android never falls back to raylib's bitmap font
        # and switching fonts in Configurações works instantaneously across all 5 faces with full PT-BR accents.
        win_fonts = pathlib.Path(os.environ.get("WINDIR", r"C:\Windows")) / "Fonts"
        bundled_fonts = [
            "verdana.ttf", "verdanab.ttf",
            "tahoma.ttf", "tahomabd.ttf",
            "segoeui.ttf", "segoeuib.ttf",
            "arial.ttf", "arialbd.ttf",
            "comic.ttf", "comicbd.ttf",
        ]
        for fname in bundled_fonts:
            fpath = win_fonts / fname
            if not fpath.is_file():
                sys.exit(f"Missing required TTF font for Android bundle: {fpath}")
            zout.write(fpath, f"assets/fonts/{fname}", compress_type=zipfile.ZIP_DEFLATED)
        # Store data.pak UNCOMPRESSED so PakReader streams directly from APK fd with zero extraction!
        zout.write(DATA_PAK, "assets/data.pak", compress_type=zipfile.ZIP_STORED)

    run_cmd([ZIPALIGN, "-p", "-f", "4", str(unaligned_apk), str(aligned_apk)], "zipalign")

    print("=== [5/5] Signing & verifying APK (v1 + v2 + v3) ===")
    keystore = ANDROID_DIR / "cardwars-release.keystore"
    ks_pass = os.environ.get("CARDWARS_KS_PASS", "troque-esta-senha")
    if not keystore.exists():
        run_cmd([
            "keytool", "-genkeypair", "-v",
            "-keystore", str(keystore),
            "-alias", "cardwars",
            "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000",
            "-storepass", ks_pass, "-keypass", ks_pass,
            "-dname", "CN=CardWars, OU=Game, O=CardWars, L=Brazil, S=BR, C=BR",
        ], "keytool generate keystore")

    run_cmd([
        APKSIGNER, "sign",
        "--ks", str(keystore),
        "--ks-pass", "pass:" + ks_pass,
        "--key-pass", "pass:" + ks_pass,
        "--ks-key-alias", "cardwars",
        "--v1-signing-enabled", "true",
        "--v2-signing-enabled", "true",
        "--v3-signing-enabled", "true",
        "--out", str(OUT_APK),
        str(aligned_apk),
    ], "apksigner sign")

    verify_out = run_cmd([APKSIGNER, "verify", "--verbose", str(OUT_APK)], "apksigner verify")
    print(verify_out.strip())
    print(f"SUCCESS: {OUT_APK} ({OUT_APK.stat().st_size / (1024 * 1024):.1f} MB) in {time.time() - t_total:.1f}s")


if __name__ == "__main__":
    main()
