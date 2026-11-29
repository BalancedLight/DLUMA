using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using System.Reflection.Emit;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using HarmonyLib;

namespace Dluma.EditorTheme.Framework
{
    // The material list's two display-only passes share one root directory snapshot.
    // Stock lookups for nested paths, real files, edits, and uncertain roots stay intact.
    internal static class MaterialRefresh
    {
        private const string Owner = "dluma.editor.material-refresh";
        private static MethodInfo originalExists;
        private static Func<object, string> pathFor;
        private static Func<object, bool> existsFor;
        private static string root;
        private static volatile bool active;
        internal static string LastError;
        private static MethodInfo[] targets;

        [ThreadStatic] private static int depth;
        [ThreadStatic] private static RootSnapshot snapshot;
        [ThreadStatic] private static bool tried;

        internal static bool Install(Assembly assembly, string editorPath)
        {
            if (active) return true;
            var material = assembly.GetType("MEControl.TMaterialName", false);
            var list = assembly.GetType("MEControl.SceneMaterialsList", false);
            if (material == null || list == null) return false;
            const BindingFlags flags = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;
            originalExists = material.GetMethod("DoesSourceFileExist", flags, null, Type.EmptyTypes, null);
            var path = material.GetMethod("GetFSPath", flags, null, Type.EmptyTypes, null);
            var refresh = list.GetMethod("RefreshList", flags, null, Type.EmptyTypes, null);
            var status = list.GetMethod("UpdateListItemsStatus", flags, null, Type.EmptyTypes, null);
            if (originalExists == null || originalExists.ReturnType != typeof(bool)
                || path == null || path.ReturnType != typeof(string) || refresh == null || status == null
                || refresh.ReturnType != typeof(void) || status.ReturnType != typeof(void)) return false;
            root = Path.GetPathRoot(editorPath);
            if (!RootSnapshot.IsDriveRoot(root)) return false;
            pathFor = Getter<string>(material, path);
            existsFor = Getter<bool>(material, originalExists);
            targets = new[] { refresh, status };
            var owner = new Harmony(Owner);
            try
            {
                foreach (var target in targets)
                    owner.Patch(target, prefix: Patch("Enter"), transpiler: Patch("ReplaceExists"),
                        finalizer: Patch("Leave"));
                active = true;
                return true;
            }
            catch (Exception error)
            {
                LastError = error.GetBaseException().Message;
                foreach (var target in targets)
                    owner.Unpatch(target, HarmonyPatchType.All, Owner);
                return false;
            }
        }

        private static Func<object, T> Getter<T>(Type owner, MethodInfo method)
        {
            var getter = new DynamicMethod("DlumaMaterial_" + method.Name, typeof(T),
                new[] { typeof(object) }, owner, true);
            var il = getter.GetILGenerator();
            il.Emit(OpCodes.Ldarg_0);
            il.Emit(OpCodes.Castclass, owner);
            il.Emit(OpCodes.Call, method);
            il.Emit(OpCodes.Ret);
            return (Func<object, T>)getter.CreateDelegate(typeof(Func<object, T>));
        }

        private static HarmonyMethod Patch(string name)
        {
            return new HarmonyMethod(typeof(MaterialRefresh).GetMethod(name, BindingFlags.NonPublic | BindingFlags.Static));
        }

        private static IEnumerable<CodeInstruction> ReplaceExists(IEnumerable<CodeInstruction> instructions)
        {
            var result = new List<CodeInstruction>(instructions);
            CodeInstruction match = null;
            foreach (var ins in result)
            {
                if ((ins.opcode != OpCodes.Call && ins.opcode != OpCodes.Callvirt) || !originalExists.Equals(ins.operand)) continue;
                if (match != null) throw new InvalidOperationException("Ambiguous Material Editor exists call");
                match = ins;
            }
            if (match == null) throw new InvalidOperationException("Material Editor exists call not found");
            match.opcode = OpCodes.Call;
            match.operand = typeof(MaterialRefresh).GetMethod("ExistsInRefresh", BindingFlags.NonPublic | BindingFlags.Static);
            return result;
        }

        private static void Enter(out bool __state)
        {
            __state = true;
            ++depth;
        }

        private static void Leave(bool __state)
        {
            if (!__state || --depth != 0) return;
            if (snapshot != null) snapshot.Dispose();
            snapshot = null;
            tried = false;
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static bool ExistsInRefresh(object material)
        {
            if (active && depth > 0 && material != null)
            {
                var path = pathFor(material);
                int leafStart = RootSnapshot.LeafStart(root, path);
                if (leafStart >= 0)
                {
                    if (!tried)
                    {
                        tried = true;
                        snapshot = RootSnapshot.TryOpen(root);
                    }
                    if (snapshot != null && snapshot.DefinitelyMissing(path.Substring(leafStart)))
                        return false;
                }
            }
            return existsFor(material);
        }
    }

