#!/usr/bin/env python3
"""[TEMP] Packaging fixtures: synthetic binaries only; no engine execution or game content."""

import contextlib
import hashlib
import importlib.util
import io
import json
import os
import re
import shutil
from pathlib import Path
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest import mock
import zipfile


SOURCE = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("package_release", SOURCE / "Code/Build/package_release.py")
PACKAGER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PACKAGER)

# Visual Studio 2022 14.44's Microsoft.VC143.CRT contents: the app-local runtime is the
# vcruntime140*/msvcp140* family; concrt140 and vccorlib140 stay out.
VC_RUNTIME = {
    "x64": {"vcruntime140.dll", "vcruntime140_1.dll", "vcruntime140_threads.dll", "msvcp140.dll",
            "msvcp140_1.dll", "msvcp140_2.dll", "msvcp140_atomic_wait.dll", "msvcp140_codecvt_ids.dll"},
    "x86": {"vcruntime140.dll", "vcruntime140_threads.dll", "msvcp140.dll", "msvcp140_1.dll",
            "msvcp140_2.dll", "msvcp140_atomic_wait.dll", "msvcp140_codecvt_ids.dll"},
}
MACHINES = {"x86": 0x014C, "x64": 0x8664}

# What the engine reads beside its executable. Without it the game starts, with the picture and the menus of the original one: nobody
# would notice a package that lacks it.
MENU_PAGES = SOURCE / "Code/BF2/Menu/Modern/pages"
ENGINE_FILES = {
    "server": {"openbf2_animations.zip", "openbf2_climates.txt"},
    "editor": {"openbf2_shaders.zip", "openbf2_climates.txt"},
    "client": {"openbf2_shaders.zip", "openbf2_animations.zip", "openbf2_climates.txt"} | {
        "ModernMenu/" + page.relative_to(MENU_PAGES).as_posix() for page in MENU_PAGES.rglob("*") if page.is_file()},
}


def fake_pe(path, arch, label=b""):
    """A synthetic file with just the MZ/PE headers the packager reads (the COFF machine)."""
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(b"MZ" + bytes(58) + (0x40).to_bytes(4, "little") + b"PE\0\0"
                     + MACHINES[arch].to_bytes(2, "little") + b" synthetic " + label + path.name.encode("ascii"))


def fake_vc_redist(root):
    """A synthetic VC\\Redist\\MSVC\\<version> folder: the newest CRT folder must win."""
    redist = root / "vc-redist" / "14.44.35112"
    for arch, names in VC_RUNTIME.items():
        for name in names | {"concrt140.dll", "vccorlib140.dll"}:
            fake_pe(redist / arch / "Microsoft.VC143.CRT" / name, arch)
        for name in ("vcruntime140.dll", "msvcp140.dll"):
            fake_pe(redist / arch / "Microsoft.VC142.CRT" / name, arch, b"older ")
        fake_pe(redist / arch / "Microsoft.VC143.OpenMP" / "vcomp140.dll", arch)
    return redist


def fake_openal_stage(build_dir, platform, extra="", library_dir=None):
    """A synthetic OpenAL Soft stage as Code/Build/build_openal_soft.py writes it: the current
    patch set recorded and copied, and the DLL the client folder holds (populate it first)."""
    system, arch = platform.split("-", 1)
    if system != "windows" and arch == "x64":
        arch = "x86_64"
    openal = build_dir / "openal-soft"
    openal.mkdir(parents=True, exist_ok=True)
    (openal / "COPYING").write_text("Synthetic LGPL text\n")
    tarball = openal / "openal-soft-0.0.0.tar.bz2"
    tarball.write_bytes(b"synthetic source tarball")
    changes = PACKAGER.openal_expected_changes(arch)
    spec = importlib.util.spec_from_file_location("openal_builder", PACKAGER.OPENAL_BUILD_SCRIPT)
    builder = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(builder)
    compiler = {"windows": "MSVC 19.44", "macos": "AppleClang 17.0.0", "linux": "GNU 13.3.0"}[system]
    info = builder.build_info(arch, system, compiler=compiler).replace("OpenAL Soft 1.25.2", "OpenAL Soft 0.0.0")
    info = re.sub(r"^Source SHA-256: .*$", "Source SHA-256: " + hashlib.sha256(tarball.read_bytes()).hexdigest(), info, flags=re.M)
    (openal / "BUILD.txt").write_text(info + extra)
    for name, _ in PACKAGER.openal_patches(changes):
        (openal / name).write_bytes((PACKAGER.OPENAL_BUILD_SCRIPT.parent / "openal-soft-patches" / name).read_bytes())
    library = "libopenal.1.dylib" if platform.startswith("macos-") else (
        "libopenal.so.1" if platform.startswith("linux-") else "BF2OpenAL.dll")
    directory = "bin_macos" if platform.startswith("macos-") else (
        "bin_linux" if platform.startswith("linux-") else "bin_client")
    (openal / library).write_bytes(((library_dir or (build_dir / directory)) / library).read_bytes())
    return openal


class PackageReleaseTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        root = Path(self.temp.name)
        self.args = SimpleNamespace(
            source_dir=SOURCE, build_dir=root / "build", output_dir=root / "packages",
            native_sources=root / "native", platform="windows-x64", omit=[],
            revision="a" * 40, repository="kr4uzi/OpenBF2", vc_redist_dir=fake_vc_redist(root),
        )

    def populate(self):
        for directory, names in PACKAGER.PACKAGES[self.args.platform].values():
            for name in names:
                path = self.args.build_dir / directory / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"synthetic fixture: " + name.encode("ascii"))
        if self.args.platform.startswith(("windows-", "macos-")):
            # A synthetic OpenAL Soft stage (Code/Build/build_openal_soft.py writes the real one).
            fake_openal_stage(self.args.build_dir, self.args.platform, "CMake options: -DALSOFT_EAX=ON\n")
        # Synthetic dependency notices let macOS archive fixtures stay offline.
        for name in ("vkd3d/COPYING", "vkd3d/LICENSE", "mojoshader/LICENSE.txt"):
            path = self.args.native_sources / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("Synthetic packaging-fixture notice\n")

    def package(self):
        with contextlib.redirect_stdout(io.StringIO()):
            PACKAGER.package(self.args)

    def test_x64_client_contents_and_contract(self):
        self.populate()
        # Unlisted build artifacts and retail companions must never enter the ZIP.
        for name in ("BF2.pdb", "BF2.map", "NovintHFX.dll", "binkw32.dll"):
            (self.args.build_dir / "bin_client" / name).write_bytes(b"exclude")
        self.package()
        name = "openbf2-windows-x64-client"
        path = self.args.output_dir / (name + ".zip")
        with zipfile.ZipFile(path) as archive:
            entries = {entry.removeprefix(name + "/") for entry in archive.namelist()}
            runtime = {"BF2.exe", "dice_py.dll", "RendDX9.dll", "SwiffPlayer.dll",
                       "BF2Audio.dll", "TextureAtlasBuilder.dll", "aidll.dll", "BF2OpenAL.dll"} | VC_RUNTIME["x64"]
            self.assertEqual({entry for entry in entries if entry.endswith((".exe", ".dll"))}, runtime)
            self.assertEqual({entry for entry in entries if entry.startswith(("openbf2_", "ModernMenu/"))}, ENGINE_FILES["client"])
            for entry in ("ModernMenu/home.rml", "ModernMenu/texts/french.txt", "ModernMenu/fonts/OFL.txt"):
                self.assertIn(entry, entries)
            for license_name in ("RmlUi-LICENSE.txt", "FreeType-LICENSE.txt", "FreeType-FTL.txt",
                                 "Ogg-COPYING.txt", "Vorbis-COPYING.txt", "gameswf.txt",
                                 "gameswf-base.txt", "FFmpeg-COPYING.LGPLv2.1.txt", "OpenAL-Soft-COPYING.txt",
                                 "Microsoft-VC-Runtime.txt"):
                self.assertIn("licenses/" + license_name, entries)
            crt = self.args.vc_redist_dir / "x64/Microsoft.VC143.CRT"
            for entry in VC_RUNTIME["x64"]:
                self.assertEqual(archive.read(name + "/" + entry), (crt / entry).read_bytes())
            notice = archive.read(name + "/OpenAL-Soft-NOTICE.txt").decode()
            for text in ("OpenAL Soft 0.0.0", "-DALSOFT_EAX=ON", "modified\nby OpenBF2", "Replacing it",
                         "System OpenAL"):
                self.assertIn(text, notice)
            metadata = json.loads(archive.read(name + "/build-info.json"))
            self.assertEqual(set(metadata["runtime_files"]), runtime | ENGINE_FILES["client"])
            for entry, digest in metadata["runtime_files"].items():
                self.assertEqual(hashlib.sha256(archive.read(name + "/" + entry)).hexdigest(), digest)
            self.assertEqual(metadata["link_contract"], "strict")
            self.assertNotIn(b"diagnostic /FORCE package", archive.read(name + "/README.txt"))
            self.assertNotIn(b"No Windows x64 AI library", archive.read(name + "/README.txt"))
        source = self.args.output_dir / "openal-soft-0.0.0.tar.bz2"
        self.assertEqual(source.read_bytes(), b"synthetic source tarball")
        self.assertEqual(source.with_name(source.name + ".sha256").read_bytes(),
                         (hashlib.sha256(source.read_bytes()).hexdigest() + "  " + source.name + "\n").encode("ascii"))
        checksum = path.with_suffix(".zip.sha256").read_bytes()
        self.assertEqual(checksum, (hashlib.sha256(path.read_bytes()).hexdigest()
                                   + "  " + path.name + "\n").encode("ascii"))

    def test_windows_client_requires_the_pinned_openal_source(self):
        for arch in ("x86", "x64"):
            with self.subTest(arch=arch):
                self.args.platform = "windows-" + arch
                self.populate()
                openal = self.args.build_dir / "openal-soft"
                (openal / "openal-soft-0.0.0.tar.bz2").write_bytes(b"tampered")
                with self.assertRaisesRegex(ValueError, "does not match the SHA-256"):
                    self.package()
                (openal / "BUILD.txt").unlink()
                with self.assertRaisesRegex(ValueError, "OpenAL Soft"):
                    self.package()
                self.assertFalse(self.args.output_dir.exists())

    def test_x64_client_ships_the_openal_source_patches(self):
        self.populate()
        self.package()
        name = "openbf2-windows-x64-client"
        patches = PACKAGER.openal_patches(PACKAGER.openal_expected_changes("x64"))
        self.assertTrue(patches)
        with zipfile.ZipFile(self.args.output_dir / (name + ".zip")) as archive:
            for patch, digest in patches:
                data = archive.read(name + "/" + PACKAGER.OPENAL_PATCH_DIR + patch)
                self.assertEqual(hashlib.sha256(data).hexdigest(), digest)
            notice = archive.read(name + "/OpenAL-Soft-NOTICE.txt").decode()
        for text in ("modified\nby OpenBF2", "licenses\\OpenAL-Soft-patches",
                     PACKAGER.openal_expected_changes("x64"), "patches applied in order"):
            self.assertIn(text, notice)
        self.assertNotIn("unmodified", notice)

    def test_windows_client_requires_the_recorded_openal_patch(self):
        for arch in ("x86", "x64"):
            with self.subTest(arch=arch):
                self.args.platform = "windows-" + arch
                self.populate()
                openal = self.args.build_dir / "openal-soft"
                patch = openal / PACKAGER.openal_patches(PACKAGER.openal_expected_changes(arch))[0][0]
                patch.write_text("tampered\n")
                with self.assertRaisesRegex(ValueError, patch.name + " does not match the SHA-256"):
                    self.package()
                patch.unlink()
                with self.assertRaisesRegex(ValueError, patch.name + " does not match the SHA-256"):
                    self.package()
                self.assertFalse(self.args.output_dir.exists())

    def test_windows_client_refuses_a_stage_without_the_current_patches(self):
        # A stage built before the patches (or with other ones) would ship the old library.
        for arch in ("x86", "x64"):
            with self.subTest(arch=arch):
                self.args.platform = "windows-" + arch
                self.populate()
                build_info = self.args.build_dir / "openal-soft" / "BUILD.txt"
                original = build_info.read_text()
                for changes in ("Source changes: none\n", "",
                                "Source changes: other.patch (SHA-256 " + "0" * 64 + ")\n"):
                    build_info.write_text(re.sub(r"^Source changes: .*\n", changes, original, flags=re.M))
                    with self.assertRaisesRegex(ValueError, r"current patch set .*build_openal_soft\.py .*--client-dir"):
                        self.package()
                self.assertFalse(self.args.output_dir.exists())

    def test_windows_client_refuses_a_client_dll_other_than_the_staged_one(self):
        # A stage rebuilt without --client-dir leaves an older BF2OpenAL.dll in the client folder.
        for arch in ("x86", "x64"):
            with self.subTest(arch=arch):
                self.args.platform = "windows-" + arch
                self.populate()
                (self.args.build_dir / "bin_client" / "BF2OpenAL.dll").write_bytes(b"older synthetic BF2OpenAL.dll")
                with self.assertRaisesRegex(ValueError, r"is not the staged .*build_openal_soft\.py .*--client-dir"):
                    self.package()
                (self.args.build_dir / "openal-soft" / "BF2OpenAL.dll").unlink()
                with self.assertRaisesRegex(ValueError, "is not the staged"):
                    self.package()
                self.assertFalse(self.args.output_dir.exists())

    def test_x64_server_contents_and_contract(self):
        self.populate()
        self.package()
        name = "openbf2-windows-x64-server"
        with zipfile.ZipFile(self.args.output_dir / (name + ".zip")) as archive:
            runtime = {"bf2_w64ded.exe", "dice_py.dll", "aidll.dll"} | VC_RUNTIME["x64"]
            entries = {entry.removeprefix(name + "/") for entry in archive.namelist()}
            self.assertEqual({entry for entry in entries if entry.endswith((".exe", ".dll"))}, runtime)
            metadata = json.loads(archive.read(name + "/build-info.json"))
            self.assertEqual(set(metadata["runtime_files"]), runtime | ENGINE_FILES["server"])
            self.assertEqual(metadata["link_contract"], "strict")
            for entry, digest in metadata["runtime_files"].items():
                self.assertEqual(hashlib.sha256(archive.read(name + "/" + entry)).hexdigest(), digest)

    def test_every_windows_package_carries_its_architectures_vc_runtime(self):
        for platform, arch in (("windows-x86", "x86"), ("windows-x64", "x64")):
            self.args.platform = platform
            self.args.output_dir = self.args.output_dir.parent / platform
            self.populate()
            self.package()
            for role, (_, names) in PACKAGER.PACKAGES[platform].items():
                with self.subTest(platform=platform, role=role):
                    name = "openbf2-{}-{}".format(platform, role)
                    with zipfile.ZipFile(self.args.output_dir / (name + ".zip")) as archive:
                        entries = {entry.removeprefix(name + "/") for entry in archive.namelist()}
                        metadata = json.loads(archive.read(name + "/build-info.json"))
                        readme = archive.read(name + "/README.txt").decode()
                        notice = archive.read(name + "/licenses/Microsoft-VC-Runtime.txt").decode()
                        crt = {entry: archive.read(name + "/" + entry) for entry in VC_RUNTIME[arch]}
                    # Beside the executable (top level), hashed as runtime files, newest CRT folder.
                    self.assertEqual({entry for entry in entries if entry.endswith(".dll")
                                      and entry.startswith(("vcruntime", "msvcp", "concrt", "vccorlib"))},
                                     VC_RUNTIME[arch])
                    self.assertEqual(set(metadata["runtime_files"]), set(names) | VC_RUNTIME[arch])
                    self.assertEqual(metadata["vc_runtime"], "14.44.35112/{}/Microsoft.VC143.CRT".format(arch))
                    for data in crt.values():
                        self.assertEqual(int.from_bytes(data[0x44:0x46], "little"), MACHINES[arch])
                        self.assertNotIn(b"older", data)
                    for text in ("Microsoft Visual C++ runtime ({}) is included".format(arch),
                                 "beside " + names[0], "no Visual C++ redistributable needs to be\ninstalled",
                                 "licenses\\Microsoft-VC-Runtime.txt", "(api-ms-win-crt-*.dll) is part of Windows 10/11"):
                        self.assertIn(text, readme)
                    self.assertNotIn("requires the matching", readme)
                    for text in ('"Distributable Code"', "Studio 2022 license terms", "https://aka.ms/vs/17/redist.txt",
                                 "Redist.txt", "unmodified", "OpenBF2's LICENSE does not apply",
                                 "api-ms-win-crt-*.dll", "part of Windows 10 and 11"):
                        self.assertIn(text, notice)

    def test_vc_redist_dir_drops_a_stray_quote(self):
        # cmd.exe: --vc-redist-dir "C:\VS\Redist\MSVC\14.44.35112\" reaches argv with a trailing quote.
        self.assertEqual(PACKAGER.redist_path('C:\\VS\\14.44.35112" '), Path('C:\\VS\\14.44.35112'))
        self.assertEqual(PACKAGER.redist_path("/opt/redist/14.44.35112"), Path("/opt/redist/14.44.35112"))

    def test_windows_vc_runtime_input_is_required_and_checked(self):
        self.populate()
        redist = self.args.vc_redist_dir
        self.args.vc_redist_dir = None
        with self.assertRaisesRegex(ValueError, "--vc-redist-dir.*VCToolsRedistDir"):
            self.package()
        self.args.vc_redist_dir = redist.parent
        with self.assertRaisesRegex(ValueError, r"No x64\\Microsoft\.VC\*\.CRT folder"):
            self.package()
        self.args.vc_redist_dir = redist
        crt = redist / "x64/Microsoft.VC143.CRT"
        (crt / "msvcp140.dll").unlink()
        with self.assertRaisesRegex(ValueError, "lacks msvcp140.dll"):
            self.package()
        # An x86 DLL in the x64 folder (or any non-PE file) is refused.
        fake_pe(crt / "msvcp140.dll", "x86")
        with self.assertRaisesRegex(ValueError, "msvcp140.dll is not an x64 PE image"):
            self.package()
        (crt / "msvcp140.dll").write_bytes(b"not a PE image")
        with self.assertRaisesRegex(ValueError, "is not an x64 PE image"):
            self.package()
        self.assertFalse(self.args.output_dir.exists())

    def test_omit_unbuilt_windows_client_and_editor(self):
        for platform in ("windows-x86", "windows-x64"):
            with self.subTest(platform=platform):
                self.args.platform = platform
                self.args.output_dir = self.args.output_dir.parent / platform
                self.populate()
                for directory in ("bin_client", "bin_editor"):
                    shutil.rmtree(self.args.build_dir / directory, ignore_errors=True)
                self.args.omit = ["client", "editor"] if platform == "windows-x86" else ["client"]
                self.package()
                server = "server"
                self.assertEqual({p.name for p in self.args.output_dir.glob("*.zip")},
                                 {"openbf2-{}-{}.zip".format(platform, server)})

    def test_each_windows_input_is_required_before_any_zip_is_written(self):
        for platform in ("windows-x86", "windows-x64"):
            self.args.platform = platform
            self.populate()
            for role, (directory, runtime) in PACKAGER.PACKAGES[platform].items():
                for entry in runtime:
                    path = self.args.build_dir / directory / entry
                    content = path.read_bytes()
                    for condition in ("missing", "empty"):
                        with self.subTest(platform=platform, role=role, entry=entry, condition=condition):
                            if condition == "missing":
                                path.unlink()
                            else:
                                path.write_bytes(b"")
                            with self.assertRaisesRegex(ValueError, "missing or empty"):
                                self.package()
                            self.assertFalse(self.args.output_dir.exists())
                            path.write_bytes(content)

    def test_existing_windows_x86_roles(self):
        self.args.platform = "windows-x86"
        self.populate()
        self.package()
        self.assertEqual({p.stem for p in self.args.output_dir.glob("*.zip")}, {
            "openbf2-windows-x86-server", "openbf2-windows-x86-client",
            "openbf2-windows-x86-editor",
        })

    def test_windows_can_package_each_client(self):
        self.assertIn("client", PACKAGER.PACKAGES["windows-x86"])
        self.assertIn("client", PACKAGER.PACKAGES["windows-x64"])
        # Both bundle OpenAL Soft as BF2OpenAL.dll, with its licence, notice and source tarball.
        for platform, bits in (("windows-x86", "32-bit"), ("windows-x64", "64-bit")):
            with self.subTest(platform=platform):
                self.assertIn("BF2OpenAL.dll", PACKAGER.PACKAGES[platform]["client"][1])
                self.args.platform = platform
                self.args.output_dir = self.args.output_dir.parent / platform
                self.populate()
                self.package()
                name = "openbf2-{}-client".format(platform)
                with zipfile.ZipFile(self.args.output_dir / (name + ".zip")) as archive:
                    entries = archive.namelist()
                    self.assertIn(name + "/licenses/OpenAL-Soft-COPYING.txt", entries)
                    notice = archive.read(name + "/OpenAL-Soft-NOTICE.txt").decode()
                    changes = PACKAGER.openal_expected_changes(platform.removeprefix("windows-"))
                    for patch, digest in PACKAGER.openal_patches(changes):
                        data = archive.read(name + "/" + PACKAGER.OPENAL_PATCH_DIR + patch)
                        self.assertEqual(hashlib.sha256(data).hexdigest(), digest)
                self.assertIn("modified\nby OpenBF2", notice)
                self.assertNotIn("unmodified", notice)
                self.assertIn("any other\n{} OpenAL Soft build".format(bits), notice)
                self.assertTrue((self.args.output_dir / "openal-soft-0.0.0.tar.bz2").is_file())

    def test_install_instructions_for_every_package(self):
        for platform, roles in PACKAGER.PACKAGES.items():
            self.args.platform = platform
            self.populate()
            self.package()
            for role, (_, runtime) in roles.items():
                with self.subTest(platform=platform, role=role):
                    name = "openbf2-{}-{}".format(platform, role)
                    with zipfile.ZipFile(self.args.output_dir / (name + ".zip")) as archive:
                        readme = archive.read(name + "/README.txt").decode()
                        metadata = json.loads(archive.read(name + "/build-info.json"))
                    self.assertEqual(metadata["link_contract"],
                                     "diagnostic /FORCE" if role.endswith("-diagnostic") else "strict")
                    self.assertEqual("diagnostic /FORCE package" in readme, role.endswith("-diagnostic"))
                    if platform == "windows-x86":
                        self.assertEqual(metadata["link_contract"], "strict")
                        voice = "BF2VoipServer_w32ded.dll" if role == "server" else "BF2VoipServer.dll"
                        self.assertIn(voice, metadata["runtime_files"])
                        self.assertIn("independent diagnostic /FORCE link", readme)
                        if role == "server":
                            self.assertIn("AI library also retains its diagnostic /FORCE link", readme)
                    self.assertIn("Install (", readme)
                    self.assertIn("1. ", readme)
                    self.assertIn("Battlefield 2 1.50", readme)
                    for entry in ("python", "pylib-2.3.4.zip", runtime[0]):
                        self.assertIn(entry, readme)
                    if platform.startswith("windows-"):
                        self.assertIn('cd /d "C:\\Games\\Battlefield 2', readme)
                        self.assertIn('"C:\\OpenBF2\\{}\\{}"'.format(name, runtime[0]), readme)
                        self.assertIn("Start in", readme)
                        self.assertIn("No original EXE or DLL is replaced", readme)
                        if role == "client":
                            self.assertIn(r"%LOCALAPPDATA%\OpenBF2\Registry.dat", readme)
                        if role == "client" and platform == "windows-x86":
                            for entry in ("binkw32.dll", "d3dx9_25.dll", "bundled BF2OpenAL.dll",
                                          "OpenAL-Soft-NOTICE.txt", "application folder first", "pb\\",
                                          "working directory", "Checked against the code",
                                          "not runtime-tested here"):
                                self.assertIn(entry, readme)
                            self.assertNotIn("NovintHFX", readme)
                            self.assertNotIn("No PunkBuster", readme)
                        elif role == "client":
                            self.assertIn("cannot join servers that require PunkBuster", readme)
                            self.assertIn("ships the x86 client", readme)
                            self.assertIn("not include 64-bit d3dx9_24.dll and d3dx9_25.dll", readme)
                            self.assertIn("client will not\n   start without them", readme)
                            self.assertIn("installer supplies only\n   d3dx9_25.dll", readme)
                            for entry in ("bundled 64-bit BF2OpenAL.dll", "OpenAL-Soft-NOTICE.txt",
                                          "Checked against the code",
                                          "not runtime-tested here"):
                                self.assertIn(entry, readme)
                            self.assertNotIn("NovintHFX", readme)
                    else:
                        self.assertIn('cd "$HOME/Games/{}"'.format(name), readme)
                        self.assertIn("./" + runtime[0], readme)
                    if platform.startswith("macos-"):
                        for entry in ("Windows/Wine", "Settings/", "Profiles/",
                                      "case-insensitive", "xattr -dr com.apple.quarantine ."):
                            self.assertIn(entry, readme)
                        if role == "client":
                            self.assertIn("Application Support/OpenBF2/Profiles/", readme)
                            self.assertIn("Application Support/OpenBF2/Registry.con", readme)
                            self.assertIn(r"HKEY_LOCAL_MACHINE\SOFTWARE\Electronic Arts\EA Games\Battlefield 2\ergc = YOUR-CD-KEY", readme)
                            self.assertNotIn("macos-r1-registry-file.md", readme)
                    if role.startswith("editor"):
                        self.assertIn("+loadMod bf2", readme)
                        self.assertNotIn("+modPath mods/bf2", readme)
                    else:
                        self.assertIn("+modPath mods/bf2", readme)
                    if role.startswith("server"):
                        for entry in ("stock mods/bf2/Settings/ServerSettings.con",
                                      "mods/bf2/Settings/maplist.con", "Optional overrides: +config",
                                      "+mapList", "relative to the content root", "other than 16567"):
                            self.assertIn(entry, readme)
                        for entry in ("openbf2_cfg", "16890", "sv.internet 0", "mapList.append"):
                            self.assertNotIn(entry, readme)

    def test_macos_signing_notes(self):
        # Release CI packages Developer ID signed binaries; every other run packages ad-hoc ones.
        # The per-architecture ZIPs are CI artifacts and never notarized (the release ships the DMG).
        for signing in ("adhoc", "developer-id"):
            self.args.platform = "macos-arm64"
            self.args.macos_signing = signing
            self.args.output_dir = Path(self.temp.name) / ("packages-" + signing)
            self.populate()
            self.package()
            for role in ("client", "server"):
                with self.subTest(signing=signing, role=role):
                    name = "openbf2-macos-arm64-" + role
                    with zipfile.ZipFile(self.args.output_dir / (name + ".zip")) as archive:
                        readme = archive.read(name + "/README.txt").decode()
                        metadata = json.loads(archive.read(name + "/build-info.json"))
                    self.assertEqual(metadata["macos_signing"], signing)
                    developer_id = signing == "developer-id"
                    self.assertEqual("signed with a Developer ID" in readme, developer_id)
                    self.assertEqual("ad-hoc signed" in readme, not developer_id)
                    self.assertIn("CI artifact and not notarized", readme)
                    self.assertIn("openbf2-macos.dmg", readme)
                    self.assertNotIn("this archive is notarized", readme)
                    self.assertIn("xattr -dr com.apple.quarantine .", readme)

    def test_macos_openal_sources_and_patch_record(self):
        self.args.platform = "macos-x86_64"
        self.populate()
        self.package()
        name = "openbf2-macos-x86_64-client"
        with zipfile.ZipFile(self.args.output_dir / (name + ".zip")) as archive:
            self.assertIn(name + "/libopenal.1.dylib", archive.namelist())
            self.assertIn(name + "/licenses/OpenAL-Soft-COPYING.txt", archive.namelist())
            notice = archive.read(name + "/OpenAL-Soft-NOTICE.txt").decode()
            self.assertIn("libopenal.1.dylib", notice)
            self.assertIn("Contents/Frameworks", notice)
            self.assertIn("no system OpenAL fallback", notice)
            self.assertIn("Contents/MacOS/libopenal.1.dylib", notice)
            self.assertIn("Contents/Resources/OpenAL-Soft/", notice)
            self.assertIn("codesign --force --deep --sign - --options=0", notice)
            self.assertIn("--preserve-metadata=entitlements", notice)
            self.assertIn("Gatekeeper", notice)
            self.assertIn("outside /Applications", notice)
            self.assertIn("ask for microphone permission again", notice)
            self.assertNotIn("retains microphone", notice)
            self.assertIn("System OpenAL rows load no library and are refused", notice)
            self.assertNotIn("disable-library-validation", notice)
            for patch, _ in PACKAGER.openal_patches(PACKAGER.openal_expected_changes("x64")):
                self.assertIn(name + "/" + PACKAGER.OPENAL_PATCH_DIR + patch, archive.namelist())
        self.assertTrue((self.args.output_dir / "openal-soft-0.0.0.tar.bz2").is_file())
        build = self.args.build_dir / "openal-soft/BUILD.txt"
        build.write_text(re.sub(r"^Source changes:.*$", "Source changes: none", build.read_text(), flags=re.M))
        with self.assertRaisesRegex(ValueError, "current patch set"):
            self.package()

    def test_posix_openal_refuses_incomplete_or_stale_sources(self):
        for platform, library, directory in (("linux", "libopenal.so.1", "bin_linux"),
                                              ("macos", "libopenal.1.dylib", "bin_macos")):
            with self.subTest(platform=platform):
                client = self.args.build_dir / directory / library
                client.parent.mkdir(parents=True, exist_ok=True)
                client.write_bytes(b"synthetic shared library")
                stage = fake_openal_stage(self.args.build_dir, platform + "-x64")
                info, archive, patches = PACKAGER.validate_openal_stage(stage, platform, client, "x86_64")
                self.assertEqual(len(patches), len(PACKAGER.openal_patches(info)))
                original = (stage / "BUILD.txt").read_text()
                for changed, error in ((re.sub(r"^Source changes:.*\n", "", original, flags=re.M), "current patch set"),
                                       (original.replace("-DALSOFT_EAX=ON", "-DALSOFT_EAX=OFF"), "ALSOFT_EAX=ON")):
                    (stage / "BUILD.txt").write_text(changed)
                    with self.assertRaisesRegex(ValueError, error):
                        PACKAGER.validate_openal_stage(stage, platform, client, "x86_64")
                (stage / "BUILD.txt").write_text(original)
                patch = patches[-1]
                original_patch = patch.read_bytes()
                patch.write_bytes(b"tampered")
                with self.assertRaisesRegex(ValueError, "SHA-256"):
                    PACKAGER.validate_openal_stage(stage, platform, client, "x86_64")
                patch.write_bytes(original_patch)
                client.write_bytes(b"stale library")
                with self.assertRaisesRegex(ValueError, "is not the staged"):
                    PACKAGER.validate_openal_stage(stage, platform, client, "x86_64")

    def test_openal_stage_matches_the_package_target(self):
        for platform, arch, library, directory in (
                ("windows", "x86", "BF2OpenAL.dll", "bin_client"),
                ("windows", "x64", "BF2OpenAL.dll", "bin_client"),
                ("linux", "x86_64", "libopenal.so.1", "bin_linux"),
                ("linux", "arm64", "libopenal.so.1", "bin_linux"),
                ("macos", "x86_64", "libopenal.1.dylib", "bin_macos"),
                ("macos", "arm64", "libopenal.1.dylib", "bin_macos")):
            with self.subTest(platform=platform, arch=arch):
                client = self.args.build_dir / directory / library
                client.parent.mkdir(parents=True, exist_ok=True)
                client.write_bytes(b"synthetic library")
                stage = fake_openal_stage(self.args.build_dir, platform + "-" + arch)
                PACKAGER.validate_openal_stage(stage, platform, client, arch)
                original = (stage / "BUILD.txt").read_text()
                wrong_arch = "x86" if arch != "x86" else "x64"
                mutations = [(original.replace("Target platform: " + platform, "Target platform: wrong"), "target platform"),
                             (original.replace("Target platform: " + platform + " " + arch,
                                               "Target platform: " + platform + " " + wrong_arch), "target platform"),
                             (re.sub(r"^Built with:.*$", "Built with: MSVC x86", original, flags=re.M), "Built with")]
                if platform == "macos":
                    mutations.extend((
                        (original.replace("-DCMAKE_OSX_DEPLOYMENT_TARGET=11.0", "-DCMAKE_OSX_DEPLOYMENT_TARGET=15.0"), "DEPLOYMENT_TARGET"),
                        (original.replace("-DCMAKE_OSX_ARCHITECTURES=" + arch, "-DCMAKE_OSX_ARCHITECTURES=" + wrong_arch), "ARCHITECTURES")))
                for changed, message in mutations:
                    (stage / "BUILD.txt").write_text(changed)
                    with self.assertRaisesRegex(ValueError, message):
                        PACKAGER.validate_openal_stage(stage, platform, client, arch)
                (stage / "BUILD.txt").write_text(original)
                if platform == "macos":
                    stage = fake_openal_stage(self.args.build_dir, "macos-universal")
                    PACKAGER.validate_openal_stage(stage, platform, client, arch)

    def test_linux_artifact_openal_sources_without_elf_tools(self):
        # Exercise the real data-copy path here too; the full ELF closure fixture needs Linux.
        spec = importlib.util.spec_from_file_location("linux_stage", SOURCE / "tools/linux/release/stage-artifacts.py")
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        prefix = self.args.build_dir / "sdk"
        library_dir = prefix / "lib"
        library_dir.mkdir(parents=True)
        (library_dir / "libopenal.so.1").write_bytes(b"synthetic shared library")
        stage = fake_openal_stage(prefix, "linux-x64", library_dir=library_dir)
        retained = prefix / "share/openbf2/openal-soft"
        retained.parent.mkdir(parents=True)
        shutil.move(stage, retained)
        artifact = module.Artifact(self.args.output_dir, "engine", None, None, None, "", "", {}, [])
        module.openal_sources(artifact, prefix, SOURCE)
        self.assertEqual((self.args.output_dir / "share/licenses/openal-soft-0.0.0.tar.bz2").read_bytes(),
                         (retained / "openal-soft-0.0.0.tar.bz2").read_bytes())
        notice = (self.args.output_dir / "lib/OpenAL-Soft-NOTICE.txt").read_text()
        self.assertIn("-DALSOFT_EAX=ON", notice)
        self.assertIn("no system OpenAL fallback", notice)
        for patch in retained.glob("*.patch"):
            self.assertEqual((self.args.output_dir / "share/licenses/OpenAL-Soft-patches" / patch.name).read_bytes(),
                             patch.read_bytes())
        record = retained / "BUILD.txt"
        record.write_text("\n".join(line for line in record.read_text().splitlines()
                                   if not line.startswith("Source changes:")) + "\n")
        with self.assertRaisesRegex(ValueError, "current patch set"):
            module.openal_sources(artifact, prefix, SOURCE)

    def test_unsigned_windows_packages_say_so(self):
        self.populate()
        self.package()
        name = "openbf2-windows-x64-server"
        with zipfile.ZipFile(self.args.output_dir / (name + ".zip")) as archive:
            self.assertEqual(json.loads(archive.read(name + "/build-info.json"))["windows_signing"], "not configured")
            self.assertIn("not code-signed", archive.read(name + "/README.txt").decode())


