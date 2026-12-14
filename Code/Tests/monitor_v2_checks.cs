// Standalone scaffolding. No desktop or game frames are captured.
using System;
using System.IO;
using System.IO.Compression;
using System.Linq;

class V2Checks {
    static void Check(bool ok,string label) {
        if(!ok) throw new Exception(label);
        Console.WriteLine("OK "+label);
    }
    static string Read(ZipArchive z,string name) {
        using(var r=new StreamReader(z.GetEntry(name).Open())) return r.ReadToEnd();
    }
    static void Main() {
        var path=Path.Combine(Path.GetTempPath(),Guid.NewGuid().ToString("N"));
        var h=new History();
        h.Focus(true,0);
        h.Add(new Row {T=0.1,Kind=1,Frame=1});
        h.Add(new Row {T=0.2,Kind=1,Frame=2});
        h.Focus(false,0.22);
        h.Add(new Row {T=1,Kind=1,Frame=3});
        h.Focus(true,2);
        h.Add(new Row {T=3,Kind=1,Frame=4});
        h.Add(new Row {T=3.5,Kind=1,Frame=5});
        h.Focus(false,3.55);
        h.Focus(true,5);
        h.Add(new Row {T=6,Kind=1,Frame=6});
        h.Add(new Row {T=6.1,Kind=1,Frame=7});
        h.Save(path,"probe","exit",0,0,"synthetic");
        using(var z=ZipFile.OpenRead(Directory.GetFiles(path,"*.zip").Single())) {
            string m=Read(z,"manifest.json"), csv=Read(z,"frames.csv"), events=Read(z,"events.jsonl");
            Check(m.Contains("\"activeIntervals\":3"),"both edges excluded even if no render while away");
            Check(m.Contains("\"maxActiveMs\":500"),"long foreground frame retained");
            Check(csv.Contains("1,3,800,0,0") && csv.Contains("3,4,2000,1,0"),"raw gaps preserved");
            Check(events.Contains("focus_lost") && events.Contains("focus_gained"),"focus events recorded");
        }
        h.Save(path,"probe","exit",0,5.5,"synthetic");
        using(var z=ZipFile.OpenRead(Directory.GetFiles(path,"*.zip").OrderBy(File.GetLastWriteTimeUtc).Last())) {
            Check(Read(z,"manifest.json").Contains("\"activeIntervals\":1"),"carry focus over history boundary");
        }
    }
}
