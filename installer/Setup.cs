// AsaanSetup.exe: installs, updates, repairs and removes Asaan for the current Windows user.
// It never needs administrator rights. Written for the C# 5 compiler that comes with Windows.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Net;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: AssemblyTitle("Asaan Setup")]
[assembly: AssemblyProduct("Asaan")]
[assembly: AssemblyVersion(Config.Version)]
[assembly: AssemblyFileVersion(Config.Version)]

// A problem that can be shown to the user as it is.
class SetupError : Exception { public SetupError(string message) : base(message) { } }

static class Installation
{
    const string UninstallKey = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\Asaan";
    const string FileList = "installed-files.txt";
    const string HashList = "installed-hashes.txt"; // a line for each file: its SHA-256, a space and its name
    public static readonly string Self = Assembly.GetExecutingAssembly().Location;

    public static string DefaultFolder()
    {
        using (RegistryKey key = Registry.CurrentUser.OpenSubKey(UninstallKey))
        {
            string saved = key == null ? null : key.GetValue("InstallLocation") as string;
            if (!string.IsNullOrEmpty(saved) && IsAsaan(saved)) return saved;
        }
        return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), @"Programs\Asaan");
    }

    public static bool IsAsaan(string folder) { return File.Exists(Path.Combine(folder, FileList)); }

    public static Version InstalledVersion(string folder)
    {
        try { return IsAsaan(folder) ? new Version(File.ReadAllLines(Path.Combine(folder, "version.txt"))[0].Trim()) : null; }
        catch (Exception) { return new Version(0, 0); } // damaged: Repair can fix it
    }

    public static Version ThisVersion { get { return new Version(Config.Version); } }

    // ---------- Install, update and repair (all three are the same work) ----------

    public static void Install(string folder, Action<int, string> progress)
    {
        folder = Path.GetFullPath(folder).TrimEnd('\\');
        if (Directory.Exists(folder) && !IsAsaan(folder) && Directory.GetFileSystemEntries(folder).Length > 0)
            throw new SetupError("This folder already has other files in it, so nothing was changed:\n" + folder);
        if (IsAsaan(folder)) CheckNotRunning(folder);

        string fresh = folder + ".new", old = folder + ".old";
        // Finish or undo a setup that was cut off, for example by a power failure.
        if (Directory.Exists(old) && !Directory.Exists(folder)) Retry(delegate { Directory.Move(old, folder); });
        RemoveOwnFolder(fresh);
        RemoveOwnFolder(old);

        try
        {
            progress(5, "Unpacking files...");
            Unpack(fresh, progress);
            progress(80, "Checking the new files...");
            TryNewVersion(fresh);
        }
        catch (Exception)
        {
            try { RemoveOwnFolder(fresh); } catch (Exception) { }
            throw;
        }

        progress(90, "Putting the files in place...");
        bool replaced = Directory.Exists(folder);
        if (replaced)
        {
            // Files that you added yourself are kept.
            if (IsAsaan(folder)) KeepOtherFiles(folder, fresh);
            Retry(delegate { Directory.Move(folder, old); });
        }
        try { Retry(delegate { Directory.Move(fresh, folder); }); }
        catch (Exception)
        {
            if (replaced && !Directory.Exists(folder)) Directory.Move(old, folder);
            throw;
        }

        progress(95, "Adding Asaan to Windows...");
        WindowsPath.Add(folder);
        AddToWindows(folder);
        try { RemoveOwnFolder(old); } catch (Exception) { } // tried again next time
        progress(100, "Asaan " + Config.Version + " is ready.");
    }

    static void Unpack(string target, Action<int, string> progress)
    {
        Directory.CreateDirectory(target);
        List<string> files = new List<string>();
        byte[] packed;
        using (Stream data = Assembly.GetExecutingAssembly().GetManifestResourceStream("payload.bin"))
        using (BinaryReader reader = new BinaryReader(data)) packed = reader.ReadBytes((int)data.Length);
        using (MemoryStream all = new MemoryStream(Small.Unpack(packed)))
        using (ZipArchive zip = new ZipArchive(all, ZipArchiveMode.Read))
        {
            int done = 0;
            foreach (ZipArchiveEntry entry in zip.Entries)
            {
                string name = entry.FullName.Replace('/', '\\');
                if (!name.EndsWith("\\"))
                {
                    string path = Inside(target, name);
                    Directory.CreateDirectory(Path.GetDirectoryName(path));
                    entry.ExtractToFile(path);
                    files.Add(name);
                }
                done++;
                progress(5 + 75 * done / zip.Entries.Count, "Unpacking files...");
            }
        }
        File.Copy(Self, Path.Combine(target, "AsaanSetup.exe"));
        File.WriteAllText(Path.Combine(target, "version.txt"), Config.Version + "\r\n");
        files.Add("AsaanSetup.exe");
        files.Add("version.txt");
        WriteLists(target, files);
    }

    static string Inside(string folder, string name)
    {
        string path = Path.GetFullPath(Path.Combine(folder, name));
        if (!path.StartsWith(folder + "\\", StringComparison.OrdinalIgnoreCase)) throw new SetupError("The setup file is damaged.");
        return path;
    }

    // Runs a real program before the old version is replaced.
    static void TryNewVersion(string folder)
    {
        string test = Path.Combine(folder, "setup-test.an");
        File.WriteAllText(test, "fn main() { print(\"works {20 + 22}\") }\n");
        try
        {
            ProcessStartInfo info = new ProcessStartInfo(Path.Combine(folder, "asaan.exe"), "run \"" + test + "\"");
            info.UseShellExecute = false;
            info.CreateNoWindow = true;
            info.RedirectStandardOutput = info.RedirectStandardError = true;
            info.EnvironmentVariables.Remove("ASAAN_CC");
            using (Process p = Process.Start(info))
            {
                StringBuilder errors = new StringBuilder(), output = new StringBuilder();
                p.OutputDataReceived += delegate(object s, DataReceivedEventArgs e) { if (e.Data != null) output.Append(e.Data); };
                p.ErrorDataReceived += delegate(object s, DataReceivedEventArgs e) { if (e.Data != null) errors.AppendLine(e.Data); };
                p.BeginOutputReadLine();
                p.BeginErrorReadLine();
                if (!p.WaitForExit(120000)) { p.Kill(); throw new SetupError("Asaan did not start in time, so nothing was changed."); }
                p.WaitForExit();
                if (p.ExitCode != 0 || output.ToString() != "works 42")
                    throw new SetupError("Asaan does not work on this PC, so nothing was changed.\n" + errors);
            }
        }
        finally { File.Delete(test); }
    }

    static HashSet<string> ReadList(string folder)
    {
        return new HashSet<string>(File.ReadAllLines(Path.Combine(folder, FileList)), StringComparer.OrdinalIgnoreCase);
    }

    static void WriteLists(string folder, List<string> files)
    {
        List<string> hashes = new List<string>();
        foreach (string name in files) hashes.Add(HashOf(Path.Combine(folder, name)) + " " + name);
        File.WriteAllLines(Path.Combine(folder, HashList), hashes.ToArray());
        files.Add(HashList);
        files.Add(FileList);
        File.WriteAllLines(Path.Combine(folder, FileList), files.ToArray());
    }

    static string HashOf(string path)
    {
        using (SHA256 sha = SHA256.Create())
        using (Stream data = File.OpenRead(path)) return HashText(sha.ComputeHash(data));
    }

    static string HashText(byte[] hash) { return BitConverter.ToString(hash).Replace("-", ""); }

    // What each file was when it was installed. Empty for an Asaan from before this list existed.
    static Dictionary<string, string> ReadHashes(string folder)
    {
        Dictionary<string, string> hashes = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        string list = Path.Combine(folder, HashList);
        if (File.Exists(list))
            foreach (string line in File.ReadAllLines(list))
                if (line.Length > 65 && line[64] == ' ') hashes[line.Substring(65)] = line.Substring(0, 64);
        return hashes;
    }

    // The files that people try out and change.
    static bool CanBeChanged(string name)
    {
        return name.StartsWith("samples\\", StringComparison.OrdinalIgnoreCase) || name.StartsWith("docs\\", StringComparison.OrdinalIgnoreCase);
    }

    // samples\01-hello.an becomes samples\01-hello.old.an, or 01-hello.old2.an when that name is taken in one of the folders.
    static string FreeName(string name, string folder, string other)
    {
        string start = Path.Combine(Path.GetDirectoryName(name), Path.GetFileNameWithoutExtension(name)) + ".old", ending = Path.GetExtension(name);
        for (int i = 1; ; i++)
        {
            string free = start + (i == 1 ? "" : i.ToString()) + ending, a = Path.Combine(folder, free), b = Path.Combine(other, free);
            if (!File.Exists(a) && !Directory.Exists(a) && !File.Exists(b) && !Directory.Exists(b)) return free;
        }
    }

    // Copies your own files, and the samples and docs that you changed, to the new version.
    static void KeepOtherFiles(string from, string to)
    {
        HashSet<string> ours = ReadList(from);
        Dictionary<string, string> hashes = ReadHashes(from);
        foreach (string path in Directory.GetFiles(from, "*", SearchOption.AllDirectories))
        {
            string name = path.Substring(from.Length + 1), copy = Path.Combine(to, name), installed;
            if (ours.Contains(name))
            {
                if (!CanBeChanged(name)) continue;
                if (hashes.TryGetValue(name, out installed) && installed == HashOf(path)) continue;
            }
            if (File.Exists(copy))
            {
                if (HashOf(copy) == HashOf(path)) continue;
                copy = Path.Combine(to, FreeName(name, to, from));
            }
            Directory.CreateDirectory(Path.GetDirectoryName(copy));
            File.Copy(path, copy);
        }
    }

    // The samples and docs inside this setup file, to compare with an Asaan that has no list of hashes.
    static Dictionary<string, string> ShippedHashes()
    {
        Dictionary<string, string> hashes = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        byte[] packed;
        using (Stream data = Assembly.GetExecutingAssembly().GetManifestResourceStream("payload.bin"))
        using (BinaryReader reader = new BinaryReader(data)) packed = reader.ReadBytes((int)data.Length);
        using (SHA256 sha = SHA256.Create())
        using (MemoryStream all = new MemoryStream(Small.Unpack(packed)))
        using (ZipArchive zip = new ZipArchive(all, ZipArchiveMode.Read))
            foreach (ZipArchiveEntry entry in zip.Entries)
            {
                string name = entry.FullName.Replace('/', '\\');
                if (name.EndsWith("\\") || !CanBeChanged(name)) continue;
                using (Stream data = entry.Open()) hashes[name] = HashText(sha.ComputeHash(data));
            }
        return hashes;
    }

    // For uninstall: gives a changed sample or doc another name, so that it is not removed with the others.
    static void KeepChangedFiles(string folder)
    {
        Dictionary<string, string> hashes = File.Exists(Path.Combine(folder, HashList)) ? ReadHashes(folder) : ShippedHashes();
        foreach (string name in ReadList(folder))
        {
            if (!CanBeChanged(name)) continue;
            string path = Inside(folder, name), installed;
            if (!File.Exists(path) || (hashes.TryGetValue(name, out installed) && installed == HashOf(path))) continue;
            string kept = Path.Combine(folder, FreeName(name, folder, folder));
            Retry(delegate { File.Move(path, kept); });
        }
    }

    static void CheckNotRunning(string folder)
    {
        foreach (string name in ReadList(folder))
        {
            string path = Path.Combine(folder, name);
            if (!name.EndsWith(".exe", StringComparison.OrdinalIgnoreCase) || !File.Exists(path)) continue;
            try { Retry(delegate { using (File.Open(path, FileMode.Open, FileAccess.ReadWrite, FileShare.None)) { } }); }
            catch (IOException) { throw new SetupError("Asaan is being used right now, so nothing was changed.\nClose it and try again. File in use: " + name); }
        }
    }

    // Windows or an antivirus can hold a new file for a moment.
    static void Retry(Action work)
    {
        for (int i = 0; ; i++)
        {
            try { work(); return; }
            catch (IOException) { if (i == 12) throw; }
            catch (UnauthorizedAccessException) { if (i == 12) throw; }
            Thread.Sleep(250);
        }
    }

    // Only for our own ".new" and ".old" work folders.
    static void RemoveOwnFolder(string folder)
    {
        if (!Directory.Exists(folder)) return;
        if (!File.Exists(Path.Combine(folder, "asaan.exe")) && Directory.GetFiles(folder, "*", SearchOption.AllDirectories).Length > 0)
            throw new SetupError("Setup needs this folder name, but it has other files in it:\n" + folder);
        Retry(delegate { if (Directory.Exists(folder)) Directory.Delete(folder, true); });
    }

    // ---------- Uninstall ----------

    // The files in the folder that did not come from the setup: your own ones, and samples and docs that you changed.
    public static int CountOwnFiles(string folder)
    {
        HashSet<string> ours = ReadList(folder);
        Dictionary<string, string> hashes = File.Exists(Path.Combine(folder, HashList)) ? ReadHashes(folder) : ShippedHashes();
        int count = 0;
        foreach (string path in FilesIn(folder))
        {
            string name = path.Substring(folder.Length + 1), installed;
            if (!ours.Contains(name)) count++;
            else if (CanBeChanged(name) && !(hashes.TryGetValue(name, out installed) && installed == HashOf(path))) count++;
        }
        return count;
    }

    static bool IsLink(string path) { return (File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0; }

    // Does not go into links, because they lead to folders that are not a part of this one.
    static List<string> FilesIn(string folder)
    {
        List<string> files = new List<string>(Directory.GetFiles(folder));
        foreach (string inner in Directory.GetDirectories(folder)) if (!IsLink(inner)) files.AddRange(FilesIn(inner));
        return files;
    }

    // Removes a folder with all that is in it. Of a link only the link itself, never what it leads to.
    static void RemoveAll(string folder)
    {
        foreach (string path in Directory.GetFiles(folder))
            Retry(delegate { if (!IsLink(path)) File.SetAttributes(path, FileAttributes.Normal); File.Delete(path); });
        foreach (string inner in Directory.GetDirectories(folder))
            if (IsLink(inner)) Directory.Delete(inner); else RemoveAll(inner);
        Retry(delegate { Directory.Delete(folder); });
    }

    // everything: also your own files in the folder, and what Asaan keeps in %LOCALAPPDATA%\Asaan.
    public static void Uninstall(string folder, bool everything, Action<int, string> progress)
    {
        folder = Path.GetFullPath(folder).TrimEnd('\\');
        if (!IsAsaan(folder)) throw new SetupError("Asaan is not installed in this folder:\n" + folder);
        CheckNotRunning(folder);
        if (everything)
        {
            if (IsLink(folder)) throw new SetupError("This folder is a link, so its files were not deleted:\n" + folder);
            foreach (string path in FilesIn(folder))
            {
                if (!path.EndsWith(".exe", StringComparison.OrdinalIgnoreCase)) continue;
                // Windows says that a program runs only when we ask to write in it.
                if (!IsLink(path)) File.SetAttributes(path, FileAttributes.Normal);
                try { using (File.Open(path, FileMode.Open, FileAccess.ReadWrite, FileShare.None)) { } }
                catch (Exception e)
                {
                    if (!(e is IOException || e is UnauthorizedAccessException)) throw;
                    throw new SetupError("A program in the folder is being used, so nothing was changed.\nClose it and try again: " + path);
                }
            }
        }
        else KeepChangedFiles(folder);
        List<string> files = new List<string>(ReadList(folder));
        int done = 0;
        foreach (string name in files)
        {
            if (name.Length > 0 && !name.Equals(FileList, StringComparison.OrdinalIgnoreCase))
            {
                string path = Inside(folder, name);
                Retry(delegate { File.Delete(path); });
            }
            progress(90 * ++done / files.Count, "Removing files...");
        }
        progress(95, "Removing Asaan from Windows...");
        WindowsPath.Remove(folder);
        RemoveFromWindows(folder);
        File.Delete(Path.Combine(folder, FileList));
        string local = Environment.GetEnvironmentVariable("LOCALAPPDATA");
        if (everything)
        {
            string data = string.IsNullOrEmpty(local) || !Path.IsPathRooted(local) ? null : Path.Combine(local, "Asaan"), at = folder;
            try
            {
                RemoveAll(folder);
                at = data;
                if (data != null && Directory.Exists(data) && !IsLink(data)) RemoveAll(data);
            }
            catch (Exception e)
            {
                if (!(e is IOException || e is UnauthorizedAccessException)) throw;
                throw new SetupError("Asaan was removed, but a file is being used, so this folder is still there. You can delete it yourself:\n" + at);
            }
            progress(100, "Asaan and all its files were removed.");
            return;
        }
        RemoveEmptyFolders(folder);
        KeptRuntime.Remove(local);
        progress(100, Directory.Exists(folder) ? "Asaan was removed. Your own files were kept in " + folder : "Asaan was removed.");
    }

    static void RemoveEmptyFolders(string folder)
    {
        if (!Directory.Exists(folder)) return;
        foreach (string inner in Directory.GetDirectories(folder)) RemoveEmptyFolders(inner);
        if (Directory.GetFileSystemEntries(folder).Length == 0)
            try { Directory.Delete(folder); } catch (IOException) { }
    }

    // ---------- Start menu, Windows settings, and .an files ----------

    static string ShortcutPath() { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), "Asaan.lnk"); }

    static void AddToWindows(string folder)
    {
        string setup = Path.Combine(folder, "AsaanSetup.exe"), asaan = Path.Combine(folder, "asaan.exe");
        using (RegistryKey key = Registry.CurrentUser.CreateSubKey(UninstallKey))
        {
            key.SetValue("DisplayName", "Asaan");
            key.SetValue("DisplayVersion", Config.Version);
            key.SetValue("DisplayIcon", setup);
            key.SetValue("Publisher", "Asaan");
            key.SetValue("InstallLocation", folder);
            key.SetValue("UninstallString", "\"" + setup + "\" /uninstall");
            key.SetValue("QuietUninstallString", "\"" + setup + "\" /uninstall /quiet");
            key.SetValue("ModifyPath", "\"" + setup + "\"");
            key.SetValue("NoRepair", 1);
            long size = 0;
            foreach (string f in Directory.GetFiles(folder, "*", SearchOption.AllDirectories)) size += new FileInfo(f).Length;
            key.SetValue("EstimatedSize", (int)(size / 1024));
        }
        using (RegistryKey type = Registry.CurrentUser.CreateSubKey(@"Software\Classes\Asaan.File"))
        {
            type.SetValue("", "Asaan program");
            using (RegistryKey k = type.CreateSubKey("DefaultIcon")) k.SetValue("", "\"" + asaan + "\",1"); // its second icon
            using (RegistryKey k = type.CreateSubKey(@"shell")) k.SetValue("", "open");
            using (RegistryKey k = type.CreateSubKey(@"shell\open\command")) k.SetValue("", "\"" + Path.Combine(Environment.SystemDirectory, "notepad.exe") + "\" \"%1\"");
            using (RegistryKey k = type.CreateSubKey(@"shell\run")) k.SetValue("", "Run with Asaan");
            using (RegistryKey k = type.CreateSubKey(@"shell\run\command")) k.SetValue("", "\"" + asaan + "\" run \"%1\" --wait");
        }
        using (RegistryKey ending = Registry.CurrentUser.CreateSubKey(@"Software\Classes\.an"))
            if (string.IsNullOrEmpty(ending.GetValue("") as string)) ending.SetValue("", "Asaan.File");
        SHChangeNotify(0x08000000, 0, IntPtr.Zero, IntPtr.Zero);

        Type shellType = Type.GetTypeFromProgID("WScript.Shell");
        object shell = Activator.CreateInstance(shellType);
        object link = shellType.InvokeMember("CreateShortcut", BindingFlags.InvokeMethod, null, shell, new object[] { ShortcutPath() });
        Type linkType = link.GetType();
        linkType.InvokeMember("TargetPath", BindingFlags.SetProperty, null, link, new object[] { setup });
        linkType.InvokeMember("Description", BindingFlags.SetProperty, null, link, new object[] { "Update, repair or remove Asaan" });
        linkType.InvokeMember("Save", BindingFlags.InvokeMethod, null, link, null);
    }

    static void RemoveFromWindows(string folder)
    {
        File.Delete(ShortcutPath());
        Registry.CurrentUser.DeleteSubKeyTree(@"Software\Classes\Asaan.File", false);
        bool empty = false;
        using (RegistryKey ending = Registry.CurrentUser.OpenSubKey(@"Software\Classes\.an", true))
            if (ending != null && (ending.GetValue("") as string) == "Asaan.File")
            {
                ending.DeleteValue("", false);
                empty = ending.ValueCount == 0 && ending.SubKeyCount == 0;
            }
        if (empty) Registry.CurrentUser.DeleteSubKey(@"Software\Classes\.an", false);
        SHChangeNotify(0x08000000, 0, IntPtr.Zero, IntPtr.Zero);
        Registry.CurrentUser.DeleteSubKeyTree(UninstallKey, false);
    }

    [DllImport("shell32.dll")]
    static extern void SHChangeNotify(int what, uint flags, IntPtr a, IntPtr b);
}

