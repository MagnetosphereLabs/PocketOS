# /// script
# requires-python = ">=3.12"
# dependencies = ["esptool==4.8.1", "pyserial==3.5", "ziglang==0.13.0"]
# ///
"""Build PocketOS and the resident updater on Linux x86-64 with GNU patch.
Run uv run build.py from os/. The five flash images go into firmware/.
"""
import concurrent.futures
import hashlib
import os
from pathlib import Path, PurePosixPath
import platform
import re
import shutil
import stat
import struct
import subprocess
import sys
import tarfile
import tempfile
import time
from urllib.request import Request, urlopen
import zipfile

ROOT = Path(__file__).resolve().parent
SDK = Path(os.environ.get("POCKET_SDK", ROOT / ".sdk")).resolve()

BASE = "https://github.com/espressif/"
CODE = "https://codeload.github.com/"

INPUTS = [
    (
        "mbedtls-3.6.8",
        "https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.8/mbedtls-3.6.8.tar.bz2",
        "bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b",
        "mbedtls-3.6.8",
    ),
    (
        "esp32-2.0.17",
        BASE + "arduino-esp32/releases/download/2.0.17/esp32-2.0.17.zip",
        "1f8658d4b18a8001ce782142ad08164af2991d70b83a147c3437a6ee30a9b225",
        "esp32-2.0.17",
    ),
    (
        "xtensa-esp32s3-elf",
        BASE
        + "crosstool-NG/releases/download/esp-2021r2-patch5/xtensa-esp32s3-elf-gcc8_4_0-esp-2021r2-patch5-linux-amd64.tar.gz",
        "8aa17a6adf01efa5b1628c8ac578063a44d26ae9581d39486b92223a41ef262f",
        "xtensa-esp32s3-elf",
    ),
]
for dest, repo, revision, digest in [
    (
        "M5Cardputer-master",
        "m5stack/M5Cardputer",
        "3723771759bd9f329b12aa5a889cba6d36917683",
        "7e2982d2c1cad73081a791b25f05ddbb10c7f387d1f2b6c709d322d4aa1ebad0",
    ),
    (
        "M5GFX-master",
        "m5stack/M5GFX",
        "504242a08f9f0518455596316cd83e92c66aeb10",
        "9f3083026ab4bf48a7c4bf3e80cec814997d1a28d9e0749e8028e1cf69c2266d",
    ),
    (
        "M5Unified-master",
        "m5stack/M5Unified",
        "fb20bf98cf73416bf15e004cd4b2237972900f7d",
        "13ac143a9bb7cbba4b1728f81ab83faa7c2f7813993a836ae446b1171dd26d52",
    ),
    (
        "hid/NimBLE-Arduino-1.4.3",
        "h2zero/NimBLE-Arduino",
        "e2b40749ef1e1aae9b1f5b2647d2bbadc5abb44f",
        "7e3293e5fde7ab94422bbc9e12a14a229cc08c72932843a3e373a50a2f16404e",
    ),
]:
    INPUTS.append(
        (dest, CODE + repo + "/zip/" + revision, digest, repo.split("/")[-1] + "-" + revision)
    )


def download(url, archive, digest):
    for attempt in range(3):
        try:
            h = hashlib.sha256()
            with urlopen(Request(url, headers={"User-Agent": "PocketOS-SDK/1"}), timeout=90) as r:
                if not r.geturl().startswith("https://"):
                    raise RuntimeError("Refusing insecure redirect")
                with archive.open("wb") as output:
                    while chunk := r.read(1024 * 1024):
                        h.update(chunk)
                        output.write(chunk)
            if h.hexdigest() != digest:
                raise RuntimeError(f"Archive digest mismatch for {url}. Stopped before extraction.")
            return
        except OSError:
            if attempt == 2:
                raise
            time.sleep(2**attempt)


