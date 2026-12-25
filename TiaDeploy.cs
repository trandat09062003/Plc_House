using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using Siemens.Engineering;
using Siemens.Engineering.Compiler;
using Siemens.Engineering.Connection;
using Siemens.Engineering.Download;
using Siemens.Engineering.Download.Configurations;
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
        if (simpleName.EndsWith(".resources", StringComparison.OrdinalIgnoreCase)) return null;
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

    static void PreDownload(DownloadConfiguration cfg)
    {
        Console.WriteLine("  [PreDownload] " + cfg.GetType().Name);
        if (cfg is StopModules) ((StopModules)cfg).CurrentSelection = StopModulesSelections.StopAll;
        else if (cfg is DifferentTargetConfiguration) ((DifferentTargetConfiguration)cfg).CurrentSelection = DifferentTargetConfigurationSelections.AcceptAll;
        else if (cfg is ConsistentBlocksDownload) ((ConsistentBlocksDownload)cfg).CurrentSelection = ConsistentBlocksDownloadSelections.ConsistentDownload;
        else if (cfg is OverwriteSystemData) ((OverwriteSystemData)cfg).CurrentSelection = OverwriteSystemDataSelections.Overwrite;
    }

    static void PostDownload(DownloadConfiguration cfg)
    {
        Console.WriteLine("  [PostDownload] " + cfg.GetType().Name);
        if (cfg is StartModules) ((StartModules)cfg).CurrentSelection = StartModulesSelections.StartModule;
    }

    static int Run()
    {
        string baseDir = Environment.CurrentDirectory;
        if (!File.Exists(Path.Combine(baseDir, @"House_PLC_Ready\House_PLC_Ready.ap16")))
            baseDir = @"C:\Users\Public\Documents\Altium\08052026\PLC_House";
        string ap16 = Path.Combine(baseDir, @"House_PLC_Ready\House_PLC_Ready.ap16");
        string tmpDir = Path.Combine(Path.GetTempPath(), "plc_house_tmp");
        Directory.CreateDirectory(tmpDir);

        string ob1WithMb =
            "DATA_BLOCK \"FB_Greenhouse_Control_DB\"\r\n" +
            "{ S7_Optimized_Access := 'TRUE' }\r\n" +
            "VERSION : 0.1\r\n" +
            "NON_RETAIN\r\n" +
            "\"FB_Greenhouse_Control\"\r\n" +
            "BEGIN\r\n" +
            "END_DATA_BLOCK\r\n\r\n" +
            "DATA_BLOCK \"MB_SERVER_DB\"\r\n" +
            "{ S7_Optimized_Access := 'TRUE' }\r\n" +
            "VERSION : 0.1\r\n" +
            "NON_RETAIN\r\n" +
            "\"MB_SERVER\"\r\n" +
            "BEGIN\r\n" +
            "END_DATA_BLOCK\r\n\r\n" +
            "ORGANIZATION_BLOCK \"Main\"\r\n" +
            "{ S7_Optimized_Access := 'TRUE' }\r\n" +
            "VERSION : 0.1\r\n" +
            "BEGIN\r\n" +
            "   \"MB_SERVER_DB\"(\r\n" +
            "      DISCONNECT := FALSE,\r\n" +
            "      CONNECT := \"DB_MB_Conn\".Cfg,\r\n" +
            "      MB_HOLD_REG := \"DB_Modbus_House\".HR\r\n" +
            "   );\r\n" +
            "   \"FB_Greenhouse_Control_DB\"(\r\n" +
            "      i_FloatOk := %I0.0,\r\n" +
            "      i_AutoMode := \"DB_HMI_House\".AutoMode,\r\n" +
            "      i_ManFan := \"DB_HMI_House\".ManFan,\r\n" +
            "      i_ManPump := \"DB_HMI_House\".ManPump,\r\n" +
            "      i_ManMist := \"DB_HMI_House\".ManMist,\r\n" +
            "      i_ManLight := \"DB_HMI_House\".ManLight,\r\n" +
            "      i_AlarmReset := \"DB_HMI_House\".AlarmReset,\r\n" +
            "      i_EvalReset := \"DB_HMI_House\".EvalReset,\r\n" +
            "      i_SetTempHigh := \"DB_HMI_House\".SetTempHigh,\r\n" +
            "      i_SetTempHyst := \"DB_HMI_House\".SetTempHyst,\r\n" +
            "      i_AlarmTempMax := \"DB_HMI_House\".AlarmTempMax,\r\n" +
            "      i_AlarmTempMin := \"DB_HMI_House\".AlarmTempMin,\r\n" +
            "      i_SetSoilLow := \"DB_HMI_House\".SetSoilLow,\r\n" +
            "      i_SetSoilHigh := \"DB_HMI_House\".SetSoilHigh,\r\n" +
            "      i_SetHumLow := \"DB_HMI_House\".SetHumLow,\r\n" +
            "      i_SetHumHigh := \"DB_HMI_House\".SetHumHigh,\r\n" +
            "      i_SetLuxLow := \"DB_HMI_House\".SetLuxLow,\r\n" +
            "      i_SetLuxHigh := \"DB_HMI_House\".SetLuxHigh,\r\n" +
            "      i_PidEnable := \"DB_HMI_House\".PidEnable,\r\n" +
            "      i_PidSetpoint := \"DB_HMI_House\".PidSetpoint,\r\n" +
            "      i_PidKp := \"DB_HMI_House\".PidKp,\r\n" +
            "      i_PidTi := \"DB_HMI_House\".PidTi,\r\n" +
            "      i_EvalBandC := \"DB_HMI_House\".EvalBandC,\r\n" +
            "      i_Sched1En := \"DB_HMI_House\".Sched1En,\r\n" +
            "      i_Sched1Hour := \"DB_HMI_House\".Sched1Hour,\r\n" +
            "      i_Sched1Min := \"DB_HMI_House\".Sched1Min,\r\n" +
            "      i_Sched2En := \"DB_HMI_House\".Sched2En,\r\n" +
            "      i_Sched2Hour := \"DB_HMI_House\".Sched2Hour,\r\n" +
            "      i_Sched2Min := \"DB_HMI_House\".Sched2Min,\r\n" +
            "      i_SchedDurationS := \"DB_HMI_House\".SchedDurationS,\r\n" +
            "      i_PumpMaxRunS := \"DB_HMI_House\".PumpMaxRunS,\r\n" +
            "      q_Fan => %Q0.0,\r\n" +
            "      q_Pump => %Q0.1,\r\n" +
            "      q_Mist => %Q0.2,\r\n" +
            "      q_Light => %Q0.3,\r\n" +
            "      io_HR := \"DB_Modbus_House\".HR\r\n" +
            "   );\r\n" +
            "END_ORGANIZATION_BLOCK\r\n";

        try
        {
            Console.WriteLine("[1/4] Mo House_PLC_Ready.ap16...");
            Console.Out.Flush();
            using (var tia = new TiaPortal(TiaPortalMode.WithoutUserInterface))
            {
                var project = tia.Projects.Open(new FileInfo(ap16));
                var device = project.Devices[0];

                PlcSoftware plcSw = null;
                DownloadProvider dlProv = null;
                foreach (DeviceItem item in device.DeviceItems)
                {
                    var sw = item.GetService<SoftwareContainer>();
                    if (sw != null && sw.Software is PlcSoftware) plcSw = (PlcSoftware)sw.Software;
                    var dp = item.GetService<DownloadProvider>();
                    if (dp != null) dlProv = dp;
                    foreach (DeviceItem sub in item.DeviceItems)
                    {
                        var dp2 = sub.GetService<DownloadProvider>();
                        if (dp2 != null && dlProv == null) dlProv = dp2;
                    }
                }

                // Xoa Main cu neu can va thu generate Main SCL kem MB_SERVER
                string obPath = Path.Combine(tmpDir, "Main_full.scl");
                File.WriteAllText(obPath, ob1WithMb);
                try
                {
                    var existing = plcSw.ExternalSourceGroup.ExternalSources.Find("Main_full.scl");
                    if (existing != null) existing.Delete();
                    var src = plcSw.ExternalSourceGroup.ExternalSources.CreateFromFile("Main_full.scl", obPath);
                    src.GenerateBlocksFromSource();
                    Console.WriteLine("  [OK] Generated Main + MB_SERVER_DB + FB_Greenhouse_Control_DB!");
                }
                catch (Exception ex)
                {
                    Console.WriteLine("  [INFO] Main_full.scl failed: " + ex.Message);
                }

                var comp = plcSw.GetService<ICompilable>();
                var res = comp.Compile();
                Console.WriteLine("  Compile State=" + res.State + " Errors=" + res.ErrorCount);
                project.Save();

                if (dlProv != null)
                {
                    Console.WriteLine("  DownloadProvider found! Listing PN/IE interfaces:");
                    var pnie = dlProv.Configuration.Modes.Find("PN/IE");
                    if (pnie != null)
                    {
                        ConfigurationTargetInterface chosenTarget = null;
                        foreach (var pcIf in pnie.PcInterfaces)
                        {
                            Console.WriteLine("   PC_IF: " + pcIf.Name);
                            if (pcIf.Name.IndexOf("USB2.0", StringComparison.OrdinalIgnoreCase) >= 0)
                            {
                                foreach (var ti in pcIf.TargetInterfaces)
                                {
                                    Console.WriteLine("     TargetIF: " + ti.Name);
                                    if (chosenTarget == null) chosenTarget = ti;
                                }
                            }
                        }
                        if (chosenTarget != null && res.ErrorCount == 0)
                        {
                            Console.WriteLine("[4/4] Dang Download xuong PLC 192.168.0.2...");
                            Console.Out.Flush();
                            var dlRes = dlProv.Download(chosenTarget, PreDownload, PostDownload, DownloadOptions.Hardware | DownloadOptions.Software);
                            Console.WriteLine("  DOWNLOAD_STATE=" + dlRes.State + " Errors=" + dlRes.ErrorCount);
                            foreach (var msg in dlRes.Messages)
                                Console.WriteLine("   MSG: " + msg.Message);
                        }
                    }
                }
                else
                {
                    Console.WriteLine("  DownloadProvider is NULL on deviceItems");
                }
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