    internal sealed class RootSnapshot : IDisposable
    {
        private HashSet<string> known;
        private IntPtr watch;
        private int probesUntilCheck;

        private RootSnapshot(HashSet<string> known, IntPtr watch)
        {
            this.known = known;
            this.watch = watch;
        }

        internal static bool IsDriveRoot(string path)
        {
            return path != null && path.Length == 3 && char.ToUpperInvariant(path[0]) >= 'A'
                && char.ToUpperInvariant(path[0]) <= 'Z' && path[1] == ':' && path[2] == '\\';
        }

        internal static int LeafStart(string root, string path)
        {
            if (!IsDriveRoot(root) || string.IsNullOrEmpty(path) || !path.EndsWith(".dmt", StringComparison.OrdinalIgnoreCase))
                return -1;
            int start;
            if (path.StartsWith(root, StringComparison.OrdinalIgnoreCase))
                start = 3;
            else if (path.Length >= 5 && path.IndexOf(':') < 0)
            {
                // Drive-relative or plain names are eligible only if the actual resolved
                // candidate is on the same local root; no guessing about the Editor's CWD.
                string full;
                try { full = Path.GetFullPath(path); }
                catch (ArgumentException) { return -1; }
                catch (NotSupportedException) { return -1; }
                catch (IOException) { return -1; }
                catch (System.Security.SecurityException) { return -1; }
                start = path[0] == '\\' ? 1 : 0;
                if (full.Length != path.Length - start + 3
                    || !full.StartsWith(root, StringComparison.OrdinalIgnoreCase)
                    || string.CompareOrdinal(full, 3, path, start, path.Length - start) != 0)
                    return -1;
            }
            else return -1;
            if (path.Length - start < 5 || path.Length - start > 255) return -1;
            for (int i = start; i < path.Length - 4; ++i)
            {
                char ch = path[i];
                if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                    (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) return -1;
            }
            return start;
        }

        internal static RootSnapshot TryOpen(string root)
        {
            if (GetDriveType(root) != 3) return null; // fixed, local disks only
            IntPtr change = FindFirstChangeNotification(root, false, 3);
            if (change == new IntPtr(-1)) return null;
            bool transferred = false;
            try
            {
                var names = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                FindData data;
                IntPtr handle = FindFirstFile(root + "*", out data);
                if (handle == new IntPtr(-1)) return null;
                try
                {
                    do
                    {
                        names.Add(data.Name);
                        if (!string.IsNullOrEmpty(data.AlternateName)) names.Add(data.AlternateName);
                        if (names.Count > 8192) return null;
                    }
                    while (FindNextFile(handle, out data));
                    if (Marshal.GetLastWin32Error() != 18) return null; // ERROR_NO_MORE_FILES
                }
                finally { FindClose(handle); }
                if (WaitForSingleObject(change, 0) != 258) return null; // stable enumeration
                var result = new RootSnapshot(names, change);
                transferred = true;
                return result;
            }
            finally { if (!transferred) FindCloseChangeNotification(change); }
        }

        internal bool DefinitelyMissing(string name)
        {
            if (known == null) return false;
            // The snapshot is only for transient display metadata. Poll periodically to
            // avoid an OS call for every miss, and discard the snapshot on any change.
            if (probesUntilCheck-- == 0)
            {
                if (WaitForSingleObject(watch, 0) != 258) { Dispose(); return false; }
                probesUntilCheck = 63;
            }
            return !known.Contains(name);
        }

        public void Dispose()
        {
            if (known == null) return;
            known = null;
            FindCloseChangeNotification(watch);
            watch = IntPtr.Zero;
        }

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        private struct FindData
        {
            internal uint Attributes;
            internal System.Runtime.InteropServices.ComTypes.FILETIME Created, Accessed, Written;
            internal uint SizeHigh, SizeLow, Reserved0, Reserved1;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)] internal string Name;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 14)] internal string AlternateName;
        }

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, EntryPoint = "FindFirstFileW", ExactSpelling = true, SetLastError = true)]
        private static extern IntPtr FindFirstFile(string path, out FindData data);
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, EntryPoint = "FindNextFileW", ExactSpelling = true, SetLastError = true)]
        private static extern bool FindNextFile(IntPtr handle, out FindData data);
        [DllImport("kernel32.dll", ExactSpelling = true)]
        private static extern bool FindClose(IntPtr handle);
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, EntryPoint = "FindFirstChangeNotificationW", ExactSpelling = true)]
        private static extern IntPtr FindFirstChangeNotification(string path, bool subtree, uint filter);
        [DllImport("kernel32.dll", ExactSpelling = true)]
        private static extern bool FindCloseChangeNotification(IntPtr handle);
        [DllImport("kernel32.dll", ExactSpelling = true)]
        private static extern uint WaitForSingleObject(IntPtr handle, uint milliseconds);
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, EntryPoint = "GetDriveTypeW", ExactSpelling = true)]
        private static extern uint GetDriveType(string root);
    }
}