def unpack(archive, staging, top):
    if zipfile.is_zipfile(archive):
        with zipfile.ZipFile(archive) as z:
            for item in z.infolist():
                parts = PurePosixPath(item.filename).parts
                mode = item.external_attr >> 16
                if (
                    not parts
                    or parts[0] != top
                    or ".." in parts
                    or "\\" in item.filename
                    or stat.S_ISLNK(mode)
                ):
                    raise ValueError(f"Unexpected member {item.filename!r}")
                path = staging.joinpath(*parts)
                if item.is_dir():
                    path.mkdir(parents=True, exist_ok=True)
                    continue
                path.parent.mkdir(parents=True, exist_ok=True)
                with path.open("xb") as out, z.open(item) as src:
                    shutil.copyfileobj(src, out)
                if mode & 0o111:
                    path.chmod(0o755)
    else:

        with tarfile.open(archive, "r:*") as t:
            for item in t:
                parts = PurePosixPath(item.name).parts
                if not parts or parts[0] != top or ".." in parts:
                    raise ValueError(f"Unexpected member {item.name!r}")
            t.extractall(staging, filter="data")
    if not (staging / top).is_dir():
        raise RuntimeError("Archive has the wrong layout")


def prepare_sdk():
    if platform.system() != "Linux" or platform.machine().lower() not in ("amd64", "x86_64"):
        raise SystemExit("This SDK is for Linux x86-64.")
    if sys.version_info < (3, 12) or not hasattr(tarfile, "data_filter"):
        raise SystemExit("Use Python 3.12 or later.")
    if SDK.is_symlink():
        raise SystemExit("Refusing a symlink for the SDK root.")
    SDK.mkdir(exist_ok=True)
    for dest, url, digest, top in INPUTS:
        target = SDK / dest
        if target.parent.is_symlink() or target.is_symlink():
            raise SystemExit(f"Refusing pre-existing symlink for {target}")
        target.parent.mkdir(exist_ok=True)
        stamp = target / ".pocket-sha256"
        if target.exists():
            if stamp.is_file() and stamp.read_text().strip() == digest:
                print("Already installed", dest)
                continue
            raise SystemExit(f"Unrecognized SDK component at {target}. Move it aside before retrying.")
        print("Downloading and verifying", dest, flush=True)
        with tempfile.TemporaryDirectory(dir=SDK) as folder:
            staging = Path(folder)
            archive = staging / "download"
            download(url, archive, digest)
            unpack(archive, staging, top)
            (staging / top / ".pocket-sha256").write_text(digest + "\n")
            (staging / top).rename(target)
    print("SDK ready in", SDK)


def write_changed(path, data):
    if not path.exists() or path.read_bytes() != data:
        temp = path.with_suffix(path.suffix + ".tmp")
        temp.write_bytes(data)
        temp.replace(path)


def compiler():
    if "POCKET_ZIG" in os.environ:
        prog = Path(os.environ["POCKET_ZIG"]).resolve()
    else:
        try:
            import ziglang
        except ModuleNotFoundError:
            raise SystemExit("Install ziglang==0.13.0.")
        prog = Path(ziglang.__file__).resolve().with_name("zig")
    if subprocess.check_output([prog, "version"]).strip() != b"0.13.0":
        raise SystemExit("Pocket ULP build requires ziglang==0.13.0")
    return prog


def read_image(elf):

    data = elf.read_bytes()
    ident, kind, arch, ver, entry, ph, sh, flags, ehsz, phsz, phn, shsz, shn, names = (
        struct.unpack_from("<16sHHIIIIIHHHHHH", data)
    )
    if (ident[:7], kind, arch, entry, flags, shsz) != (b"\x7fELF\x01\x01\x01", 2, 243, 0, 1, 40):
        raise ValueError("ULP ELF must be RV32IMC at zero with the soft-float ABI")
    sections = [struct.unpack_from("<10I", data, sh + i * shsz) for i in range(shn)]
    loaded = [s for s in sections if s[2] & 2 and s[5]]
    if len(loaded) != 1 or loaded[0][1:4] != (1, 6, 0):
        raise ValueError("unexpected extra ULP sections or entry offset")
    off, n = loaded[0][4:6]
    if not (20 < n <= 0x1700 and n % 4 == 0 and off + n <= len(data)):
        raise ValueError("ULP memory budget exceeded or truncated ELF")
    return data[off : off + n]


