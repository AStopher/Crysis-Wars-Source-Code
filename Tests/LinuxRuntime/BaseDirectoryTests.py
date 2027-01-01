"""Check the Linux launcher directory ABI using the built SDK libraries.

On native Linux, run from the repository root:
    LD_LIBRARY_PATH=/absolute/path/to/game/libs python3 Tests/LinuxRuntime/BaseDirectoryTests.py

The library search path must contain libCryLinuxRuntime.so, CryGame.so and their
dependencies. The tests run in temporary directories and do not start the game.
"""
import ctypes as c
import errno
import os
from pathlib import Path
import subprocess
import sys
import tempfile

def child(label):
    with tempfile.TemporaryDirectory(prefix="CrySDKBase.") as td:
        root = Path(td)
        initial = root if label == "root" else root / label
        initial.mkdir(exist_ok=True)
        os.chdir(initial)
        expected = root if label.lower() in ("bin32", "bin64") else initial
        expected_bytes = os.fsencode(expected)

        runtime = c.CDLL("libCryLinuxRuntime.so", mode=os.RTLD_LOCAL | os.RTLD_NOW, use_errno=True)
        assert Path.cwd() == initial, "module import changed cwd"
        base = c.c_char_p.in_dll(runtime, "fopenwrapper_basedir")
        capacity = c.c_size_t.in_dll(runtime, "fopenwrapper_basedir_maxsize").value
        assert capacity >= len(expected_bytes) + 1
        assert base.value == expected_bytes, (base.value, expected_bytes)
        enter = runtime.CryLinuxEnterGameDirectory
        enter.restype = c.c_bool
        enter.argtypes = []

        game = c.CDLL("CryGame.so", mode=os.RTLD_LOCAL | os.RTLD_NOW)
        getdir = getattr(game, "_Z19GetCurrentDirectoryjPc")
        getdir.argtypes = [c.c_uint32, c.c_void_p]
        getdir.restype = c.c_uint32
        required = len(expected_bytes) + 1
        assert getdir(0, None) == required
        buf = c.create_string_buffer(b"sentinel", max(required, 9))
        assert getdir(required - 1, buf) == required
        assert buf.value == b"sentinel"
        for _ in range(2):
            assert getdir(required, buf) == required - 1
            assert buf.value == expected_bytes
            assert base.value == expected_bytes, "query mutated shared state"

        assert enter() and Path.cwd() == expected
        assert enter() and Path.cwd() == expected
        (expected / "assets").mkdir()
        opener = game.WrappedFopen
        opener.argtypes = [c.c_char_p, c.c_char_p]
        opener.restype = c.c_void_p
        closer = game.WrappedFclose
        closer.argtypes = [c.c_void_p]
        closer.restype = c.c_int
        stream = opener(b"ASSETS\\FILE.TXT", b"wb")
        assert stream and closer(stream) == 0
        assert (expected / "assets/file.txt").is_file()
        stream = opener(expected_bytes + b"/assets\\file.txt", b"rb")
        assert stream and closer(stream) == 0
        assert not opener(b"n" * capacity, b"wb")
        original = c.c_void_p.in_dll(runtime, "fopenwrapper_basedir").value
        ptr = c.c_void_p.in_dll(runtime, "fopenwrapper_basedir")
        try:
            missing = c.create_string_buffer(os.fsencode(root / "does-not-exist"))
            ptr.value = c.addressof(missing)
            assert not enter() and c.get_errno() == errno.ENOENT
            assert Path.cwd() == expected
            host = root / "HostOverride"
            host.mkdir()
            replacement = c.create_string_buffer(os.fsencode(host))
            ptr.value = c.addressof(replacement)
            assert enter() and Path.cwd() == host
        finally:
            ptr.value = original
            os.chdir("/")
    print("PASS", label, flush=True)

if __name__ == "__main__":
    cases = ("root", "Bin32", "bIn64", "Bin64Backup")
    if len(sys.argv) == 2 and sys.argv[1] in cases:
        child(sys.argv[1])
    elif len(sys.argv) == 1:
        for case in cases:
            subprocess.run([sys.executable, os.path.abspath(__file__), case], check=True)
    else:
        raise SystemExit(__doc__)