// The user's PATH, so `asaan` works in every new terminal.
static class WindowsPath
{
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    static extern IntPtr SendMessageTimeout(IntPtr window, uint message, UIntPtr w, string l, uint flags, uint timeout, out UIntPtr result);

    static bool Same(string a, string b)
    {
        return a.Trim().Trim('"').TrimEnd('\\').Equals(b.TrimEnd('\\'), StringComparison.OrdinalIgnoreCase);
    }

    public static void Add(string folder)
    {
        Change(delegate(string path)
        {
            foreach (string part in path.Split(';')) if (Same(part, folder)) return path;
            return path.Length == 0 ? folder : path.TrimEnd(';') + ";" + folder;
        });
    }

    public static void Remove(string folder)
    {
        Change(delegate(string path)
        {
            List<string> keep = new List<string>();
            bool found = false;
            foreach (string part in path.Split(';')) if (Same(part, folder)) found = true; else keep.Add(part);
            return found ? string.Join(";", keep.ToArray()) : path;
        });
    }

    static void Change(Func<string, string> edit)
    {
        using (RegistryKey key = Registry.CurrentUser.CreateSubKey("Environment"))
        {
            // Read without filling in %NAMES%, so the user's own text is kept exactly.
            object value = key.GetValue("Path", null, RegistryValueOptions.DoNotExpandEnvironmentNames);
            if (value != null && !(value is string)) throw new SetupError("The PATH setting of this Windows user is not normal text, so it was not changed.");
            string old = (string)value ?? "", now = edit(old);
            if (now == old) return;
            RegistryValueKind kind = value == null ? RegistryValueKind.ExpandString : key.GetValueKind("Path");
            if (now.Length == 0) key.DeleteValue("Path", false); else key.SetValue("Path", now, kind);
        }
        UIntPtr result;
        SendMessageTimeout((IntPtr)0xffff, 0x1A, UIntPtr.Zero, "Environment", 2, 3000, out result);
    }
}