def build_ulp(root, out):
    out.mkdir(exist_ok=True)

    zig = compiler()

    def build(name, *sources):
        elf = out / (name + "ULP.elf")
        subprocess.run(
            [
                zig,
                "cc",
                "-target",
                "riscv32-freestanding-none",
                "-mcpu=generic_rv32+m+c",
                "-ffreestanding",
                "-fno-stack-protector",
                "-fno-sanitize=all",
                "-fno-builtin",
                "-fno-unwind-tables",
                "-nostdlib",
                "-Oz",
                "-Werror",
                "-Iinclude",
                "-Wl,--gc-sections",
                "-T",
                "ulp/rtc.ld",
                "ulp/vectors.S",
                *sources,
                "-o",
                elf,
            ],
            cwd=root,
            check=True,
        )
        image = read_image(elf)
        write_changed(elf.with_suffix(".bin"), image)
        print(name + " RV32IMC:", len(image), "bytes", flush=True)
        return ",".join("0x%08xu" % x for (x,) in struct.iter_unpack("<I", image))

    words = build("Pocket", "ulp/main.c", "ulp/raise.c")
    cell_words = build("Cell", "ulp/cell.c")
    matrix_words = build("Matrix", "-DPOCKET_MATRIX=1", "ulp/cell.c")
    write_changed(
        out / "ULPImage.h",
        (
            "#pragma once\n"
            "static constexpr uint32_t ulpImage[]={" + words + "};\n"
            "static constexpr uint32_t cellImage[]={" + cell_words + "};\n"
            "static constexpr uint32_t matrixImage[]={" + matrix_words + "};\n"
        ).encode(),
    )


def check_link(gcc, elf):
    symbols = {}
    for line in subprocess.check_output([gcc + "nm", str(elf)], text=True).splitlines():
        parts = line.split()
        if len(parts) == 3:
            symbols[parts[2]] = int(parts[0], 16)
    if (
        symbols.get("_rtc_data_start") != 0x50001C00
        or symbols.get("_rtc_noinit_end", 2**32) > 0x50002000
        or not 0x40370000 <= symbols.get("__wrap_rtc_sleep_start", 0) < 0x403E0000
    ):
        raise ValueError("missing standby wake handler or unsafe RTC memory layout")


def driver_sources(out):
    copies = {}
    for sdk_rel, source_patch in (
        ("esp32-2.0.17", "arduino-esp32-2.0.17.patch"),
        ("hid/NimBLE-Arduino-1.4.3", "NimBLE-Arduino-1.4.3.patch"),
    ):
        change = ROOT / "third_party" / source_patch
        target = out / "drivers" / sdk_rel
        for path in re.findall(r"^--- a/([^\n\t]+)", change.read_text(), re.M):
            if Path(path).is_absolute() or ".." in Path(path).parts:
                raise ValueError(path)
            src = SDK / sdk_rel / path
            dest = target / path
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src, dest)
            copies[src] = dest
        subprocess.run(["patch", "--batch", "--fuzz=0", "-p1", "-i", change], cwd=target, check=True)

    def publish(src, dest):
        write_changed(dest, src.read_bytes())
        return dest

    publish(copies.pop(SDK / "esp32-2.0.17/tools/sdk/esp32s3/ld/memory.ld"), out / "rtc-memory.ld")
    return {
        src: publish(
            modified, out / ("pocket_sd.cpp" if src.name == "sd_diskio.cpp" else "radio_" + src.name)
        )
        for src, modified in copies.items()
    }


def build_transport(root, d, out, gcc, flags, common):
    lib = d / "mbedtls-3.6.8"
    bridge = root / "transport"
    opts = [
        "-I" + str(p)
        for p in (
            bridge,
            lib / "include",
            lib / "library",
            lib / "3rdparty/everest/include",
            lib / "3rdparty/p256-m",
        )
    ] + ['-DMBEDTLS_CONFIG_FILE="config50.h"']
    tmp = out / "tls"
    tmp.mkdir(exist_ok=True)
    sources = sorted((lib / "library").glob("*.c")) + [bridge / "client.c"]
    objs = [tmp / (p.stem + ".o") for p in sources]
    ar = out / "transport.a"
    stamp = max(
        f.stat().st_mtime
        for f in [
            Path(__file__),
            *bridge.glob("*"),
            root / "include/NetTls50.h",
            root / "include/PocketHost.h",
        ]
    )
    if ar.exists() and ar.stat().st_mtime > stamp:
        return ar

    def build(z):
        p, o = z
        if (
            o.exists()
            and o.stat().st_mtime
            > max(
                p.stat().st_mtime,
                (bridge / "config50.h").stat().st_mtime,
                Path(__file__).stat().st_mtime,
            )
            and p != sources[-1]
            and p.name != "ssl_tls.c"
        ):
            return
        extra = ["-include", str(bridge / "records.h")] if p.name == "ssl_tls.c" else []
        subprocess.run(
            [
                gcc + "gcc",
                *extra,
                *opts[:-1],
                *flags("c.flags"),
                *common,
                "-UMBEDTLS_CONFIG_FILE",
                opts[-1],
                "-c",
                str(p),
                "-o",
                str(o),
            ],
            check=True,
        )

    with concurrent.futures.ThreadPoolExecutor(int(os.environ.get("JOBS", 5))) as ex:
        list(ex.map(build, zip(sources, objs)))
        names = set()
        for line in subprocess.check_output(
            [gcc + "nm", "-g", "--defined-only", *objs], text=True
        ).splitlines():
            entry = line.split()
            if len(entry) == 3 and not entry[-1].startswith("ntls50"):
                names.add(entry[-1])
        rename = tmp / "rename"
        rename.write_text("".join(f"{n} po50_{n}\n" for n in sorted(names)))

        def adjust(o):
            dest = o.with_suffix(".private")
            subprocess.run(
                [gcc + "objcopy", "--redefine-syms=" + str(rename), str(o), str(dest)], check=True
            )
            return dest

        work = ar.with_suffix(".tmp")
        work.unlink(missing_ok=True)
        subprocess.run([gcc + "ar", "rcs", str(work), *ex.map(adjust, objs)], check=True)
        work.replace(ar)
    return ar


