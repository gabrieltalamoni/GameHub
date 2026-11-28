// Instalador do coletor: binários protegidos e tarefa no logon do usuário.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Security.AccessControl;
using System.Security.Cryptography;
using System.Security.Principal;
using System.Web.Script.Serialization;
class SetupSensors {
  static string data = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData), "GameHubSensors");
  static void Protect(string path) {
    Directory.CreateDirectory(path);
    var acl = new DirectorySecurity();
    acl.SetAccessRuleProtection(true, false);
    foreach (var sid in new[] { WellKnownSidType.LocalSystemSid, WellKnownSidType.BuiltinAdministratorsSid })
      acl.AddAccessRule(new FileSystemAccessRule(new SecurityIdentifier(sid, null), FileSystemRights.FullControl,
        InheritanceFlags.ContainerInherit | InheritanceFlags.ObjectInherit, PropagationFlags.None, AccessControlType.Allow));
    acl.AddAccessRule(new FileSystemAccessRule(new SecurityIdentifier(WellKnownSidType.BuiltinUsersSid,null), FileSystemRights.ReadAndExecute,
      InheritanceFlags.ContainerInherit | InheritanceFlags.ObjectInherit, PropagationFlags.None, AccessControlType.Allow));
    Directory.SetAccessControl(path, acl);
  }
  static int Main(string[] args) {
    try {
      if (!new WindowsPrincipal(WindowsIdentity.GetCurrent()).IsInRole(WindowsBuiltInRole.Administrator)) throw new Exception("Permissão de administrador necessária.");
      if (args.Length != 2) throw new Exception("Informe a pasta do coletor e o usuário de inicialização.");
      string runtime = Path.GetFullPath(args[0]);
      string user = new SecurityIdentifier(args[1]).Value;
      var manifest = new JavaScriptSerializer().Deserialize<Dictionary<string,string>>(File.ReadAllText(Path.Combine(runtime,"runtime-manifest.json")));
      foreach (var entry in manifest) {
        if (Path.GetFileName(entry.Key)!=entry.Key) throw new Exception("Nome inválido no manifesto.");
        string hash;
        using (var sha = SHA256.Create()) using (var stream = File.OpenRead(Path.Combine(runtime,entry.Key)))
          hash=BitConverter.ToString(sha.ComputeHash(stream)).Replace("-","").ToLowerInvariant();
        if (hash != entry.Value) throw new Exception("Arquivo divergente: " + entry.Key);
      }
      string install=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),"GameHubSensors");
      Protect(install); Protect(data);
      dynamic scheduler=Activator.CreateInstance(Type.GetTypeFromProgID("Schedule.Service"));
      scheduler.Connect();
      dynamic folder=scheduler.GetFolder("\\");
      foreach (dynamic existing in folder.GetTasks(0))
        if ((string)existing.Name == "GameHubSensors") existing.Stop(0);
      foreach (var process in Process.GetProcessesByName("GameHubSensors")) {
        if (process.MainModule.FileName.Equals(Path.Combine(install,"GameHubSensors.exe"),StringComparison.OrdinalIgnoreCase)) {
          if (!process.WaitForExit(3000)) { process.Kill(); process.WaitForExit(3000); }
        }
      }
      foreach (var entry in manifest) File.Copy(Path.Combine(runtime,entry.Key),Path.Combine(install,entry.Key),true);
      dynamic task=scheduler.NewTask(0);
      task.RegistrationInfo.Description="GameHub: leitura local de CPU, GPU e memória. Sem acesso à rede ou comandos de hardware.";
      task.Principal.UserId=user; task.Principal.LogonType=3; task.Principal.RunLevel=1;
      dynamic trigger=task.Triggers.Create(9); trigger.UserId=user; trigger.Enabled=true;
      dynamic action=task.Actions.Create(0); action.Path=Path.Combine(install,"GameHubSensors.exe"); action.WorkingDirectory=install;
      task.Settings.Enabled=true; task.Settings.DisallowStartIfOnBatteries=false; task.Settings.StopIfGoingOnBatteries=false;
      task.Settings.ExecutionTimeLimit="PT0S"; task.Settings.RestartCount=99; task.Settings.RestartInterval="PT1M"; task.Settings.MultipleInstances=2;
      dynamic registered=folder.RegisterTaskDefinition("GameHubSensors",task,6,user,null,3,null);
      registered.Run(null);
      File.WriteAllText(Path.Combine(data,"install.log"),"Instalado: coletor iniciado para o usuário configurado.");
      return 0;
    } catch (Exception error) {
      try { Directory.CreateDirectory(data); File.WriteAllText(Path.Combine(data,"install.log"),error.ToString()); } catch {}
      return 1;
    }
  }
}
