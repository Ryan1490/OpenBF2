// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/1
using System;
using System.IO;
using System.IO.Compression;
using System.Diagnostics;
using System.Threading.Tasks;

// Keep the encoder and the graphics driver outside both the game and the reader.
sealed class Video : IDisposable {
    Process worker;
    Task<string> started;
    string folder;
    bool stopped;
    public string State { get; private set; }

    public Video(Settings cfg,int pid,long origin,bool synthetic) {
        State="disabled";
        if(!cfg.Video) return;
        try {
            string binary=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"Capture.exe");
            if(!File.Exists(binary)) throw new FileNotFoundException("Capture.exe absent");
            folder=Path.Combine(Path.GetTempPath(),"OpenBF2-video-"+Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(folder);
            long start=origin/Stopwatch.Frequency*10000000+(origin%Stopwatch.Frequency)*10000000/Stopwatch.Frequency;
            string args=String.Join(" ",new object[]{synthetic?"--synthetic":"--record",pid,start,
                cfg.Width,cfg.Height,cfg.Fps,cfg.Kbps,cfg.History+cfg.After});
            var info=new ProcessStartInfo(binary,args);
            info.WorkingDirectory=folder;
            info.UseShellExecute=false;
            info.CreateNoWindow=true;
            info.RedirectStandardInput=info.RedirectStandardOutput=info.RedirectStandardError=true;
            worker=Process.Start(info);
            worker.ErrorDataReceived+=(s,e)=>{ if(e.Data!=null) Console.Error.WriteLine("Capture : "+e.Data); };
            worker.BeginErrorReadLine();
            started=worker.StandardOutput.ReadLineAsync();
            State="starting";
        } catch(Exception e) { Fail(e); }
    }

    void Fail(Exception e) {
        Console.Error.WriteLine("Vidéo indisponible, données conservées : "+e.Message);
        State="unavailable";
        Stop();
    }
    public void Poll() {
        if(worker==null || stopped) return;
        try {
            if(worker.HasExited) throw new IOException("arrêt du module "+worker.ExitCode);
            if(started!=null && started.IsCompleted) {
                if(started.Result!="ready") throw new IOException("initialisation vidéo");
                started=null;
                State="ready";
                Console.WriteLine("Encodeur H.264 matériel prêt.");
            }
        } catch(Exception e) { Fail(e); }
    }
    public int Export(ZipArchive zip,double since,double until) {
        Poll();
        if(worker==null || stopped) return 0;
        try {
            if(started!=null) {
                if(!started.Wait(3000)) throw new TimeoutException("démarrage vidéo");
                Poll();
                if(stopped) return 0;
            }
            worker.StandardInput.WriteLine((long)(Math.Max(0,since)*1e7)+" "+(long)(until*1e7));
            var done=worker.StandardOutput.ReadLineAsync();
            int count;
            if(!done.Wait(5000) || !Int32.TryParse(done.Result,out count)) throw new IOException("export vidéo interrompu");
            if(count<=0) {
                State="no_frames";
                Console.Error.WriteLine("Aucune image vidéo disponible dans cette fenêtre.");
                return 0;
            }
            foreach(string name in new[]{"capture.mp4","video.csv"}) {
                string path=Path.Combine(folder,name);
                using(var src=File.OpenRead(path))
                using(var dst=zip.CreateEntry(name,CompressionLevel.NoCompression).Open()) src.CopyTo(dst);
                File.Delete(path);
            }
            State="recorded";
            Console.WriteLine("Vidéo : "+count+" images.");
            return count;
        } catch(Exception e) { Fail(e); return 0; }
    }

    void Stop() {
        if(stopped || worker==null) return;
        stopped=true;
        try {
            if(!worker.HasExited) {
                worker.StandardInput.Close();
                if(!worker.WaitForExit(2000)) worker.Kill();
            }
        } catch(Exception e) { Console.Error.WriteLine(e.Message); }
        worker.Dispose();
    }
    public void Dispose() {
        Stop();
        if(folder==null) return;
        try {
            File.Delete(Path.Combine(folder,"capture.mp4"));
            File.Delete(Path.Combine(folder,"video.csv"));
            Directory.Delete(folder,false);
        } catch(IOException) {} catch(UnauthorizedAccessException) {}
    }
}