ENTRY = "vault510_derive"


def symbols(gcc, objects, option):
    listing = subprocess.check_output([gcc + "nm", "-g", option, *objects], text=True)
    return {line.split()[-1] for line in listing.splitlines() if len(line.split()) > 1}


def build_vault(root, sdk, out, gcc, cflags):
    lib = sdk / "mbedtls-3.6.8"
    bridge = root / "vaultKdf"
    tmp = out / "kdf"
    tmp.mkdir(parents=True, exist_ok=True)
    sources = [lib / "library" / (unit + ".c") for unit in ("md", "pkcs5", "sha256", "platform_util")]
    sources.append(bridge / "adapter.c")
    opts = ["-I" + str(p) for p in (bridge, lib / "include", lib / "library", root / "include")]
    opts += [
        *cflags,
        "-UMBEDTLS_CONFIG_FILE",
        '-DMBEDTLS_CONFIG_FILE="config.h"',
        "-O2",
        "-fstack-usage",
        "-c",
    ]
    objects = []
    for source in sources:
        obj = tmp / (source.stem + ".o")
        subprocess.run([gcc + "gcc", *opts, source, "-o", obj], check=True)
        objects.append(obj)

    definitions = symbols(gcc, objects, "--defined-only")
    if ENTRY not in definitions:
        raise RuntimeError("Missing vault adapter")
    names = tmp / "rename"
    names.write_text("".join(f"{s} v510_{s}\n" for s in sorted(definitions - {ENTRY})))
    private = []
    for obj in objects:
        dest = obj.with_suffix(".private")
        subprocess.run([gcc + "objcopy", "--redefine-syms=" + str(names), obj, dest], check=True)
        private.append(dest)
    missing = symbols(gcc, private, "--undefined-only") - symbols(gcc, private, "--defined-only")
    if any(s.startswith(("mbedtls_", "po50_", "psa_", "v510_")) for s in missing):
        raise RuntimeError("Unexpected external vault crypto dependency")
    archive = out / "vault510.a"
    work = archive.with_suffix(".tmp")
    work.unlink(missing_ok=True)
    subprocess.run([gcc + "ar", "rcs", work, *private], check=True)
    work.replace(archive)
    return archive


