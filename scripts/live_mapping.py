"""Read a shared-memory publication that a running BLVR process already owns.

Python's own mmap creates a missing name instead of failing. A reader that asked
before the game started would then own the channel, read-only, and leave the game
unable to publish a picture to the headset.
"""
from contextlib import contextmanager
import ctypes

FILE_MAP_READ = 4


class NotPublished(RuntimeError):
    pass


def _kernel():
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.OpenFileMappingW.argtypes = [ctypes.c_ulong, ctypes.c_int, ctypes.c_wchar_p]
    kernel.OpenFileMappingW.restype = ctypes.c_void_p
    kernel.MapViewOfFile.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_ulong, ctypes.c_ulong, ctypes.c_size_t]
    kernel.MapViewOfFile.restype = ctypes.c_void_p
    kernel.UnmapViewOfFile.argtypes = [ctypes.c_void_p]
    kernel.CloseHandle.argtypes = [ctypes.c_void_p]
    return kernel


@contextmanager
def live_mapping(name, size):
    """Yield the live bytes. A slice is a copy; struct.unpack_from reads in place."""
    kernel = _kernel()
    handle = kernel.OpenFileMappingW(FILE_MAP_READ, False, name)
    if not handle:
        raise NotPublished(f"No live publication: {name}")
    try:
        address = kernel.MapViewOfFile(handle, FILE_MAP_READ, 0, 0, size)
        if not address:
            raise NotPublished(f"Publication is smaller than expected: {name}")
        try:
            yield (ctypes.c_char * size).from_address(address)
        finally:
            kernel.UnmapViewOfFile(address)
    finally:
        kernel.CloseHandle(handle)