WINDOWS_RUNTIME = {
    "x64": {"BF2.exe", "dice_py.dll", "RendDX9.dll", "SwiffPlayer.dll", "BF2Audio.dll",
            "TextureAtlasBuilder.dll", "aidll.dll", "BF2OpenAL.dll"} | ENGINE_FILES["client"] | VC_RUNTIME["x64"],
    "server": {"bf2_w32ded.exe", "dice_py.dll", "AIDLL_w32ded.dll", "BF2VoipServer_w32ded.dll"}
              | ENGINE_FILES["server"] | VC_RUNTIME["x86"],
    "editor": {"BF2Editor.exe", "dice_py.dll", "RendDX9.dll", "TextureAtlasBuilder.dll",
               "BF2VoipServer.dll"} | ENGINE_FILES["editor"] | VC_RUNTIME["x86"],
}
WINDOWS_LICENCES = {
    "LICENSE", "licenses/Python-LICENSE.txt", "licenses/zlib.txt", "licenses/Minizip.txt",
    "licenses/TinyXML.txt", "licenses/RSA-MD5.txt", "licenses/GameSpy.txt",
    "licenses/Ogg-COPYING.txt", "licenses/Vorbis-COPYING.txt", "licenses/gameswf.txt",
    "licenses/gameswf-base.txt", "licenses/FFmpeg-COPYING.LGPLv2.1.txt",
    "licenses/OpenAL-Soft-COPYING.txt", "licenses/ImGui-LICENSE.txt", "licenses/ImGuizmo-LICENSE.txt",
    "licenses/RmlUi-LICENSE.txt", "licenses/FreeType-LICENSE.txt", "licenses/FreeType-FTL.txt",
    "licenses/Microsoft-VC-Runtime.txt",
}
# The current OpenAL Soft source patches, which every Windows client package carries (build_openal_soft.py).
WINDOWS_LICENCES |= {PACKAGER.OPENAL_PATCH_DIR + name
                     for name, _ in PACKAGER.openal_patches(PACKAGER.openal_expected_changes("x64"))}


