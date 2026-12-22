// Makes data smaller with the strong compression that is part of Windows 8 and newer.
// Used by build-installer.ps1 to pack, and by the setup to unpack.
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;

public static class Small
{
    const int Lzms = 5, BlockSize = 1, TooSmall = 122;

    [DllImport("cabinet.dll", SetLastError = true)] static extern bool CreateCompressor(int kind, IntPtr memory, out IntPtr handle);
    [DllImport("cabinet.dll", SetLastError = true)] static extern bool SetCompressorInformation(IntPtr handle, int what, ref int value, IntPtr size);
    [DllImport("cabinet.dll", SetLastError = true)] static extern bool Compress(IntPtr handle, byte[] from, IntPtr length, byte[] to, IntPtr room, out IntPtr size);
    [DllImport("cabinet.dll")] static extern bool CloseCompressor(IntPtr handle);
    [DllImport("cabinet.dll", SetLastError = true)] static extern bool CreateDecompressor(int kind, IntPtr memory, out IntPtr handle);
    [DllImport("cabinet.dll", SetLastError = true)] static extern bool Decompress(IntPtr handle, byte[] from, IntPtr length, byte[] to, IntPtr room, out IntPtr size);
    [DllImport("cabinet.dll")] static extern bool CloseDecompressor(IntPtr handle);

    static void Check(bool ok) { if (!ok) throw new Win32Exception(Marshal.GetLastWin32Error()); }

    public static byte[] Pack(byte[] data)
    {
        IntPtr handle, size;
        int block = 64 << 20;
        Check(CreateCompressor(Lzms, IntPtr.Zero, out handle));
        try
        {
            Check(SetCompressorInformation(handle, BlockSize, ref block, (IntPtr)4));
            byte[] room = new byte[data.Length + 65536];
            Check(Compress(handle, data, (IntPtr)data.Length, room, (IntPtr)room.Length, out size));
            Array.Resize(ref room, (int)size);
            return room;
        }
        finally { CloseCompressor(handle); }
    }

    public static byte[] Unpack(byte[] data)
    {
        IntPtr handle, size;
        Check(CreateDecompressor(Lzms, IntPtr.Zero, out handle));
        try
        {
            // The first call only tells how much room is needed.
            if (!Decompress(handle, data, (IntPtr)data.Length, null, IntPtr.Zero, out size) && Marshal.GetLastWin32Error() != TooSmall) Check(false);
            if ((long)size > 1L << 30) throw new InvalidOperationException("The packed data is too big");
            byte[] result = new byte[(int)size];
            Check(Decompress(handle, data, (IntPtr)data.Length, result, (IntPtr)result.Length, out size));
            if ((long)size != result.Length) throw new InvalidOperationException("The packed data is damaged");
            return result;
        }
        finally { CloseDecompressor(handle); }
    }
}
