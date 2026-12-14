using System;
using System.IO;
using System.Diagnostics;
using System.Reflection;
using System.Runtime.CompilerServices;
using Dluma.EditorTheme.Framework;
namespace MEControl
{
    public sealed class TMaterialName
    {
        public static int StockChecks;
        private readonly string path;
        public TMaterialName(string path) { this.path = path; }
        public string GetFSPath() { return path; }
        [MethodImpl(MethodImplOptions.NoInlining)]
        public bool DoesSourceFileExist() { ++StockChecks; return File.Exists(path); }
    }
    public sealed class SceneMaterialsList
    {
        public TMaterialName[] Items;
        public int Existing;
        public bool Throw;
        [MethodImpl(MethodImplOptions.NoInlining)]
        public void RefreshList()
        {
            foreach (var item in Items) if (item.DoesSourceFileExist()) ++Existing;
            UpdateListItemsStatus();
        }
        [MethodImpl(MethodImplOptions.NoInlining)]
        public void UpdateListItemsStatus()
        {
            foreach (var item in Items) if (item.DoesSourceFileExist()) ++Existing;
            if (Throw) throw new InvalidOperationException("fixture error");
        }
    }
    public static class Test
    {
        public static int Main(string[] args)
        {
            if (args.Length == 1)
            {
                var stock = Assembly.LoadFrom(args[0]);
                bool installed = MaterialRefresh.Install(stock, args[0]);
                Console.WriteLine("Stock patch installed: " + installed + " " + MaterialRefresh.LastError);
                return installed ? 0 : 2;
            }
            string root = Path.GetPathRoot(Path.GetTempPath());
            string real = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N") + ".dmt");
            File.WriteAllText(real, "fixture");
            if (RootSnapshot.LeafStart(root, Path.Combine(root, "foo.dmt")) != 3
                || RootSnapshot.LeafStart(root, real) >= 0 || RootSnapshot.LeafStart(root, root + "sub\\foo.dmt") >= 0
                || RootSnapshot.LeafStart(root, root + "foo.dmt:stream") >= 0) return 9;
            var list = new SceneMaterialsList
            {
                Items = new[] { new TMaterialName(Path.Combine(root, Guid.NewGuid().ToString("N") + ".dmt")),
                    new TMaterialName(real) }
            };
            try
            {
                list.RefreshList();
                if (TMaterialName.StockChecks != 4 || list.Existing != 2) return 3;
                if (!MaterialRefresh.Install(Assembly.GetExecutingAssembly(), real))
                {
                    Console.WriteLine(MaterialRefresh.LastError);
                    return 4;
                }
                list.Throw = true;
                try { list.RefreshList(); return 5; }
                catch (InvalidOperationException ex) { if (ex.Message != "fixture error") return 6; }
                if (TMaterialName.StockChecks != 6 || list.Existing != 4)
                {
                    Console.WriteLine("Actual: " + TMaterialName.StockChecks + " / " + list.Existing);
                    return 7;
                }
                if (list.Items[0].DoesSourceFileExist() || TMaterialName.StockChecks != 7) return 8;
                list.Throw = false;
                list.Items = new TMaterialName[20735];
                string stem = Guid.NewGuid().ToString("N");
                for (int i = 0; i < list.Items.Length; ++i)
                    list.Items[i] = new TMaterialName(Path.Combine(root, stem + "_" + i + ".dmt"));
                int before = TMaterialName.StockChecks;
                var time = Stopwatch.StartNew();
                list.RefreshList();
                if (TMaterialName.StockChecks != before || list.Existing != 4) return 10;
                Console.WriteLine("41,470 missing-file checks handled without stock probes in " + time.ElapsedMilliseconds + " ms.");
                Console.WriteLine("Material refresh fixture passed; real nested assets and exception behavior preserved.");
                return 0;
            }
            finally { File.Delete(real); }
        }
    }
}
