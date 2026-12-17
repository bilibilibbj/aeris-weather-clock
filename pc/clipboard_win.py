"""把 PIL 图片写入 Windows 剪贴板（CF_DIB，无需第三方库）。"""

import ctypes
import struct
from ctypes import wintypes


def copy_image_to_clipboard(img) -> bool:
    """把 PIL.Image 复制到 Windows 剪贴板，成功返回 True。"""
    try:
        from PIL import Image  # noqa: F401
    except ImportError:
        return False

    rgb = img.convert("RGB")
    w, h = rgb.size

    # BITMAPINFOHEADER + 24 位像素（行按 4 字节对齐，自下而上，BGR 顺序）
    row_raw = rgb.tobytes("raw", "BGR")
    stride_src = w * 3
    stride_dst = ((w * 3 + 3) // 4) * 4
    pixel_size = stride_dst * h
    header = struct.pack(
        "<IiiHHIIiiII", 40, w, h, 1, 24, 0, pixel_size, 2835, 2835, 0, 0)
    buf = bytearray(len(header) + pixel_size)
    buf[0:len(header)] = header

    off = len(header)
    pad = b"\x00" * (stride_dst - stride_src)
    for y in range(h - 1, -1, -1):
        start = y * stride_src
        buf[off:off + stride_src] = row_raw[start:start + stride_src]
        off += stride_dst
        if pad:
            buf[off - len(pad):off] = pad

    user32 = ctypes.WinDLL("user32", use_last_error=True)
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)

    kernel32.GlobalAlloc.restype = wintypes.HGLOBAL
    kernel32.GlobalAlloc.argtypes = [wintypes.UINT, ctypes.c_size_t]
    kernel32.GlobalLock.restype = wintypes.LPVOID
    kernel32.GlobalLock.argtypes = [wintypes.HGLOBAL]
    kernel32.GlobalUnlock.argtypes = [wintypes.HGLOBAL]
    user32.OpenClipboard.argtypes = [wintypes.HWND]
    user32.SetClipboardData.restype = wintypes.HANDLE
    user32.SetClipboardData.argtypes = [wintypes.UINT, wintypes.HANDLE]

    GMEM_MOVEABLE = 0x0002
    CF_DIB = 8

    handle = kernel32.GlobalAlloc(GMEM_MOVEABLE, len(buf))
    if not handle:
        return False
    ptr = kernel32.GlobalLock(handle)
    if not ptr:
        kernel32.GlobalFree(handle)
        return False
    ctypes.memmove(ptr, bytes(buf), len(buf))
    kernel32.GlobalUnlock(handle)

    if not user32.OpenClipboard(None):
        kernel32.GlobalFree(handle)
        return False
    try:
        user32.EmptyClipboard()
        if not user32.SetClipboardData(CF_DIB, handle):
            kernel32.GlobalFree(handle)
            return False
        # 成功后所有权归系统，不能再 GlobalFree
    finally:
        user32.CloseClipboard()
    return True
