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
using Siemens.Engineering.Online;
using Siemens.Engineering.SW;
using Siemens.Engineering.SW.Blocks;

class Program
{
    static readonly string PublicApiDir = @"C:\Program Files\Siemens\Automation\Portal V17\PublicAPI\V17";
    static readonly string BinDir = @"C:\Program Files\Siemens\Automation\Portal V17\Bin";
    [ThreadStatic]
    static HashSet<string> _resolving;

    [STAThread]
    static int Main(string[] args)
    {
        AppDomain.CurrentDomain.AssemblyResolve += OnAssemblyResolve;
        return Run(args);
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

    static int Run(string[] args)
    {
        string ifFilter = (args != null && args.Length > 0 && !string.IsNullOrWhiteSpace(args[0])) ? args[0] : "USB2.0";
        string newIp = (args != null && args.Length > 1 && !string.IsNullOrWhiteSpace(args[1])) ? args[1] : null;
        string baseDir = Environment.CurrentDirectory;
        if (!File.Exists(Path.Combine(baseDir, @"House_PLC_Ready_V17\House_PLC_Ready_V17.ap17")))
            baseDir = @"C:\Users\Public\Documents\Altium\08052026\PLC_House";
        string ap17 = Path.Combine(baseDir, @"House_PLC_Ready_V17\House_PLC_Ready_V17.ap17");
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
            "   IF \"DB_Modbus_House\".HR[17] = 16#0000 THEN\r\n" +
            "      \"DB_HMI_House\".AutoMode := TRUE;\r\n" +
            "      \"DB_HMI_House\".ManFan := FALSE;\r\n" +
            "      \"DB_HMI_House\".ManPump := FALSE;\r\n" +
            "      \"DB_HMI_House\".ManLight := FALSE;\r\n" +
            "      \"DB_HMI_House\".AlarmReset := FALSE;\r\n" +
            "      \"DB_Modbus_House\".HR[17] := 16#0001;\r\n" +
            "   END_IF;\r\n" +
            "   IF (((\"DB_Modbus_House\".HR[9] AND 16#0F00) <> 16#0000)\r\n" +
            "      AND ((\"DB_Modbus_House\".HR[9] AND 16#0F00) <> \"DB_Modbus_House\".HR[16])) THEN\r\n" +
            "      \"DB_HMI_House\".AutoMode := (\"DB_Modbus_House\".HR[9] AND 16#0001) <> 0;\r\n" +
            "      \"DB_HMI_House\".ManFan := (\"DB_Modbus_House\".HR[9] AND 16#0002) <> 0;\r\n" +
            "      \"DB_HMI_House\".ManPump := (\"DB_Modbus_House\".HR[9] AND 16#0004) <> 0;\r\n" +
            "      \"DB_HMI_House\".ManLight := (\"DB_Modbus_House\".HR[9] AND 16#0008) <> 0;\r\n" +
            "      \"DB_HMI_House\".AlarmReset := (\"DB_Modbus_House\".HR[9] AND 16#0010) <> 0;\r\n" +
            "      \"DB_Modbus_House\".HR[16] := \"DB_Modbus_House\".HR[9] AND 16#0F00;\r\n" +
            "   END_IF;\r\n" +
            "   \"FB_Greenhouse_Control_DB\"(\r\n" +
            "      i_FloatOk := %I0.0,\r\n" +
            "      i_AutoMode := \"DB_HMI_House\".AutoMode,\r\n" +
            "      i_ManFan := \"DB_HMI_House\".ManFan,\r\n" +
            "      i_ManPump := \"DB_HMI_House\".ManPump,\r\n" +
            "      i_ManLight := \"DB_HMI_House\".ManLight,\r\n" +
            "      i_AlarmReset := \"DB_HMI_House\".AlarmReset,\r\n" +
            "      i_EvalReset := \"DB_HMI_House\".EvalReset,\r\n" +
            "      i_SetTempHigh := \"DB_HMI_House\".SetTempHigh,\r\n" +
            "      i_SetTempHyst := \"DB_HMI_House\".SetTempHyst,\r\n" +
            "      i_AlarmTempMax := \"DB_HMI_House\".AlarmTempMax,\r\n" +
            "      i_AlarmTempMin := \"DB_HMI_House\".AlarmTempMin,\r\n" +
            "      i_SetSoilLow := \"DB_HMI_House\".SetSoilLow,\r\n" +
            "      i_SetSoilHigh := \"DB_HMI_House\".SetSoilHigh,\r\n" +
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
            "      q_Light => %Q0.3,\r\n" +
            "      io_HR := \"DB_Modbus_House\".HR\r\n" +
            "   );\r\n" +
            "END_ORGANIZATION_BLOCK\r\n";

        TiaPortal tia = null;
        bool ownTia = false;
        try
        {
            Console.WriteLine("[1/4] Mo House_PLC_Ready_V17.ap17...");
            Console.Out.Flush();
            foreach (var proc in TiaPortal.GetProcesses())
            {
                if (proc.ProjectPath != null && proc.ProjectPath.FullName.Equals(ap17, StringComparison.OrdinalIgnoreCase))
                {
                    Console.WriteLine("  -> Attach vao TIA Portal dang mo...");
                    tia = proc.Attach();
                    break;
                }
            }
            if (tia == null)
            {
                tia = new TiaPortal(TiaPortalMode.WithoutUserInterface);
                ownTia = true;
            }
            {
                var project = ownTia ? tia.Projects.Open(new FileInfo(ap17)) : tia.Projects[0];
                var device = project.Devices[0];

                PlcSoftware plcSw = null;
                DownloadProvider dlProv = null;
                foreach (DeviceItem item in device.DeviceItems)
                {
                    var onl = item.GetService<OnlineProvider>();
                    if (onl != null && onl.State != OnlineState.Offline)
                    {
                        Console.WriteLine("  -> Dang Online, chuyen ve Offline...");
                        onl.GoOffline();
                    }
                    var sw = item.GetService<SoftwareContainer>();
                    if (sw != null && sw.Software is PlcSoftware) plcSw = (PlcSoftware)sw.Software;
                    var dp = item.GetService<DownloadProvider>();
                    if (dp != null) dlProv = dp;
                    foreach (DeviceItem sub in item.DeviceItems)
                    {
                        var dp2 = sub.GetService<DownloadProvider>();
                        if (dp2 != null && dlProv == null) dlProv = dp2;
                        if (!string.IsNullOrEmpty(newIp))
                        {
                            var netIf = sub.GetService<NetworkInterface>();
                            if (netIf != null && netIf.Nodes.Count > 0)
                            {
                                netIf.Nodes[0].SetAttribute("Address", newIp);
                                Console.WriteLine("  [OK] Da doi IP PLC thanh: " + newIp);
                            }
                        }
                    }
                }

                // Dong bo lai FB_Greenhouse_Control & DB_HMI_House tu plc_s7_1200_house.scl truoc khi sinh Main
                string sclSrcPath = Path.Combine(baseDir, "plc_s7_1200_house.scl");
                if (File.Exists(sclSrcPath))
                {
                    try
                    {
                        var exScl = plcSw.ExternalSourceGroup.ExternalSources.Find("plc_s7_1200_house.scl");
                        if (exScl != null) exScl.Delete();
                        var sclSrc = plcSw.ExternalSourceGroup.ExternalSources.CreateFromFile("plc_s7_1200_house.scl", sclSrcPath);
                        sclSrc.GenerateBlocksFromSource();
                        Console.WriteLine("  [OK] Updated blocks from plc_s7_1200_house.scl!");
                    }
                    catch (Exception ex)
                    {
                        Console.WriteLine("  [WARN] plc_s7_1200_house.scl: " + ex.Message);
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
                    Console.WriteLine("  [ERR] Main_full.scl failed: " + ex.Message);
                    return 1;
                }

                var hwComp = device.GetService<ICompilable>();
                if (hwComp != null)
                {
                    var hwRes = hwComp.Compile();
                    Console.WriteLine("  HW+SW Compile State=" + hwRes.State + " Errors=" + hwRes.ErrorCount);
                    project.Save();
                    if (hwRes.ErrorCount > 0) return 1;
                }
                var comp = plcSw.GetService<ICompilable>();
                var res = comp.Compile();
                Console.WriteLine("  SW Compile State=" + res.State + " Errors=" + res.ErrorCount);
                project.Save();
                if (res.ErrorCount > 0) return 1;

                if (dlProv != null)
                {
                    Console.WriteLine("  DownloadProvider found! Listing PN/IE interfaces (filter='" + ifFilter + "'):");
                    var pnie = dlProv.Configuration.Modes.Find("PN/IE");
                    if (pnie != null)
                    {
                        ConfigurationTargetInterface chosenTarget = null;
                        bool autoIf = ifFilter.Equals("AUTO", StringComparison.OrdinalIgnoreCase);
                        foreach (var pcIf in pnie.PcInterfaces)
                        {
                            Console.WriteLine("   PC_IF: " + pcIf.Name);
                            bool match = autoIf
                                ? (pcIf.Name.IndexOf("TAP-", StringComparison.OrdinalIgnoreCase) < 0
                                   && pcIf.Name.IndexOf("WSL", StringComparison.OrdinalIgnoreCase) < 0
                                   && pcIf.Name.IndexOf("Virtual", StringComparison.OrdinalIgnoreCase) < 0
                                   && pcIf.Name.IndexOf("Bluetooth", StringComparison.OrdinalIgnoreCase) < 0
                                   && pcIf.Name.IndexOf("Wi-Fi", StringComparison.OrdinalIgnoreCase) < 0
                                   && pcIf.Name.IndexOf("Wireless", StringComparison.OrdinalIgnoreCase) < 0)
                                : (pcIf.Name.IndexOf(ifFilter, StringComparison.OrdinalIgnoreCase) >= 0);
                            if (match)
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
                            Console.WriteLine("[4/4] Dang Download xuong PLC...");
                            Console.Out.Flush();
                            var dlRes = dlProv.Download(chosenTarget, PreDownload, PostDownload, DownloadOptions.Hardware | DownloadOptions.Software);
                            Console.WriteLine("  DOWNLOAD_STATE=" + dlRes.State + " Errors=" + dlRes.ErrorCount);
                            foreach (var msg in dlRes.Messages)
                                Console.WriteLine("   MSG: " + msg.Message);
                            if (dlRes.ErrorCount > 0) return 1;
                        }
                        else if (chosenTarget == null)
                        {
                            Console.WriteLine("  [WARN] Khong tim thay card mang khop '" + ifFilter + "'. Truyen ten card lam tham so, vd: TiaDeploy.exe PLCSIM");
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
        finally
        {
            if (ownTia && tia != null) { try { tia.Dispose(); } catch { } }
        }
    }
}