// Finds a newer version online. Every step must be right, or nothing is run:
// the update file must be signed with the project's key, and the setup file must match it.
static class Updates
{
    public class Found { public Version Version; public string Url, Hash; }

    public static bool Online { get { return Config.UpdateAddress.Length > 0 && Config.UpdateKey.Length > 0; } }

    static byte[] Download(string address, int limit, string file, Action<int, string> progress)
    {
        Uri uri = new Uri(address);
        CheckAddress(uri);
        ServicePointManager.SecurityProtocol = SecurityProtocolType.Tls12;
        HttpWebRequest request = (HttpWebRequest)WebRequest.Create(uri);
        request.UserAgent = "AsaanSetup";
        request.Timeout = request.ReadWriteTimeout = 30000;
        using (WebResponse response = request.GetResponse())
        using (Stream input = response.GetResponseStream())
        using (Stream output = file == null ? (Stream)new MemoryStream() : new FileStream(file, FileMode.CreateNew))
        {
            CheckAddress(response.ResponseUri);
            byte[] part = new byte[65536];
            long total = 0;
            for (int n; (n = input.Read(part, 0, part.Length)) > 0; )
            {
                total += n;
                if (total > limit) throw new SetupError("The update is larger than expected, so it was not used.");
                output.Write(part, 0, n);
                if (progress != null && response.ContentLength > 0) progress((int)Math.Min(99, 100 * total / response.ContentLength), "Downloading the update...");
            }
            return file == null ? ((MemoryStream)output).ToArray() : null;
        }
    }

