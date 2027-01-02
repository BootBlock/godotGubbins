#!/usr/bin/env python3
"""The arguments that make Godot draw on the processor, with the software renderer of Direct3D 12 in Windows. A check of a
picture then needs no graphics card, and every computer draws the same.
"""

from __future__ import annotations

import ctypes
import uuid
from ctypes import wintypes

#: What the engine prints in place of the name of a card.
NAME = "Microsoft Basic Render Driver"
FACTORY_6 = "c1b6694f-ff09-44a9-b03c-77900a0a1d17"
ADAPTER_1 = "29038f61-3839-4626-91fd-086879011a05"
# The places of the methods in the interfaces of DXGI.
RELEASE = 2
GET_DESCRIPTION = 10
ENUMERATE_BY_PREFERENCE = 29
HIGH_PERFORMANCE = 2
IS_SOFTWARE = 2


class Description(ctypes.Structure):
    """DXGI_ADAPTER_DESC1."""
    _fields_ = [("description", wintypes.WCHAR * 128), ("ids", wintypes.UINT * 4), ("memory", ctypes.c_size_t * 3),
                ("luid", wintypes.DWORD * 2), ("flags", wintypes.UINT)]


def _method(instance: ctypes.c_void_p, place: int, *types: object):
    table = ctypes.cast(ctypes.cast(instance, ctypes.POINTER(ctypes.c_void_p))[0], ctypes.POINTER(ctypes.c_void_p))
    return ctypes.WINFUNCTYPE(ctypes.c_long, ctypes.c_void_p, *types)(table[place])


def _id(text: str) -> ctypes.Array:
    return ctypes.create_string_buffer(uuid.UUID(text).bytes_le, 16)


def _adapters() -> list[Description]:
    """The adapters in the order of the engine (RenderingContextDriverD3D12), which is another one than that of DXGI's list."""
    factory = ctypes.c_void_p()
    if ctypes.WinDLL("dxgi").CreateDXGIFactory1(_id(FACTORY_6), ctypes.byref(factory)) != 0:
        raise OSError("DXGI gave no factory.")
    enumerate_next = _method(factory, ENUMERATE_BY_PREFERENCE, wintypes.UINT, ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p)
    found = []
    adapter = ctypes.c_void_p()
    while enumerate_next(factory, len(found), HIGH_PERFORMANCE, _id(ADAPTER_1), ctypes.byref(adapter)) == 0:
        description = Description()
        _method(adapter, GET_DESCRIPTION, ctypes.c_void_p)(adapter, ctypes.byref(description))
        _method(adapter, RELEASE)(adapter)
        found.append(description)
    _method(factory, RELEASE)(factory)
    return found


def arguments() -> list[str]:
    """The engine's arguments. It takes another card where the number is wrong, so look for `NAME` in its output too."""
    for index, adapter in enumerate(_adapters()):
        if adapter.flags & IS_SOFTWARE:
            return ["--rendering-driver", "d3d12", "--gpu-index", str(index)]
    raise OSError("This Windows has no software renderer.")
