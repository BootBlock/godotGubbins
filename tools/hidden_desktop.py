#!/usr/bin/env python3
"""Runs a program on a Windows desktop of its own, which no screen shows. Its windows, and those of every program that it
starts, open there: nobody sees one, and none takes the keyboard from the person at the computer.
"""

from __future__ import annotations

import ctypes
import msvcrt
import os
import subprocess
import tempfile
from ctypes import wintypes

import time_limit

GENERIC_ALL = 0x10000000
STARTF_USESTDHANDLES = 0x100
CREATE_UNICODE_ENVIRONMENT = 0x400
WAIT_TIMEOUT = 0x102


class StartupInfo(ctypes.Structure):
    _fields_ = [("cb", wintypes.DWORD), ("lpReserved", wintypes.LPWSTR), ("lpDesktop", wintypes.LPWSTR), ("lpTitle", wintypes.LPWSTR),
                *((name, wintypes.DWORD) for name in ("dwX", "dwY", "dwXSize", "dwYSize", "dwXCountChars", "dwYCountChars", "dwFillAttribute", "dwFlags")),
                ("wShowWindow", wintypes.WORD), ("cbReserved2", wintypes.WORD), ("lpReserved2", ctypes.c_void_p),
                ("hStdInput", wintypes.HANDLE), ("hStdOutput", wintypes.HANDLE), ("hStdError", wintypes.HANDLE)]


class ProcessInformation(ctypes.Structure):
    _fields_ = [("hProcess", wintypes.HANDLE), ("hThread", wintypes.HANDLE), ("dwProcessId", wintypes.DWORD), ("dwThreadId", wintypes.DWORD)]


def run(command: list[str], limit_s: float) -> tuple[int | None, str]:
    """The exit code and the output of `command`, whose games end themselves after `limit_s` seconds (see time_limit.py). The code
    is None where it still runs after that."""
    user = ctypes.WinDLL("user32", use_last_error=True)
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    user.CreateDesktopW.restype = wintypes.HANDLE
    user.CreateDesktopW.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR, ctypes.c_void_p, wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p]
    user.CloseDesktop.argtypes = [wintypes.HANDLE]
    kernel.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
    kernel.GetExitCodeProcess.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.DWORD)]
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    name = f"hidden-{os.getpid()}"
    desktop = user.CreateDesktopW(name, None, None, 0, GENERIC_ALL, None)
    if not desktop:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        with tempfile.TemporaryFile() as output, open(os.devnull, "rb") as nothing:
            handles = [msvcrt.get_osfhandle(file.fileno()) for file in (nothing, output)]
            for handle in handles:
                os.set_handle_inheritable(handle, True)
            start = StartupInfo(cb=ctypes.sizeof(StartupInfo), lpDesktop=name, dwFlags=STARTF_USESTDHANDLES,
                                hStdInput=handles[0], hStdOutput=handles[1], hStdError=handles[1])
            process = ProcessInformation()
            environment = ctypes.create_unicode_buffer("".join(f"{name}={value}\0" for name, value in time_limit.environment(limit_s).items()))
            line = ctypes.create_unicode_buffer(subprocess.list2cmdline(command))
            if not kernel.CreateProcessW(None, line, None, None, True, time_limit.CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, environment, None,
                                         ctypes.byref(start), ctypes.byref(process)):
                raise ctypes.WinError(ctypes.get_last_error())
            try:
                code = wintypes.DWORD()
                ended = kernel.WaitForSingleObject(process.hProcess, int((limit_s + time_limit.MARGIN_S) * 1000)) != WAIT_TIMEOUT
                kernel.GetExitCodeProcess(process.hProcess, ctypes.byref(code))
            finally:
                kernel.CloseHandle(process.hThread)
                kernel.CloseHandle(process.hProcess)
            output.seek(0)
            text = output.read().decode("utf-8", errors="replace")
            return (code.value, text) if ended else (None, text + time_limit.still_runs(process.dwProcessId, limit_s))
    finally:
        user.CloseDesktop(desktop)