def build():
    root = ROOT
    prepare_sdk()
    os.chdir(root)

    os.environ["SOURCE_DATE_EPOCH"] = "1797811200"
    os.environ["TZ"] = "UTC"
    d = SDK
    out = root / ".build"
    out.mkdir(exist_ok=True)
    art = root / "firmware"
    art.mkdir(exist_ok=True)
    a = d / "esp32-2.0.17"
    sdk = a / "tools/sdk/esp32s3"
    gcc = str(d / "xtensa-esp32s3-elf/bin/xtensa-esp32s3-elf-")
    opts = dict(
        l.split("=", 1)
        for l in (a / "platform.txt").read_text().splitlines()
        if "=" in l and not l.startswith("#")
    )

    def flags(key):
        v = opts["compiler." + key + ".esp32s3"].replace("{compiler.sdk.path}", str(sdk))

        return [s.strip('"') if s.startswith('"') else s for s in re.findall('"(?:[^"]+)"|[^ ]+', v)]

    dirs = [a / "cores/esp32"] + [
        a / "libraries" / n / "src" for n in "WiFi USB FS SD SPI Wire Preferences Update ESP32".split()
    ]
    dirs += [
        d / "M5GFX-master/src",
        d / "M5Unified-master/src",
        d / "M5Cardputer-master/src",
        d / "hid/NimBLE-Arduino-1.4.3/src",
    ]
    inc = [a / "variants/esp32s3", sdk / "dio_qspi/include", *dirs, root / "include"]

    common = (
        flags("cpreprocessor.flags")
        + ["-I" + str(x) for x in inc]
        + [
            "-D" + x
            for x in [
                "ESP32",
                "ARDUINO_ARCH_ESP32",
                "ARDUINO=10819",
                "ARDUINO_ESP32S3_DEV",
                'ARDUINO_BOARD="ESP32S3_DEV"',
                'ARDUINO_VARIANT="esp32s3"',
                "F_CPU=240000000L",
                "CORE_DEBUG_LEVEL=0",
                "ARDUINO_USB_MODE=0",
                "ARDUINO_USB_CDC_ON_BOOT=1",
                "ARDUINO_USB_DFU_ON_BOOT=0",
                "ARDUINO_USB_MSC_ON_BOOT=0",
                "ARDUINO_LOOP_STACK_SIZE=12288",
                "CONFIG_BT_NIMBLE_MAX_CONNECTIONS=1",
                "CONFIG_BT_NIMBLE_MAX_CCCDS=12",
                "CONFIG_BT_NIMBLE_ROLE_CENTRAL_DISABLED",
            ]
        ]
        + [
            "-Os",
            "-g0",
            "-ffile-prefix-map=" + str(root) + "=pocket",
            "-ffile-prefix-map=" + str(d) + "=sdk",
        ]
    )

    def run(cmd):
        subprocess.run([str(x) for x in cmd], check=True)

    fatfs = root / "third_party/fatfs85"

    def compile_file(src):
        lang = {".S": "S", ".c": "c", ".cpp": "cpp"}[src.suffix]
        obj = out / (src.name + "_" + hashlib.sha1(str(src).encode()).hexdigest()[:10] + ".o")
        radio_inc = ["-I" + str(src.parent)] if src in drivers else []
        src = drivers.get(src, src)
        pocket_fs = src.is_relative_to(root / "src") or src.is_relative_to(fatfs)
        config = (
            [gcc + ("g++" if lang == "cpp" else "gcc")]
            + (["-I" + str(fatfs)] if pocket_fs else [])
            + flags(lang + ".flags")
            + common
            + radio_inc
        )

        if src.name == "M5GFX.cpp":
            config += ["-DM5GFX_BOARD=14"]
        if lang == "cpp":
            config += ["-std=gnu++17"]

        if src == root / "src/MusicAudio.cpp":
            config += ["-O2"]
        if src == root / "src/Pocket.cpp":
            config += ["-mtext-section-literals"]
        if src == root / "src/Vault50.cpp":
            config += ["-DPOCKET_VAULT_KDF=1"]
        if src.name == "ULP.cpp":
            config += ["-I" + str(out)]
        if obj.exists() and obj.stat().st_mtime > max(src.stat().st_mtime, os.stat(__file__).st_mtime):
            if src.is_relative_to(root / "updater"):

                deps = [
                    f
                    for folder in ("updater", "include")
                    for f in (root / folder).rglob("*")
                    if f.suffix in (".h", ".hpp", ".inc")
                ]
            elif src.is_relative_to(root / "src"):
                deps = [
                    out / "ULPImage.h",
                    *(root / "include").glob("*.h"),
                    *(root / "include").glob("*.inc"),
                    *(root / "src").glob("*.inc"),
                ]
                if src.name == "MusicAudio.cpp":
                    deps.extend((root / "third_party" / "music").glob("*.h"))
            elif src.name == "pocket_sd.cpp":
                deps = [
                    root / "include" / name for name in ("SDRecovery.inc", "CardFormat.h", "Storage.h")
                ]
            elif src.name.startswith("radio_"):
                deps = [root / "include/RemotePair.inc", root / "include/BondStore.h"]
            else:
                deps = []
            if pocket_fs:
                deps.append(fatfs / "ff.h")
            if all(f.stat().st_mtime < obj.stat().st_mtime for f in deps):
                return obj
        temp = obj.with_suffix(".tmp")
        r = subprocess.run(
            config + [str(src), "-o", str(temp)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT
        )
        if r.stdout and (r.returncode or src.is_relative_to(root / "src")):
            print(r.stdout.decode(errors="replace"), flush=True)
        if r.returncode:
            return None
        temp.rename(obj)
        return obj

    def compile_set(ds):
        fs = [f for folder in ds for f in sorted(folder.rglob("*")) if f.suffix in (".c", ".cpp", ".S")]
        print("Checking", len(fs), "units", flush=True)
        with concurrent.futures.ThreadPoolExecutor(int(os.environ.get("JOBS", 6))) as ex:
            objs = list(ex.map(compile_file, fs))
        if None in objs:
            sys.exit("Compilation failed")
        return objs

    drivers = driver_sources(out)
    libs = compile_set(dirs)
    ar = out / "pocket-sdk.a"
    ar.unlink(missing_ok=True)
    run([gcc + "ar", "rcs", ar, *libs])
    build_ulp(root, out)
    tls = build_transport(root, d, out, gcc, flags, common)
    vault = build_vault(root, d, out, gcc, flags("c.flags") + common)
    objs = compile_set([root / "src", fatfs, root / "third_party" / "sx126x"]) + [tls, vault]

    def link(name, objs):
        elf = out / (name + ".elf")
        options = flags("c.elf.flags")
        if name == "Loader":

            options += ["-Wl,--wrap=app_main"]
        if name == "Pocket":
            options[options.index("memory.ld")] = str(out / "rtc-memory.ld")
            options += [
                "-Wl,-u,pocket_fat_layout",
                "-Wl,--wrap=rtc_sleep_start",
                "-Wl,--wrap=i2s_write",
                "-Wl,--wrap=dcd_edpt_stall",
                "-Wl,--wrap=tud_descriptor_device_cb",
                "-Wl,--wrap=tud_descriptor_configuration_cb",
                "-Wl,--wrap=tud_descriptor_string_cb",
            ]
        run(
            [
                gcc + "g++",
                "-Wl,--Map=" + str(out / (name + ".map")),
                *["-L" + str(sdk / k) for k in ("lib", "ld", "dio_qspi")],
                *options,
                "-Wl,--start-group",
                *objs,
                ar,
                *flags("c.elf.libs"),
                "-Wl,--end-group",
                "-Wl,-EL",
                "-o",
                elf,
            ]
        )
        run([gcc + "size", elf])
        return elf

    elf = link("Pocket", objs)
    check_link(gcc, elf)

    def image(src, name, *extra):
        run(
            [
                sys.executable,
                "-m",
                "esptool",
                "--chip",
                "esp32s3",
                "elf2image",
                "--flash_mode",
                "dio",
                "--flash_freq",
                "80m",
                "--flash_size",
                "8MB",
                *extra,
                "-o",
                art / name,
                src,
            ]
        )

    image(sdk / "bin/bootloader_dio_80m.elf", "bootloader.bin")
    image(elf, "firmware.bin", "--elf-sha256-offset", "0xb0")
    run([sys.executable, a / "tools/gen_esp32part.py", "-q", "partitions.csv", art / "partitions.bin"])
    shutil.copy(a / "tools/partitions/boot_app0.bin", art / "boot_app0.bin")
    app_data = (art / "firmware.bin").read_bytes()
    if (
        len(app_data) > 0x6ED000
        or b"PocketOS.Cardputer-ADV/FILES4\0" not in app_data
        or any(b"PocketOS.Cardputer-ADV/" + s in app_data for s in (b"FILES1", b"FILES2", b"FILES3"))
    ):
        raise SystemExit("Invalid layout marker or oversized Pocket application")
    loader = link("Loader", compile_set([root / "updater"]))
    image(loader, "updater.bin", "--elf-sha256-offset", "0xb0")
    loader_data = (art / "updater.bin").read_bytes()
    if (
        len(loader_data) > 0x50000
        or b"PocketOS.Cardputer-ADV/UPDATER4\0" not in loader_data
        or b"POCKET-UPDATE/5 READY FULL SD2\n" not in loader_data
    ):
        raise SystemExit("Invalid or oversized Pocket updater")
    print("Updater image:", len(loader_data), "bytes of", 0x50000, flush=True)


if __name__ == "__main__":
    build()
