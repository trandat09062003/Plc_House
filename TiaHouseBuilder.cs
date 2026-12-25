using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using Siemens.Engineering;
using Siemens.Engineering.Compiler;
using Siemens.Engineering.HW;
using Siemens.Engineering.HW.Features;
using Siemens.Engineering.SW;
using Siemens.Engineering.SW.Blocks;

class Program
{
    static readonly string PublicApiDir = @"C:\Program Files\Siemens\Automation\Portal V16\PublicAPI\V16";
    static readonly string BinDir = @"C:\Program Files\Siemens\Automation\Portal V16\Bin";
    [ThreadStatic]
    static HashSet<string> _resolving;

    [STAThread]
    static int Main(string[] args)
    {
        AppDomain.CurrentDomain.AssemblyResolve += OnAssemblyResolve;
        return Run();
    }

    static Assembly OnAssemblyResolve(object sender, ResolveEventArgs args)
    {
        var simpleName = new AssemblyName(args.Name).Name;
        if (simpleName.EndsWith(".resources", StringComparison.OrdinalIgnoreCase))
            return null;
        if (_resolving == null) _resolving = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        if (_resolving.Contains(simpleName)) return null;
        _resolving.Add(simpleName);
        try
        {
            foreach (var dir in new[] { PublicApiDir, BinDir })
            {
                var path = Path.Combine(dir, simpleName + ".dll");
                if (File.Exists(path)) return Assembly.LoadFrom(path);
            }
            return null;
        }
        finally { _resolving.Remove(simpleName); }
    }

    static void TryGen(PlcSoftware sw, string tmpDir, string fileName, string content)
    {
        string p = Path.Combine(tmpDir, fileName);
        File.WriteAllText(p, content.Replace("\r\n", "\n").Replace("\n", "\r\n"));
        Console.WriteLine("  -> Import " + fileName + "...");
        Console.Out.Flush();
        try
        {
            var src = sw.ExternalSourceGroup.ExternalSources.CreateFromFile(fileName, p);
            src.GenerateBlocksFromSource();
            Console.WriteLine("     [OK] " + fileName);
        }
        catch (Exception ex)
        {
            Console.WriteLine("     [ERR] " + fileName + ": " + ex.Message);
        }
    }