    static void CheckAddress(Uri uri)
    {
        bool ok = uri.Scheme == "https";
#if TESTING
        ok = ok || uri.IsLoopback;
#endif
        if (!ok) throw new SetupError("Updates are only allowed from a safe https address.");
    }

    // Returns null when this is already the newest version.
    public static Found Check(Version installed)
    {
        byte[] info = Download(Config.UpdateAddress, 65536, null, null);
        byte[] signature;
        try { signature = Convert.FromBase64String(Encoding.ASCII.GetString(Download(Config.UpdateAddress + ".sig", 65536, null, null)).Trim()); }
        catch (FormatException) { signature = new byte[0]; }
        using (RSACryptoServiceProvider rsa = new RSACryptoServiceProvider())
        {
            rsa.PersistKeyInCsp = false;
            rsa.FromXmlString(Config.UpdateKey);
            if (!rsa.VerifyData(info, "SHA256", signature)) throw new SetupError("The update is not signed by the Asaan project, so it was not used.");
        }
        Dictionary<string, string> values = new Dictionary<string, string>();
        foreach (string line in Encoding.UTF8.GetString(info).Split('\n'))
        {
            int at = line.IndexOf('=');
            if (at > 0) values[line.Substring(0, at).Trim()] = line.Substring(at + 1).Trim();
        }
        Found found = new Found();
        string version;
        if (!values.TryGetValue("version", out version) || !Version.TryParse(version, out found.Version) ||
            !values.TryGetValue("url", out found.Url) || !values.TryGetValue("sha256", out found.Hash) || found.Hash.Length != 64)
            throw new SetupError("The update information is not complete.");
        return found.Version > installed ? found : null;
    }