class ReleasePackageTests(unittest.TestCase):
    """The one-package-per-platform release assets, assembled from the per-role CI ZIPs."""

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.packages = self.root / "artifacts"
        self.output = self.root / "release"
        self.vc_redist = fake_vc_redist(self.root)

    def build(self, platform, omit=()):
        """One CI leg: synthetic build outputs, packaged into that leg's artifact folder."""
        build_dir = self.root / ("build-" + platform)
        for directory, names in PACKAGER.PACKAGES[platform].values():
            for name in names:
                path = build_dir / directory / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"synthetic fixture: " + platform.encode("ascii") + b" " + name.encode("ascii"))
        if platform.startswith("windows-"):
            fake_openal_stage(build_dir, platform)
        args = SimpleNamespace(
            source_dir=SOURCE, build_dir=build_dir, output_dir=self.packages / ("packages-" + platform),
            native_sources=self.root / "native", platform=platform, omit=list(omit),
            revision="a" * 40, repository="kr4uzi/OpenBF2", vc_redist_dir=self.vc_redist,
        )
        with contextlib.redirect_stdout(io.StringIO()):
            PACKAGER.package(args)

    def sign(self, packages=None, output=None, exit_code=0):
        """Release CI's signing session over the legs' ZIPs, with a stand-in script that marks every file it
        gets and records one line per call."""
        script = self.root / "sign.py"
        script.write_text("import sys\nfrom pathlib import Path\n"
                          "with open({!r}, 'a') as out:\n"
                          "    out.write(' '.join(Path(name).name for name in sys.argv[1:]) + '\\n')\n"
                          "for name in sys.argv[1:]:\n"
                          "    Path(name).write_bytes(Path(name).read_bytes() + b' [signed]')\n"
                          "sys.exit({})\n".format(str(self.root / "signed.txt"), exit_code))
        args = SimpleNamespace(sign_windows="certum", packages_dir=packages or self.packages,
                               output_dir=output or self.root / "signed", revision="a" * 40,
                               source_dir=SOURCE, windows_sign_script=script)
        with contextlib.redirect_stdout(io.StringIO()):
            PACKAGER.sign_windows(args)
        return args.output_dir

    def assemble(self, release, allow_missing=False, packages=None):
        args = SimpleNamespace(release=release, packages_dir=packages or self.packages, output_dir=self.output,
                               allow_missing=allow_missing, revision="a" * 40, repository="kr4uzi/OpenBF2")
        with contextlib.redirect_stdout(io.StringIO()):
            PACKAGER.assemble_release(args)

    def read(self, name):
        path = self.output / (name + ".zip")
        self.assertEqual(path.with_name(path.name + ".sha256").read_bytes(),
                         (hashlib.sha256(path.read_bytes()).hexdigest() + "  " + path.name + "\n").encode("ascii"))
        with zipfile.ZipFile(path) as archive:
            contents = {info.filename: (info, archive.read(info)) for info in archive.infolist()}
        for entry in contents:
            self.assertTrue(entry.startswith(name + "/"), entry)
        contents = {entry[len(name) + 1:]: value for entry, value in contents.items()}
        return contents, json.loads(contents["build-info.json"][1]), contents["README.txt"][1].decode()

    def rewrite_x64_client(self, omit=(), replacements=None):
        """Alter non-runtime entries and refresh the ZIP checksum, leaving runtime hashes valid."""
        name = "openbf2-windows-x64-client"
        path = self.packages / "packages-windows-x64" / (name + ".zip")
        with zipfile.ZipFile(path) as archive:
            entries = [(info, archive.read(info)) for info in archive.infolist()]
        with zipfile.ZipFile(path, "w") as archive:
            for info, data in entries:
                entry = info.filename.removeprefix(name + "/")
                if entry not in omit:
                    archive.writestr(info, (replacements or {}).get(entry, data))
        path.with_name(path.name + ".sha256").write_text(
            hashlib.sha256(path.read_bytes()).hexdigest() + "  " + path.name + "\n", encoding="ascii")

    def test_windows_release_requires_the_openal_notice(self):
        self.build("windows-x86", omit=("client",))
        self.build("windows-x64")
        self.rewrite_x64_client(omit=("OpenAL-Soft-NOTICE.txt",))
        for allow_missing in (False, True):
            with self.subTest(allow_missing=allow_missing):
                with self.assertRaisesRegex(ValueError, "contains BF2OpenAL.dll but lacks OpenAL-Soft-NOTICE.txt"):
                    self.assemble("windows", allow_missing=allow_missing)
                self.assertFalse(self.output.exists())

    def test_windows_release_requires_each_recorded_openal_patch(self):
        self.build("windows-x86", omit=("client",))
        for patch, _ in PACKAGER.openal_patches(PACKAGER.openal_expected_changes("x64")):
            entry = PACKAGER.OPENAL_PATCH_DIR + patch
            for missing in (True, False):
                with self.subTest(patch=patch, missing=missing):
                    self.build("windows-x64")
                    if missing:
                        self.rewrite_x64_client(omit=(entry,))
                        message = "lacks " + re.escape(entry) + " recorded in OpenAL-Soft-NOTICE.txt"
                    else:
                        self.rewrite_x64_client(replacements={entry: b"tampered source patch"})
                        message = re.escape(entry) + " does not match the SHA-256 in OpenAL-Soft-NOTICE.txt"
                    for allow_missing in (False, True):
                        with self.subTest(allow_missing=allow_missing):
                            with self.assertRaisesRegex(ValueError, message):
                                self.assemble("windows", allow_missing=allow_missing)
                            self.assertFalse(self.output.exists())

    def test_windows_release_requires_the_openal_source_tarball(self):
        self.build("windows-x86", omit=("client",))
        self.build("windows-x64")
        (self.packages / "packages-windows-x64/openal-soft-0.0.0.tar.bz2").unlink()
        for allow_missing in (False, True):
            with self.subTest(allow_missing=allow_missing):
                with self.assertRaisesRegex(ValueError, "No OpenAL Soft source tarball"):
                    self.assemble("windows", allow_missing=allow_missing)
                self.assertFalse(self.output.exists())

    def test_windows_release_requires_the_current_patch_record(self):
        self.build("windows-x86", omit=("client",))
        for replacement in ("", "Source changes: none\n"):
            self.build("windows-x64")
            path = self.packages / "packages-windows-x64/openbf2-windows-x64-client.zip"
            with zipfile.ZipFile(path) as archive:
                notice = archive.read("openbf2-windows-x64-client/OpenAL-Soft-NOTICE.txt").decode()
            changed = re.sub(r"^Source changes:.*\n", replacement, notice, flags=re.M)
            self.rewrite_x64_client(omit=tuple(PACKAGER.OPENAL_PATCH_DIR + patch for patch, _ in
                                              PACKAGER.openal_patches(PACKAGER.openal_expected_changes("x64"))),
                                    replacements={"OpenAL-Soft-NOTICE.txt": changed.encode()})
            for allow_missing in (False, True):
                with self.subTest(replacement=replacement, allow_missing=allow_missing):
                    with self.assertRaisesRegex(ValueError, "current patch set"):
                        self.assemble("windows", allow_missing=allow_missing)
                    self.assertFalse(self.output.exists())

    def test_windows_release_merges_the_openal_patches(self):
        self.build("windows-x86")
        self.build("windows-x64")
        self.assemble("windows")
        contents, metadata, readme = self.read("openbf2-windows")
        for patch, digest in PACKAGER.openal_patches(PACKAGER.openal_expected_changes("x64")):
            self.assertEqual(hashlib.sha256(contents[PACKAGER.OPENAL_PATCH_DIR + patch][1]).hexdigest(), digest)
            self.assertIn("licenses\\OpenAL-Soft-patches\\" + patch, readme)
        notice = contents["x64/OpenAL-Soft-NOTICE.txt"][1].decode()
        self.assertIn("modified\nby OpenBF2", notice)
        self.assertNotIn("unmodified", notice)
        self.assertEqual({entry for entry in contents if entry.endswith("OpenAL-Soft-NOTICE.txt")},
                         {"x64/OpenAL-Soft-NOTICE.txt"})
        self.assertEqual([component["folder"] for component in metadata["components"]],
                         ["x64", "server", "editor"])
        self.assertNotIn("omitted", metadata)
        for entry, digest in metadata["runtime_files"].items():
            self.assertEqual(hashlib.sha256(contents[entry][1]).hexdigest(), digest)
        self.assertFalse(any(entry.startswith("x86/") for entry in contents))
        self.assertNotIn("x86\\OpenAL-Soft-NOTICE.txt", readme)

    def test_windows_release_layout(self):
        self.build("windows-x86")
        self.build("windows-x64")
        self.assemble("windows")
        self.assertEqual({path.name for path in self.output.iterdir()}, {
            "openbf2-windows.zip", "openbf2-windows.zip.sha256",
            "openal-soft-0.0.0.tar.bz2", "openal-soft-0.0.0.tar.bz2.sha256",
        })
        source = self.output / "openal-soft-0.0.0.tar.bz2"
        self.assertEqual(source.read_bytes(), b"synthetic source tarball")
        self.assertEqual(source.with_name(source.name + ".sha256").read_bytes(),
                         (hashlib.sha256(source.read_bytes()).hexdigest() + "  " + source.name + "\n").encode("ascii"))
        contents, metadata, readme = self.read("openbf2-windows")
        runtime = {folder + "/" + name for folder, names in WINDOWS_RUNTIME.items() for name in names}
        notices = {"x64/OpenAL-Soft-NOTICE.txt"}
        self.assertEqual(set(contents), runtime | notices | WINDOWS_LICENCES | {"README.txt", "build-info.json"})
        # Each folder holds its own leg's binaries, byte for byte.
        self.assertEqual(contents["x64/BF2.exe"][1], b"synthetic fixture: windows-x64 BF2.exe")
        self.assertFalse(any(entry.startswith("x86/") for entry in contents))
        self.assertNotIn("x64/d3dx9_25.dll", contents)
        self.assertEqual(contents["server/dice_py.dll"][1], b"synthetic fixture: windows-x86 dice_py.dll")
        # Each folder carries the Visual C++ runtime of its architecture.
        for folder, arch in (("x64", "x64"), ("server", "x86"), ("editor", "x86")):
            for entry in VC_RUNTIME[arch]:
                self.assertEqual(contents[folder + "/" + entry][1],
                                 (self.vc_redist / arch / "Microsoft.VC143.CRT" / entry).read_bytes())
        self.assertIn("any other\n64-bit OpenAL Soft build", contents["x64/OpenAL-Soft-NOTICE.txt"][1].decode())
        for notice in notices:
            self.assertIn("OpenAL-Soft-COPYING.txt in the package's licenses folder", contents[notice][1].decode())
            self.assertIn("modified\nby OpenBF2", contents[notice][1].decode())
            self.assertNotIn("unmodified", contents[notice][1].decode())
        self.assertEqual(metadata["package"], "openbf2-windows")
        self.assertEqual(metadata["revision"], "a" * 40)
        self.assertEqual(metadata["source"], "https://github.com/kr4uzi/OpenBF2/tree/" + "a" * 40)
        self.assertEqual(metadata["windows_signing"], "not configured")
        self.assertNotIn("omitted", metadata)
        self.assertEqual(set(metadata["runtime_files"]), runtime)
        for entry, digest in metadata["runtime_files"].items():
            self.assertEqual(hashlib.sha256(contents[entry][1]).hexdigest(), digest)
        self.assertEqual([(c["folder"], c["package"], c["link_contract"]) for c in metadata["components"]], [
            ("x64", "openbf2-windows-x64-client", "strict"),
            ("server", "openbf2-windows-x86-server", "strict"), ("editor", "openbf2-windows-x86-editor", "strict"),
        ])
        self.assertEqual([c["vc_runtime"] for c in metadata["components"]],
                         ["14.44.35112/{}/Microsoft.VC143.CRT".format(arch) for arch in ("x64", "x86", "x86")])
        # The facts of the three per-role READMEs, merged.
        for text in (
            "OpenBF2: openbf2-windows", "Source revision: " + "a" * 40, "does not contain a\nBattlefield 2 installation",
            "Do not mix rebuilt client/editor engine plugins with retail engine plugins",
            "x64\\", "server\\", "editor\\", "licenses\\", "build-info.json",
            "Microsoft Visual C++ runtime is included", "vcruntime140*.dll and msvcp140*.dll",
            "x64 in x64\\", "x86 in server\\ and editor\\", "no Visual C++ redistributable",
            "The UCRT (api-ms-win-crt-*.dll) is part of\n  Windows 10/11",
            "licenses\\Microsoft-VC-Runtime.txt", "Microsoft Visual C++ runtime DLLs in every folder",
            "not code-signed", "Only the x64 client ships; it cannot join servers that require PunkBuster",
            "This ZIP does not include 64-bit d3dx9_24.dll and d3dx9_25.dll: the client\n  will not start",
            "the OpenBF2 installer supplies only\n  d3dx9_25.dll",
            "%LOCALAPPDATA%\\OpenBF2\\Registry.dat", "docs/registry-file.md",
            "other than 16567", "do not establish loading, joining or gameplay",
            'cd /d "C:\\Games\\Battlefield 2"', 'cd /d "C:\\Games\\Battlefield 2 Server"',
            'x64 client:\n      "C:\\OpenBF2\\openbf2-windows\\x64\\BF2.exe" +modPath mods/bf2 +fullscreen 0',
            '"C:\\OpenBF2\\openbf2-windows\\server\\bf2_w32ded.exe" +modPath mods/bf2',
            '"C:\\OpenBF2\\openbf2-windows\\editor\\BF2Editor.exe" +loadMod bf2',
            "+tutorialMessages 0", "Start in", "No original EXE or DLL is replaced", "+modPath selects a mod",
            "pylib-2.3.4.zip",
            # x64 client
            "does not use the game folder's 32-bit DLLs", "bundled 64-bit BF2OpenAL.dll",
            "x64\\OpenAL-Soft-NOTICE.txt", "cannot join servers that require PunkBuster", "ships the x86 client",
            "Checked against the code; not runtime-tested here",
            # server
            "stock mods/bf2/Settings/ServerSettings.con", "mods/bf2/Settings/maplist.con",
            "Optional overrides: +config", "+mapList", "relative to the content root",
            # editor
            "Bink, d3dx9_25 and an\n   OpenAL provider", "BF2OpenAL.dll\n   through the working directory",
            # link contracts
            "Every executable links strictly", "server\\BF2VoipServer_w32ded.dll",
            "editor\\BF2VoipServer.dll", "independent diagnostic /FORCE\n   links",
            "server\\AIDLL_w32ded.dll) also retains\n   its diagnostic /FORCE link",
            "does not establish side-DLL completeness",
            # licences and notices
            "licenses\\Python-LICENSE.txt", "licenses\\FFmpeg-COPYING.LGPLv2.1.txt", "x64 client's RendDX9.dll",
            "licenses\\ImGui-LICENSE.txt", "licenses\\ImGuizmo-LICENSE.txt", "licenses\\OpenAL-Soft-COPYING.txt",
            "openal-soft-<version>.tar.bz2", "LICENSE",
        ):
            self.assertIn(text, readme)
        for text in ("NovintHFX", "This CI build lacks", "diagnostic /FORCE package", "macOS",
                     "runtime of the folder's architecture"):
            self.assertNotIn(text, readme)
        for entry in WINDOWS_LICENCES:
            self.assertIn(entry.replace("/", "\\"), readme)

    def test_sign_windows(self):
        # One signing call for every program and DLL of every Windows ZIP; the signed ZIPs keep their entries,
        # order, dates and modes, and carry new hashes, the signing in build-info and README, and new checksums.
        self.build("windows-x86")
        self.build("windows-x64")
        signed = self.sign()
        calls = (self.root / "signed.txt").read_text().splitlines()
        self.assertEqual(len(calls), 1)
        expected = []
        for path in self.packages.rglob("openbf2-windows-*.zip"):
            with zipfile.ZipFile(path) as archive:
                runtime = json.loads(archive.read(path.stem + "/build-info.json"))["runtime_files"]
            expected += [entry for entry in runtime if entry.lower().endswith((".exe", ".dll"))]
        self.assertEqual(sorted(calls[0].split()), sorted(expected))
        names = sorted(path.name for path in signed.glob("*.zip"))
        self.assertEqual(names, sorted(path.name for path in self.packages.rglob("*.zip")))
        for name in names:
            original = next(self.packages.rglob(name))
            path = signed / name
            with self.subTest(package=name):
                self.assertEqual(path.with_name(name + ".sha256").read_text(encoding="ascii"),
                                 hashlib.sha256(path.read_bytes()).hexdigest() + "  " + name + "\n")
                with zipfile.ZipFile(original) as before, zipfile.ZipFile(path) as after:
                    old, new = before.infolist(), after.infolist()
                    self.assertEqual([(i.filename, i.date_time, i.external_attr, i.create_system) for i in old],
                                     [(i.filename, i.date_time, i.external_attr, i.create_system) for i in new])
                    prefix = name[:-4] + "/"
                    metadata = json.loads(after.read(prefix + "build-info.json"))
                    readme = after.read(prefix + "README.txt").decode()
                    for entry, digest in metadata["runtime_files"].items():
                        data = after.read(prefix + entry)
                        self.assertEqual(hashlib.sha256(data).hexdigest(), digest)
                        program = entry.lower().endswith((".exe", ".dll"))
                        self.assertEqual(data.endswith(b" [signed]"), program, entry)
                    for info in old:
                        entry = info.filename[len(prefix):]
                        if entry not in metadata["runtime_files"] and entry not in ("build-info.json", "README.txt"):
                            self.assertEqual(after.read(info.filename), before.read(info), entry)
                self.assertEqual(metadata["windows_signing"], "certum")
                self.assertIn("code-signed (Authenticode, Certum code signing certificate)", readme)
                self.assertNotIn("not code-signed", readme)
        tarball = signed / "openal-soft-0.0.0.tar.bz2"
        self.assertEqual(tarball.read_bytes(), b"synthetic source tarball")
        self.assertTrue(tarball.with_name(tarball.name + ".sha256").is_file())
        # the release assembled from the signed ZIPs says so
        self.assemble("windows", packages=signed)
        _, metadata, readme = self.read("openbf2-windows")
        self.assertEqual(metadata["windows_signing"], "certum")
        self.assertIn("- These Windows binaries are code-signed (Authenticode, Certum code signing certificate).",
                      readme)
        self.assertNotIn("not code-signed", readme)

    def test_sign_windows_failure_writes_nothing(self):
        self.build("windows-x86")
        with self.assertRaisesRegex(ValueError, "Signing failed with exit code 3"):
            self.sign(exit_code=3)
        self.assertFalse((self.root / "signed").exists())

    def test_sign_windows_checks_its_inputs(self):
        self.build("windows-x86")
        with self.assertRaisesRegex(ValueError, "outside --packages-dir"):
            self.sign(output=self.packages / "signed")
        signed = self.sign()
        with self.assertRaisesRegex(ValueError, "already signed"):
            self.sign(packages=signed, output=self.root / "twice")
        with self.assertRaisesRegex(ValueError, "No Windows per-role ZIPs"):
            self.sign(packages=self.root / "release-empty")
        zip_path = next(self.packages.rglob("openbf2-windows-x86-server.zip"))
        zip_path.write_bytes(zip_path.read_bytes() + b"tampered")
        with self.assertRaisesRegex(ValueError, "does not match"):
            self.sign(output=self.root / "tampered")

    def test_windows_release_signing(self):
        # a mix of signed and unsigned components is refused
        self.build("windows-x86")
        self.build("windows-x64")
        signed = self.sign()
        mixed = self.root / "mixed"
        mixed.mkdir()
        for path in signed.glob("openbf2-windows-x86-*"):
            (mixed / path.name).write_bytes(path.read_bytes())
        for path in (self.packages / "packages-windows-x64").iterdir():
            (mixed / path.name).write_bytes(path.read_bytes())
        with self.assertRaisesRegex(ValueError, "differ in windows_signing"):
            self.assemble("windows", packages=mixed)

    def test_windows_release_without_d3dx(self):
        # Without a usable D3DX source the legs package their servers only.
        self.build("windows-x86", omit=("client", "editor"))
        self.build("windows-x64", omit=("client",))
        # A release needs every component and writes nothing otherwise.
        with self.assertRaisesRegex(ValueError, "a windows release needs every component"):
            self.assemble("windows")
        self.assertFalse(self.output.exists())
        # CI runs package what was built and say what is missing.
        self.assemble("windows", allow_missing=True)
        self.assertEqual({path.name for path in self.output.iterdir()},
                         {"openbf2-windows.zip", "openbf2-windows.zip.sha256"})
        contents, metadata, readme = self.read("openbf2-windows")
        self.assertEqual(metadata["omitted"], ["x64", "editor"])
        self.assertEqual(set(metadata["runtime_files"]), {"server/" + name for name in WINDOWS_RUNTIME["server"]})
        self.assertEqual({entry for entry in contents if "/" in entry and not entry.startswith("licenses/")},
                         {"server/" + name for name in WINDOWS_RUNTIME["server"]})
        self.assertIn("This CI build lacks x64\\, editor\\", readme)
        self.assertIn("Release packages always contain all three folders", readme)
        for text in ("x64\\BF2.exe", "editor\\BF2Editor.exe", "OpenAL-Soft-NOTICE.txt", "openal-soft-"):
            self.assertNotIn(text, readme)
        self.assertNotIn("licenses/OpenAL-Soft-COPYING.txt", contents)

    def test_windows_release_without_x86_client(self):
        # Default CI builds no x86 client; this must still be a complete release, including signing.
        self.build("windows-x86", omit=("client",))
        self.build("windows-x64")
        self.assemble("windows", packages=self.sign())
        contents, metadata, _ = self.read("openbf2-windows")
        self.assertNotIn("omitted", metadata)
        self.assertEqual(metadata["windows_signing"], "certum")
        self.assertFalse(any(entry.startswith("x86/") for entry in contents))
        self.assertIn("server/bf2_w32ded.exe", contents)
        self.assertIn("editor/BF2Editor.exe", contents)

    def test_windows_release_with_x64_client_missing(self):
        # A legacy x86 artifact cannot substitute for the missing x64 client.
        self.build("windows-x86")
        self.build("windows-x64", omit=("client",))
        with self.assertRaisesRegex(ValueError, "a windows release needs every component"):
            self.assemble("windows")
        self.assemble("windows", allow_missing=True)
        contents, metadata, readme = self.read("openbf2-windows")
        self.assertEqual(metadata["omitted"], ["x64"])
        self.assertNotIn("x86/OpenAL-Soft-NOTICE.txt", contents)
        self.assertNotIn("licenses/FFmpeg-COPYING.LGPLv2.1.txt", contents)
        self.assertFalse((self.output / "openal-soft-0.0.0.tar.bz2").exists())

    def test_release_inputs_are_verified(self):
        self.build("windows-x86")
        self.build("windows-x64")
        artifacts = self.packages / "packages-windows-x86"
        checksum = artifacts / "openbf2-windows-x86-server.zip.sha256"
        original = checksum.read_bytes()
        checksum.write_bytes(b"0" * 64 + b"  openbf2-windows-x86-server.zip\n")
        with self.assertRaisesRegex(ValueError, "does not match openbf2-windows-x86-server.zip.sha256"):
            self.assemble("windows")
        checksum.write_bytes(original)
        # The two legs' OpenAL Soft tarballs must be the same pinned file.
        (artifacts / "openal-soft-0.0.0.tar.bz2").write_bytes(b"other")
        with self.assertRaisesRegex(ValueError, "Conflicting inputs"):
            self.assemble("windows")
        self.assertFalse(self.output.exists())

    def test_windows_release_requires_the_vc_runtime(self):
        # A per-role ZIP packaged without the app-local runtime (an older packager) is refused.
        self.build("windows-x86")
        with mock.patch.object(PACKAGER, "vc_runtime", return_value=(None, {})):
            self.build("windows-x64")
        for allow_missing in (False, True):
            with self.assertRaisesRegex(ValueError, "openbf2-windows-x64-client.zip lacks the app-local "
                                        "Visual C\\+\\+ runtime \\(vcruntime140.dll, msvcp140.dll\\)"):
                self.assemble("windows", allow_missing=allow_missing)
        self.assertFalse(self.output.exists())

    def test_release_rejects_another_revision(self):
        self.build("linux-x64")
        args = SimpleNamespace(release="linux", packages_dir=self.packages, output_dir=self.output,
                               allow_missing=False, revision="b" * 40, repository="kr4uzi/OpenBF2")
        with self.assertRaisesRegex(ValueError, "expected openbf2-linux-x64-server at b{40}"):
            PACKAGER.assemble_release(args)
        self.assertFalse(self.output.exists())

    def test_linux_release_layout(self):
        self.build("linux-x64")
        self.assemble("linux")
        self.assertEqual({path.name for path in self.output.iterdir()},
                         {"openbf2-linux.zip", "openbf2-linux.zip.sha256"})
        contents, metadata, readme = self.read("openbf2-linux")
        licences = {"LICENSE", "licenses/Python-LICENSE.txt", "licenses/zlib.txt", "licenses/Minizip.txt",
                    "licenses/TinyXML.txt", "licenses/RSA-MD5.txt", "licenses/GameSpy.txt"}
        self.assertEqual(set(contents), {"bf2", "libdice_py.so", "libaidll.so", "README.txt", "build-info.json"}
                         | ENGINE_FILES["server"] | licences)
        for entry in ("bf2", "libdice_py.so", "libaidll.so"):
            self.assertEqual(contents[entry][0].external_attr >> 16 & 0o777, 0o755)
        for entry in ("LICENSE", "openbf2_climates.txt"):
            self.assertEqual(contents[entry][0].external_attr >> 16 & 0o777, 0o644)
        self.assertEqual(metadata["package"], "openbf2-linux")
        self.assertEqual(set(metadata["runtime_files"]), {"bf2", "libdice_py.so", "libaidll.so"} | ENGINE_FILES["server"])
        for entry, digest in metadata["runtime_files"].items():
            self.assertEqual(hashlib.sha256(contents[entry][1]).hexdigest(), digest)
        self.assertEqual(metadata["components"], [{"folder": ".", "package": "openbf2-linux-x64-server",
                                                   "platform": "linux-x64", "role": "server",
                                                   "link_contract": "strict"}])
        self.assertNotIn("windows_signing", metadata)
        for text in ("OpenBF2: openbf2-linux", "x64 dedicated server", "Ubuntu 22.04", "Keep libdice_py.so and libaidll.so beside bf2",
                     'cd "$HOME/Games/openbf2-linux"', "chmod +x bf2", "./bf2 +modPath mods/bf2",
                     "stock mods/bf2/Settings/ServerSettings.con", "other than 16567",
                     "Linux server content with lowercase game paths", "licenses/Python-LICENSE.txt",
                     "licenses/GameSpy.txt", "build-info.json"):
            self.assertIn(text, readme)
        for text in ("(clients)", "OpenAL", "xattr", "Windows requires"):
            self.assertNotIn(text, readme)

    def test_release_command_line(self):
        self.build("linux-x64")
        command = [sys.executable, str(SOURCE / "Code/Build/package_release.py"), "--release", "linux",
                   "--output-dir", str(self.output), "--revision", "a" * 40, "--repository", "kr4uzi/OpenBF2"]
        missing = subprocess.run(command, capture_output=True, text=True)
        self.assertNotEqual(missing.returncode, 0)
        self.assertIn("--packages-dir is required", missing.stderr)
        result = subprocess.run(command + ["--packages-dir", str(self.packages)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue((self.output / "openbf2-linux.zip").is_file())
        failed = subprocess.run(command[:3] + ["windows"] + command[4:] + ["--packages-dir", str(self.packages)],
                                capture_output=True, text=True)
        self.assertEqual(failed.returncode, 1)
        self.assertIn("a windows release needs every component", failed.stderr)

    def test_vc_redist_dir_command_line(self):
        # --vc-redist-dir defaults to VCToolsRedistDir (set by VsDevCmd); without either, packaging
        # a Windows platform fails before writing anything.
        build = self.root / "build-cli"
        for directory, names in PACKAGER.PACKAGES["windows-x64"].values():
            for name in names:
                (build / directory / name).parent.mkdir(parents=True, exist_ok=True)
                (build / directory / name).write_bytes(b"synthetic " + name.encode("ascii"))
        fake_openal_stage(build, "windows-x64")
        command = [sys.executable, str(SOURCE / "Code/Build/package_release.py"), "--platform", "windows-x64",
                   "--build-dir", str(build), "--output-dir", str(self.output), "--revision", "a" * 40,
                   "--repository", "kr4uzi/OpenBF2"]
        environment = {key: value for key, value in os.environ.items() if key.upper() != "VCTOOLSREDISTDIR"}
        missing = subprocess.run(command, capture_output=True, text=True, env=environment)
        self.assertEqual(missing.returncode, 1)
        self.assertIn("No Visual C++ redistributable folder", missing.stderr)
        self.assertFalse(self.output.exists())
        result = subprocess.run(command, capture_output=True, text=True,
                                env=dict(environment, VCToolsRedistDir=str(self.vc_redist) + os.sep))
        self.assertEqual(result.returncode, 0, result.stderr)
        with zipfile.ZipFile(self.output / "openbf2-windows-x64-client.zip") as archive:
            self.assertIn("openbf2-windows-x64-client/msvcp140_atomic_wait.dll", archive.namelist())
        explicit = subprocess.run(command + ["--vc-redist-dir", str(self.vc_redist)], capture_output=True,
                                  text=True, env=environment)
        self.assertEqual(explicit.returncode, 0, explicit.stderr)

    def test_macos_build_info(self):
        client = self.root / "client-universal"
        client.mkdir()
        for item in PACKAGER.MACOS_CLIENT_FILES:
            (client / item).write_bytes(b"universal " + item.encode("ascii"))
        stage = fake_openal_stage(self.root / "macos-build", "macos-universal", library_dir=client)
        info = (stage / "BUILD.txt").read_text()
        (client / "OpenAL-Soft-NOTICE.txt").write_text(PACKAGER.openal_notice(info, "64-bit", "macos"))
        (client / "licenses/OpenAL-Soft-patches").mkdir(parents=True)
        shutil.copyfile(stage / "COPYING", client / "licenses/OpenAL-Soft-COPYING.txt")
        shutil.copyfile(stage / "openal-soft-0.0.0.tar.bz2", client / "openal-soft-0.0.0.tar.bz2")
        for patch in stage.glob("*.patch"):
            shutil.copyfile(patch, client / PACKAGER.OPENAL_PATCH_DIR / patch.name)
        dmg = self.root / "openbf2-macos.dmg"
        dmg.write_bytes(b"synthetic disk image")
        for signing in ("developer-id", "adhoc"):
            with self.subTest(signing=signing):
                args = SimpleNamespace(client_dir=client, dmg=dmg, setup_repository="kr4uzi/openbf2-setup",
                                       setup_revision="c" * 40, macos_signing=signing, output_dir=self.output / signing,
                                       revision="a" * 40, repository="kr4uzi/OpenBF2")
                with contextlib.redirect_stdout(io.StringIO()):
                    PACKAGER.macos_build_info(args)
                metadata = json.loads((args.output_dir / "openbf2-macos.build-info.json").read_text())
                self.assertEqual(metadata["package"], "openbf2-macos")
                self.assertEqual(metadata["revision"], "a" * 40)
                self.assertEqual(metadata["setup_app"]["revision"], "c" * 40)
                self.assertEqual(metadata["macos_signing"], signing)
                self.assertEqual(metadata["notarized"], signing == "developer-id")
                self.assertEqual(metadata["stapled"], signing == "developer-id")
                self.assertEqual(metadata["disk_image"], {"file": "openbf2-macos.dmg",
                                                          "sha256": hashlib.sha256(dmg.read_bytes()).hexdigest()})
                self.assertEqual(metadata["runtime_files"], {
                    item: hashlib.sha256((client / item).read_bytes()).hexdigest()
                    for item in PACKAGER.MACOS_CLIENT_FILES})
        notice_path = client / "OpenAL-Soft-NOTICE.txt"
        original_notice = notice_path.read_bytes()
        for replacement in (b"", re.sub(rb"^Source changes:.*\n", b"", original_notice, flags=re.M),
                            re.sub(rb"^Source changes:.*\n", b"Source changes: none\n", original_notice, flags=re.M)):
            notice_path.write_bytes(replacement)
            with self.assertRaisesRegex(ValueError, "notice|NOTICE|patch set"):
                PACKAGER.macos_build_info(args)
        notice_path.write_bytes(original_notice)
        for path in [client / "openal-soft-0.0.0.tar.bz2"] + list((client / PACKAGER.OPENAL_PATCH_DIR).glob("*.patch")):
            original = path.read_bytes()
            path.unlink()
            with self.assertRaisesRegex(ValueError, "source tarball|missing"):
                PACKAGER.macos_build_info(args)
            path.write_bytes(b"tampered")
            with self.assertRaisesRegex(ValueError, "source tarball|SHA-256"):
                PACKAGER.macos_build_info(args)
            path.write_bytes(original)
        (client / "libaidll.dylib").unlink()
        with self.assertRaisesRegex(ValueError, "missing or empty"):
            PACKAGER.macos_build_info(args)


class OpenALSoftPinTests(unittest.TestCase):
    def test_universal_macos_notice_has_one_replacement_procedure(self):
        notices = [PACKAGER.openal_notice("Target platform: macos " + arch + "\n", "64-bit", "macos")
                   for arch in ("arm64", "x86_64")]
        notice = PACKAGER.universal_macos_openal_notice(notices)
        self.assertEqual(notice.count("codesign --force --deep --sign -"), 1)
        self.assertEqual(notice.count("Replacing it:"), 1)
        self.assertGreater(notice.index("Replacing it:"), notice.index("Target platform: macos x86_64"))
        self.assertEqual(notice.count("ask for microphone permission again"), 1)
        with self.assertRaisesRegex(ValueError, "same replacement procedure"):
            PACKAGER.universal_macos_openal_notice([notices[0], notices[1].replace("codesign", "other")])

    def test_compiler_record_matches_running_cmake(self):
        spec = importlib.util.spec_from_file_location("build_openal_soft", SOURCE / "Code/Build/build_openal_soft.py")
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as scratch:
            build = Path(scratch)
            for version, compiler in (("1.0", "Old"), ("3.31.7", "Clang")):
                record = build / "CMakeFiles" / version / "CMakeCXXCompiler.cmake"
                record.parent.mkdir(parents=True)
                record.write_text(f'set(CMAKE_CXX_COMPILER_ID "{compiler}")\nset(CMAKE_CXX_COMPILER_VERSION "17.0.0")\n')
            with mock.patch.object(module.subprocess, "check_output", return_value='{"version":{"string":"3.31.7"}}'):
                self.assertEqual(module.cmake_compiler(build), "Clang 17.0.0")

    def test_openal_soft_source_is_pinned(self):
        spec = importlib.util.spec_from_file_location("build_openal_soft", SOURCE / "Code/Build/build_openal_soft.py")
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        self.assertRegex(module.SHA256, r"^[0-9a-f]{64}$")
        self.assertTrue(module.URL.startswith("https://openal-soft.org/openal-releases/"))
        self.assertTrue(module.URL.endswith("/" + module.TARBALL))
        for option in ("-DLIBTYPE=SHARED", "-DALSOFT_EAX=ON", "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded",
                       "-DALSOFT_UTILS=OFF", "-DALSOFT_EXAMPLES=OFF", "-DALSOFT_TESTS=OFF"):
            self.assertIn(option, module.CMAKE_OPTIONS)
        for arch in ("x86", "x64"):
            self.assertIn("Source SHA-256: " + module.SHA256, module.build_info(arch))
            self.assertIn("MSVC " + arch, module.build_info(arch))
        # Every source patch exists, is recorded with its checksum (which the packager reads back),
        # keeps LF line endings for git apply, and dates its change (LGPL 2 section 2(b)).
        self.assertTrue(module.PATCHES)
        recorded = PACKAGER.openal_patches(module.build_info("x64"))
        self.assertEqual([name for name, _ in recorded], module.PATCHES)
        for name, digest in recorded:
            data = (module.PATCH_DIR / name).read_bytes()
            self.assertEqual(hashlib.sha256(data).hexdigest(), digest)
            self.assertNotIn(b"\r\n", data)
            self.assertRegex(data.decode("utf-8"), r"made \d{4}-\d{2}-\d{2}")
            self.assertIn(b"\n+++ b/", data)

    def test_native_openal_configuration(self):
        spec = importlib.util.spec_from_file_location("build_openal_soft", SOURCE / "Code/Build/build_openal_soft.py")
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        for platform in ("linux", "macos"):
            options = module.cmake_options(platform, "universal" if platform == "macos" else "x86_64")
            self.assertIn("-DALSOFT_EAX=ON", options)
            self.assertIn("-DALSOFT_ENABLE_MODULES=OFF", options)
            self.assertNotIn("-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded", options)
            if platform == "macos":
                for option in ("-DALSOFT_REQUIRE_COREAUDIO=ON", "-DALSOFT_BACKEND_COREAUDIO=ON",
                               "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64", "-DCMAKE_OSX_DEPLOYMENT_TARGET=11.0"):
                    self.assertIn(option, options)
                enabled = [x for x in options if x.startswith("-DALSOFT_BACKEND_") and x.endswith("=ON")]
                self.assertEqual(enabled, ["-DALSOFT_BACKEND_COREAUDIO=ON"])
            recorded = PACKAGER.openal_patches(module.build_info("x86_64", platform))
            self.assertEqual([name for name, _ in recorded], module.PATCHES)
            for name, digest in recorded:
                self.assertEqual(digest, hashlib.sha256((module.PATCH_DIR / name).read_bytes()).hexdigest())
            info = module.build_info("x86_64", platform, compiler="Clang 20.1.0")
            self.assertIn("Built with: Clang 20.1.0 x86_64", info)
            self.assertIn("Target platform: " + platform + " x86_64", info)


if __name__ == "__main__":
    unittest.main()
