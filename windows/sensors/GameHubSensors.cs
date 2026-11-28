// Leitor local de sensores. Não altera clocks, tensões ou ventoinhas.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;
using System.Web.Script.Serialization;
using LibreHardwareMonitor.Hardware;

class GameHubSensors {
    static readonly string Folder = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData), "GameHubSensors");
    static readonly string Output = Path.Combine(Folder, "metrics.json");
    static object Read(IHardware h, SensorType kind, params string[] names) {
        foreach (string name in names) {
            var s = h.Sensors.FirstOrDefault(x => x.SensorType == kind && x.Name == name);
            if (s != null && s.Value.HasValue && !float.IsNaN(s.Value.Value) && !float.IsInfinity(s.Value.Value)) {
                double value = s.Value.Value;
                if (kind == SensorType.Temperature && (value <= 0 || value > 150)) continue;
                if (kind == SensorType.Load && (value < 0 || value > 100)) continue;
                return Math.Round(value, 1);
            }
        }
        return null;
    }
    static Dictionary<string, object> Sample(Computer computer) {
        var data = new Dictionary<string, object>();
        data["sampled_at"] = (long)(DateTime.UtcNow - new DateTime(1970, 1, 1)).TotalSeconds;
        data["source"] = "LibreHardwareMonitor 0.9.6";
        foreach (var h in computer.Hardware) {
            try { h.Update(); } catch { continue; }
            if (h.HardwareType == HardwareType.Cpu) {
                data["cpu_name"] = h.Name;
                data["cpu_load"] = Read(h, SensorType.Load, "CPU Total");
                data["cpu_temp"] = Read(h, SensorType.Temperature, "Core (Tctl/Tdie)", "CPU Package", "Core Average", "CPU Core");
            } else if (h.HardwareType == HardwareType.GpuAmd || h.HardwareType == HardwareType.GpuNvidia || h.HardwareType == HardwareType.GpuIntel) {
                // Prefere uma GPU dedicada quando também há vídeo integrado.
                if (data.ContainsKey("gpu_name") && h.HardwareType == HardwareType.GpuIntel) continue;
                data["gpu_name"] = h.Name;
                data["gpu_load"] = Read(h, SensorType.Load, "GPU Core", "D3D 3D");
                data["gpu_temp"] = Read(h, SensorType.Temperature, "GPU Core");
                data["gpu_hotspot"] = Read(h, SensorType.Temperature, "GPU Hot Spot");
                data["gpu_fan_rpm"] = Read(h, SensorType.Fan, "GPU Fan", "GPU Fan 1");
                data["gpu_power"] = Read(h, SensorType.Power, "GPU Package", "GPU Power");
            } else if (h.HardwareType == HardwareType.Memory && h.Name == "Total Memory") {
                data["ram_load"] = Read(h, SensorType.Load, "Memory");
                data["ram_used_gb"] = Read(h, SensorType.Data, "Memory Used");
                object free = Read(h, SensorType.Data, "Memory Available");
                if (data["ram_used_gb"] != null && free != null)
                    data["ram_total_gb"] = Math.Round(Convert.ToDouble(data["ram_used_gb"]) + Convert.ToDouble(free), 1);
            }
        }
        return data;
    }
    static void Write(Dictionary<string, object> data) {
        string temporary = Output + ".tmp";
        File.WriteAllText(temporary, new JavaScriptSerializer().Serialize(data));
        if (File.Exists(Output)) File.Replace(temporary, Output, null); else File.Move(temporary, Output);
    }
    static int Main(string[] args) {
        bool created;
        using (var mutex = new Mutex(true, "Local\\GameHubSensors", out created)) {
            if (!created) return 0;
            var computer = new Computer { IsCpuEnabled = true, IsGpuEnabled = true, IsMemoryEnabled = true };
            try {
                Directory.CreateDirectory(Folder);
                computer.Open();
                Thread.Sleep(1200); // primeira amostra de carga precisa de um intervalo.
                do {
                    var sample = Sample(computer);
                    for (int retry = 0; retry < 3; retry++) {
                        try { Write(sample); break; }
                        catch (IOException) { Thread.Sleep(100); }
                    }
                    if (args.Contains("--once")) break;
                    Thread.Sleep(5000);
                } while (true);
                return 0;
            } catch { return 1; }
            finally { computer.Close(); }
        }
    }
}