    public static string DownloadSetup(Found found, Action<int, string> progress)
    {
        string folder = Path.Combine(Path.GetTempPath(), "AsaanUpdate-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(folder);
        string file = Path.Combine(folder, "AsaanSetup.exe");
        try
        {
            Download(found.Url, 500000000, file, progress);
            using (SHA256 sha = SHA256.Create())
            using (Stream s = File.OpenRead(file))
                if (!BitConverter.ToString(sha.ComputeHash(s)).Replace("-", "").Equals(found.Hash, StringComparison.OrdinalIgnoreCase))
                    throw new SetupError("The downloaded update is damaged, so it was not used.");
            return file;
        }
        catch (Exception) { File.Delete(file); Directory.Delete(folder); throw; }
    }

    public static Version VersionOfSetup(string file)
    {
        FileVersionInfo info = FileVersionInfo.GetVersionInfo(file);
        Version version;
        if (info.ProductName != "Asaan" || !Version.TryParse(info.FileVersion, out version)) throw new SetupError("This is not an Asaan setup file.");
        return version;
    }
}

class SetupWindow : Form
{
    readonly string folder;
    readonly Label status = new Label(), version = new Label();
    readonly ProgressBar bar = new ProgressBar();
    readonly Button first = new Button(), second = new Button(), third = new Button(), finish = new Button();