    static int Run()
    {
        string projRoot = Environment.CurrentDirectory;
        if (!File.Exists(Path.Combine(projRoot, "plc_s7_1200_house.scl")))
            projRoot = @"C:\Users\Public\Documents\Altium\08052026\PLC_House";
        foreach (var d in Directory.GetDirectories(projRoot, "House_PLC_Ready*"))
        {
            try { Directory.Delete(d, true); } catch { }
        }

        string projName = "House_PLC_Ready";
        string tmpDir = Path.Combine(Path.GetTempPath(), "plc_house_tmp");
        Directory.CreateDirectory(tmpDir);

        string sclAll = File.ReadAllText(Path.Combine(projRoot, "plc_s7_1200_house.scl"));
        int fbIdx = sclAll.IndexOf("FUNCTION_BLOCK \"FB_Greenhouse_Control\"");
        string fbOnly = sclAll.Substring(fbIdx);

        string dbModVar =
            "DATA_BLOCK \"DB_Modbus_House\"\r\n" +
            "{ S7_Optimized_Access := 'FALSE' }\r\n" +
            "VERSION : 0.1\r\n" +
            "NON_RETAIN\r\n" +
            "   VAR\r\n" +
            "      HR : Array[0..19] of Word;\r\n" +
            "   END_VAR\r\n" +
            "BEGIN\r\n" +
            "END_DATA_BLOCK\r\n";

        string dbModStruct =
            "DATA_BLOCK \"DB_Modbus_House\"\r\n" +
            "{ S7_Optimized_Access := 'FALSE' }\r\n" +
            "VERSION : 0.1\r\n" +
            "NON_RETAIN\r\n" +
            "   STRUCT\r\n" +
            "      HR : Array[0..19] of Word;\r\n" +
            "   END_STRUCT;\r\n" +
            "BEGIN\r\n" +
            "END_DATA_BLOCK\r\n";

        string dbConnStruct =
            "DATA_BLOCK \"DB_MB_Conn\"\r\n" +
            "{ S7_Optimized_Access := 'TRUE' }\r\n" +
            "VERSION : 0.1\r\n" +
            "NON_RETAIN\r\n" +
            "   STRUCT\r\n" +
            "      Cfg : TCON_IP_v4;\r\n" +
            "   END_STRUCT;\r\n" +
            "BEGIN\r\n" +
            "   Cfg.InterfaceId := 64;\r\n" +
            "   Cfg.ID := 1;\r\n" +
            "   Cfg.ConnectionType := 16#0B;\r\n" +
            "   Cfg.ActiveEstablished := FALSE;\r\n" +
            "   Cfg.LocalPort := 502;\r\n" +
            "END_DATA_BLOCK\r\n";

        string dbHmiStruct =
            "DATA_BLOCK \"DB_HMI_House\"\r\n" +
            "{ S7_Optimized_Access := 'TRUE' }\r\n" +
            "VERSION : 0.1\r\n" +
            "   STRUCT\r\n" +
            "      AutoMode : Bool := TRUE;\r\n" +
            "      ManFan : Bool := FALSE;\r\n" +
            "      ManPump : Bool := FALSE;\r\n" +
            "      ManMist : Bool := FALSE;\r\n" +
            "      ManLight : Bool := FALSE;\r\n" +
            "      AlarmReset : Bool := FALSE;\r\n" +
            "      EvalReset : Bool := FALSE;\r\n" +
            "      SetTempHigh : Real := 30.0;\r\n" +
            "      SetTempHyst : Real := 2.0;\r\n" +
            "      AlarmTempMax : Real := 36.0;\r\n" +
            "      AlarmTempMin : Real := 15.0;\r\n" +
            "      SetSoilLow : Int := 40;\r\n" +
            "      SetSoilHigh : Int := 65;\r\n" +
            "      SetHumLow : Real := 60.0;\r\n" +
            "      SetHumHigh : Real := 75.0;\r\n" +
            "      SetLuxLow : Int := 500;\r\n" +
            "      SetLuxHigh : Int := 1200;\r\n" +
            "      PidEnable : Bool := FALSE;\r\n" +
            "      PidSetpoint : Real := 28.0;\r\n" +
            "      PidKp : Real := 25.0;\r\n" +
            "      PidTi : Real := 120.0;\r\n" +
            "      EvalBandC : Real := 1.5;\r\n" +
            "      Sched1En : Bool := TRUE;\r\n" +
            "      Sched1Hour : Int := 7;\r\n" +
            "      Sched1Min : Int := 0;\r\n" +
            "      Sched2En : Bool := TRUE;\r\n" +
            "      Sched2Hour : Int := 17;\r\n" +
            "      Sched2Min : Int := 0;\r\n" +
            "      SchedDurationS : Int := 15;\r\n" +
            "      PumpMaxRunS : Int := 40;\r\n" +
            "   END_STRUCT;\r\n" +
            "BEGIN\r\n" +
            "END_DATA_BLOCK\r\n";

        try
        {
            Console.WriteLine("[1/5] Khoi tao TIA Portal V16...");
            Console.Out.Flush();
            using (var tia = new TiaPortal(TiaPortalMode.WithoutUserInterface))
            {
                var project = tia.Projects.Create(new DirectoryInfo(projRoot), projName);
                var device = project.Devices.CreateWithItem("OrderNumber:6ES7 214-1AG40-0XB0/V4.3", "PLC_1", "PLC_1");

                PlcSoftware plcSoftware = null;
                foreach (DeviceItem item in device.DeviceItems)
                {
                    var sw = item.GetService<SoftwareContainer>();
                    if (sw != null && sw.Software is PlcSoftware) plcSoftware = (PlcSoftware)sw.Software;
                    foreach (DeviceItem subItem in item.DeviceItems)
                    {
                        var netIf = subItem.GetService<NetworkInterface>();
                        if (netIf != null && netIf.Nodes.Count > 0)
                        {
                            try { netIf.Nodes[0].SetAttribute("Address", "192.168.0.2"); } catch { }
                        }
                    }
                }

                TryGen(plcSoftware, tmpDir, "fb_only.scl", fbOnly);
                TryGen(plcSoftware, tmpDir, "db_mod_var.db", dbModVar);
                if (plcSoftware.BlockGroup.Blocks.Find("DB_Modbus_House") == null)
                    TryGen(plcSoftware, tmpDir, "db_mod_struct.db", dbModStruct);
                TryGen(plcSoftware, tmpDir, "db_conn_struct.db", dbConnStruct);
                TryGen(plcSoftware, tmpDir, "db_hmi_struct.db", dbHmiStruct);

                Console.WriteLine("Blocks in project:");
                foreach (var b in plcSoftware.BlockGroup.Blocks)
                    Console.WriteLine("  * " + b.Name);

                var comp = plcSoftware.GetService<ICompilable>();
                if (comp != null)
                {
                    var res = comp.Compile();
                    Console.WriteLine("Compile State=" + res.State + " Errors=" + res.ErrorCount);
                }

                var ob1 = plcSoftware.BlockGroup.Blocks.Find("Main");
                if (ob1 != null && ob1.IsConsistent)
                {
                    string obXml = Path.Combine(tmpDir, "Main_orig.xml");
                    if (File.Exists(obXml)) File.Delete(obXml);
                    ob1.Export(new FileInfo(obXml), ExportOptions.WithDefaults);
                    Console.WriteLine("  -> Exported Main_orig.xml");
                }

                project.Save();
                Console.WriteLine("SAVED=" + Path.Combine(projRoot, projName, projName + ".ap16"));
                return 0;
            }
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine("ERROR: " + ex.ToString());
            return 1;
        }
    }
}
