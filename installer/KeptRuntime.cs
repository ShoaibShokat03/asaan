using System;
using System.IO;
using System.Text.RegularExpressions;

// `asaan run` keeps what gcc made of the runtime in %LOCALAPPDATA%\Asaan\runtime, how much memory a program
// needs in Asaan\memory, and which tests passed in Asaan\tests. Uninstall removes that,
// and only the files that Asaan itself makes there.
public static class KeptRuntime
{
    public static void Remove(string localFolder)
    {
        if (string.IsNullOrEmpty(localFolder) || !Path.IsPathRooted(localFolder)) return;
        string top = Path.Combine(localFolder, "Asaan"), kept = Path.Combine(top, "runtime");
        try
        {
            if (!Directory.Exists(top) || IsLink(top)) return;
            foreach (string name in new[] { "memory", "tests" })
            {
                string small = Path.Combine(top, name);
                if (!Directory.Exists(small) || IsLink(small)) continue;
                foreach (string file in Directory.GetFiles(small)) if (Regex.IsMatch(Path.GetFileName(file), "^[0-9a-f]{16}$")) File.Delete(file);
                RemoveEmpty(small);
            }
            if (!Directory.Exists(kept)) RemoveEmpty(top);
            if (!Directory.Exists(kept) || IsLink(kept)) return;
            foreach (string folder in Directory.GetDirectories(kept))
            {
                if (!Regex.IsMatch(Path.GetFileName(folder), "^[0-9a-f]{16}(-[0-9]+)?$") || IsLink(folder)) continue;
                File.Delete(Path.Combine(folder, "runtime.h.gch"));
                File.Delete(Path.Combine(folder, "runtime.o"));
                File.Delete(Path.Combine(folder, "runtime.h"));
                RemoveEmpty(folder);
            }
            RemoveEmpty(kept);
            RemoveEmpty(top);
        }
        catch (IOException) { } // a program is being made now. These files do no harm
        catch (UnauthorizedAccessException) { }
    }

    static bool IsLink(string folder) { return (File.GetAttributes(folder) & FileAttributes.ReparsePoint) != 0; }
    static void RemoveEmpty(string folder) { if (Directory.GetFileSystemEntries(folder).Length == 0) Directory.Delete(folder); }
}