    public SetupWindow(string folder)
    {
        this.folder = folder;
        Text = "Asaan Setup";
        AutoScaleDimensions = new SizeF(96, 96);
        AutoScaleMode = AutoScaleMode.Dpi;
        ClientSize = new Size(500, 330);
        FormBorderStyle = FormBorderStyle.FixedSingle;
        MaximizeBox = false;
        StartPosition = FormStartPosition.CenterScreen;
        BackColor = Color.White;
        Font = new Font("Segoe UI", 10);
        try { Icon = Icon.ExtractAssociatedIcon(Installation.Self); } catch (Exception) { }

        Panel top = new Panel();
        top.SetBounds(0, 0, 500, 96);
        top.BackColor = Color.FromArgb(15, 110, 92);
        Label title = new Label();
        title.Text = "Asaan";
        title.Font = new Font("Segoe UI Semibold", 22);
        title.ForeColor = Color.White;
        title.SetBounds(24, 12, 450, 44);
        Label line = new Label();
        line.Text = "The easy programming language";
        line.ForeColor = Color.FromArgb(214, 240, 233);
        line.SetBounds(27, 58, 450, 26);
        top.Controls.Add(title);
        top.Controls.Add(line);

        version.SetBounds(26, 116, 448, 26);
        status.SetBounds(26, 144, 448, 72);
        bar.SetBounds(28, 224, 444, 14);
        bar.Visible = false;
        Button[] buttons = { first, second, third };
        for (int i = 0; i < 3; i++)
        {
            buttons[i].SetBounds(28 + i * 152, 262, 140, 40);
            buttons[i].FlatStyle = FlatStyle.System;
            Controls.Add(buttons[i]);
        }
        finish.SetBounds(332, 262, 140, 40);
        finish.FlatStyle = FlatStyle.System;
        finish.Text = "&Finish";
        finish.Visible = false;
        finish.Click += delegate { Close(); };
        Controls.Add(finish);
        Controls.AddRange(new Control[] { top, version, status, bar });
        first.Click += delegate { if (Installed == null) StartInstall(); else StartUpdate(); };
        second.Click += delegate { if (Installed == null) Close(); else StartInstall(); };
        third.Click += delegate { StartUninstall(); };
        FormClosing += delegate(object s, FormClosingEventArgs e) { if (bar.Visible) e.Cancel = true; };
        ShowState(null);
    }

    Version Installed { get { return Installation.InstalledVersion(folder); } }

    void ShowState(string message)
    {
        Version now = Installed, mine = Installation.ThisVersion;
        bar.Visible = false;
        first.Enabled = second.Enabled = third.Enabled = true;
        third.Visible = now != null;
        if (now == null)
        {
            version.Text = "Version " + mine;
            first.Text = "&Install";
            second.Text = "&Close";
            status.Text = message ?? "Asaan will be installed only for you. No administrator password is needed.\nFolder: " + folder;
        }
        else
        {
            version.Text = "Installed version: " + now;
            first.Text = "&Update";
            second.Text = mine > now ? "&Install " + mine : "&Repair";
            second.Enabled = mine >= now;
            third.Text = "U&ninstall";
            status.Text = message ?? "To start, open a new terminal and type: asaan\nOr right-click an .an file and choose \"Run with Asaan\".";
        }
        AcceptButton = first;
    }

    // The last page: what was done, and one button that closes the window.
    public void ShowFinished(string what, string more)
    {
        first.Visible = second.Visible = third.Visible = bar.Visible = false;
        version.Text = what;
        status.Text = more;
        finish.Visible = true;
        AcceptButton = finish;
        finish.Focus();
    }

    // Runs slow work away from the window, so the window never freezes.
    void Work(Action<Action<int, string>> work, Action<string> after)
    {
        first.Enabled = second.Enabled = third.Enabled = false;
        bar.Value = 0;
        bar.Visible = true;
        string last = "";
        Action<int, string> progress = delegate(int percent, string text)
        {
            last = text;
            BeginInvoke((Action)delegate { bar.Value = Math.Max(0, Math.Min(100, percent)); status.Text = text; });
        };
        Thread thread = new Thread((ThreadStart)delegate
        {
            string error = null;
            try { work(progress); }
            catch (Exception e) { error = Program.Explain(e); }
            BeginInvoke((Action)delegate
            {
                ShowState(error == null ? last : null);
                if (error != null) MessageBox.Show(this, error, "Asaan Setup", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                else if (after != null) after(last);
            });
        });
        thread.IsBackground = false;
        thread.Start();
    }

    void StartInstall()
    {
        Version before = Installed;
        Work(delegate(Action<int, string> p) { Installation.Install(folder, p); }, delegate { ShowInstalled(before); });
    }

    public void ShowInstalled(Version before)
    {
        Version mine = Installation.ThisVersion;
        ShowFinished("Asaan " + mine + (before == null ? " is installed." : before == mine ? " is repaired." : " is installed. Before, you had " + (before.Major + before.Minor == 0 ? "a damaged one." : before + ".")),
            "To start, open a new terminal and type: asaan\nOr right-click an .an file and choose \"Run with Asaan\".");
    }

    // Yes: delete everything. No: keep the own files. Cancel: do nothing.
    public static Form AskUninstall(string folder, int own)
    {
        Form ask = new Form();
        ask.Text = "Asaan Setup";
        ask.AutoScaleDimensions = new SizeF(96, 96);
        ask.AutoScaleMode = AutoScaleMode.Dpi;
        ask.ClientSize = new Size(500, 230);
        ask.FormBorderStyle = FormBorderStyle.FixedDialog;
        ask.MaximizeBox = ask.MinimizeBox = ask.ShowInTaskbar = false;
        ask.StartPosition = FormStartPosition.CenterParent;
        ask.BackColor = Color.White;
        ask.Font = new Font("Segoe UI", 10);
        Label text = new Label();
        text.SetBounds(26, 20, 448, 140);
        text.Text = "Remove Asaan from this PC?\n\n" + (own == 0 ? "" : own == 1 ? "1 file in the Asaan folder was made or changed by you.\n" : own + " files in the Asaan folder were made or changed by you.\n") +
            "\"Delete everything\" deletes the whole folder, and this cannot be undone:\n" + folder + "\n\nPrograms in other folders are not touched.";
        ask.Controls.Add(text);
        string[] names = { "&Delete everything", "&Keep my files", "&Cancel" };
        DialogResult[] answers = { DialogResult.Yes, DialogResult.No, DialogResult.Cancel };
        for (int i = 0; i < 3; i++)
        {
            Button b = new Button();
            b.SetBounds(28 + i * 152, 172, 140, 40);
            b.FlatStyle = FlatStyle.System;
            b.Text = names[i];
            b.DialogResult = answers[i];
            ask.Controls.Add(b);
            if (i == 2) { ask.CancelButton = ask.AcceptButton = b; ask.ActiveControl = b; }
        }
        return ask;
    }

    public void StartUninstall()
    {
        if (Installed == null) return;
        DialogResult answer;
        try { using (Form ask = AskUninstall(folder, Installation.CountOwnFiles(folder))) answer = ask.ShowDialog(this); }
        catch (Exception e) { MessageBox.Show(this, Program.Explain(e), "Asaan Setup", MessageBoxButtons.OK, MessageBoxIcon.Warning); return; }
        if (answer != DialogResult.Yes && answer != DialogResult.No) return;
        Work(delegate(Action<int, string> p) { Installation.Uninstall(folder, answer == DialogResult.Yes, p); }, delegate(string done) { ShowFinished("Asaan is removed.", done); });
    }

    void StartUpdate()
    {
        Version now = Installed;
        if (!Updates.Online) { UpdateFromFile(now); return; }
        Updates.Found found = null;
        Work(delegate(Action<int, string> p)
        {
            p(10, "Looking for a newer version...");
            found = Updates.Check(now);
            p(100, found == null ? "You already have the newest version." : "Version " + found.Version + " is available.");
        }, delegate
        {
            if (found == null || MessageBox.Show(this, "Version " + found.Version + " is available. Update now?", "Asaan Setup", MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes) return;
            string file = null;
            Work(delegate(Action<int, string> p) { file = Updates.DownloadSetup(found, p); p(100, "Starting the update..."); }, delegate { RunUpdate(file); });
        });
    }

    void UpdateFromFile(Version now)
    {
        if (MessageBox.Show(this, "Online updates are not switched on yet.\n\nDo you have a newer AsaanSetup.exe file? Press OK to choose it.", "Asaan Setup", MessageBoxButtons.OKCancel, MessageBoxIcon.Information) != DialogResult.OK) return;
        using (OpenFileDialog dialog = new OpenFileDialog())
        {
            dialog.Filter = "Asaan setup|*.exe";
            if (dialog.ShowDialog(this) != DialogResult.OK) return;
            try
            {
                Version offered = Updates.VersionOfSetup(dialog.FileName);
                if (offered <= now) MessageBox.Show(this, "That file has version " + offered + ". You already have " + now + ".", "Asaan Setup");
                else RunUpdate(dialog.FileName);
            }
            catch (Exception e) { MessageBox.Show(this, Program.Explain(e), "Asaan Setup", MessageBoxButtons.OK, MessageBoxIcon.Warning); }
        }
    }

    // The newer setup does the work, because it holds the newer files.
    void RunUpdate(string file)
    {
        try
        {
            Process.Start(new ProcessStartInfo(file, "/update \"/dir:" + folder + "\" /parent:" + Process.GetCurrentProcess().Id) { UseShellExecute = false });
            Close();
        }
        catch (Exception e) { MessageBox.Show(this, Program.Explain(e), "Asaan Setup", MessageBoxButtons.OK, MessageBoxIcon.Warning); }
    }

    public void InstallNow() { Shown += delegate { StartInstall(); }; }
    public void UninstallNow() { Shown += delegate { StartUninstall(); }; }
}

static class Program
{
    static readonly string LogFile = Path.Combine(Path.GetTempPath(), "asaan-setup.log");

    public static string Explain(Exception e)
    {
        try { File.AppendAllText(LogFile, DateTime.Now.ToString("s") + " " + e + "\r\n"); } catch (Exception) { }
        if (e is SetupError) return e.Message;
        if (e is WebException) return "The update could not be downloaded. Check your internet connection and try again.";
        return "Setup could not finish.\n" + e.Message + "\n\nDetails are in " + LogFile;
    }

    [STAThread]
    static int Main(string[] args)
    {
        bool quiet = false, uninstall = false, update = false, install = false, check = false, everything = false;
        string folder = null, picture = null;
        int parent = 0;
        foreach (string arg in args)
        {
            if (arg == "/quiet") quiet = true;
            else if (arg == "/uninstall") uninstall = true;
            else if (arg == "/everything") everything = true; // with /uninstall /quiet: also your own files in the folder
            else if (arg == "/update") update = true;
            else if (arg == "/install") install = true;
            else if (arg == "/check-update") check = true;
            else if (arg.StartsWith("/dir:")) folder = arg.Substring(5);
            else if (arg.StartsWith("/parent:")) int.TryParse(arg.Substring(8), out parent);
#if TESTING
            else if (arg.StartsWith("/picture:")) picture = arg.Substring(9);
#endif
            else return 2;
        }
        if (parent != 0) try { Process.GetProcessById(parent).WaitForExit(30000); } catch (ArgumentException) { }
        folder = Path.GetFullPath(folder ?? Installation.DefaultFolder()).TrimEnd('\\');

        // A running program cannot be replaced or deleted. So when setup runs from the
        // installed folder, it continues from a copy in the temporary folder.
        if (picture == null && Installation.Self.StartsWith(folder + "\\", StringComparison.OrdinalIgnoreCase))
        {
            string temp = Path.Combine(Path.GetTempPath(), "AsaanSetup-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(temp);
            string copy = Path.Combine(temp, "AsaanSetup.exe");
            File.Copy(Installation.Self, copy);
            string all = "\"/dir:" + folder + "\" /parent:" + Process.GetCurrentProcess().Id;
            foreach (string arg in args) if (!arg.StartsWith("/dir:") && !arg.StartsWith("/parent:")) all += " " + arg;
            Process.Start(new ProcessStartInfo(copy, all) { UseShellExecute = false, WorkingDirectory = Path.GetTempPath() });
            return 0;
        }

        bool alone;
        using (Mutex one = new Mutex(true, "AsaanSetup-one-at-a-time", out alone))
        {
            if (!alone)
            {
                if (!quiet) MessageBox.Show("Asaan Setup is already open.", "Asaan Setup");
                return 1;
            }
            int result = 0;
            if (quiet)
            {
                try
                {
                    Action<int, string> silent = delegate { };
                    if (uninstall) Installation.Uninstall(folder, everything, silent);
                    else if (check)
                    {
                        if (!Updates.Online) throw new SetupError("Online updates are not switched on yet.");
                        Updates.Found found = Updates.Check(Installation.InstalledVersion(folder) ?? new Version(0, 0));
                        if (found != null)
                        {
                            string file = Updates.DownloadSetup(found, silent);
                            using (Process p = Process.Start(new ProcessStartInfo(file, "/update /quiet /parent:" + Process.GetCurrentProcess().Id + " \"/dir:" + folder + "\"") { UseShellExecute = false })) { }
                        }
                    }
                    else
                    {
                        Version now = Installation.InstalledVersion(folder);
                        if (now != null && now > Installation.ThisVersion) throw new SetupError("A newer version is already installed.");
                        Installation.Install(folder, silent);
                    }
                }
                catch (Exception e) { Console.Error.WriteLine(Explain(e)); result = 1; }
            }
            else
            {
                Application.EnableVisualStyles();
                Application.SetCompatibleTextRenderingDefault(false);
                SetupWindow window = new SetupWindow(folder);
#if TESTING
                if (picture != null)
                {
                    window.Show();
                    Application.DoEvents();
                    using (Bitmap image = new Bitmap(window.Width, window.Height))
                    {
                        window.DrawToBitmap(image, new Rectangle(Point.Empty, window.Size));
                        image.Save(picture);
                    }
                    return 0;
                }
#endif
                if (install || update) window.InstallNow();
                if (uninstall) window.UninstallNow();
                Application.Run(window);
            }
            RemoveTemporaryCopy();
            return result;
        }
    }

    // Deletes the copy made above (or a downloaded update) after this program closes.
    static void RemoveTemporaryCopy()
    {
        string folder = Path.GetDirectoryName(Installation.Self), name = Path.GetFileName(folder), id = name.Substring(name.IndexOf('-') + 1);
        Guid guid;
        bool ours = (name.StartsWith("AsaanSetup-") || name.StartsWith("AsaanUpdate-")) && Guid.TryParseExact(id, "N", out guid) &&
                    folder.StartsWith(Path.GetFullPath(Path.GetTempPath()), StringComparison.OrdinalIgnoreCase);
        if (!ours || folder.IndexOfAny(new char[] { '%', '^', '&', '"' }) >= 0) return;
        try
        {
            ProcessStartInfo info = new ProcessStartInfo(Path.Combine(Environment.SystemDirectory, "cmd.exe"),
                "/d /c ping -n 4 127.0.0.1 >nul & del /q \"" + Installation.Self + "\" & rmdir \"" + folder + "\"");
            info.UseShellExecute = false;
            info.CreateNoWindow = true;
            info.WorkingDirectory = Path.GetTempPath();
            Process.Start(info);
        }
        catch (Exception) { }
    }
}
