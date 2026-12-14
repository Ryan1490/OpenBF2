// [CHOSEN, not recovered] Ryan1490/OpenBF2#1
using System;
using System.IO;
using System.Text.RegularExpressions;

sealed class Settings {
    public bool Enabled, Hud=true, Frames=true, Hotkey=true, ProcessStats=true, Logs=true;
    public int History=30, After=5;
    public bool Video, Visibility, Mcp;
    public bool Bots, Behaviour, Focus=true;
    public bool Control, Terrain, Camera, QuadTree;
    public int Mask {
        get { return (Frames?1:0)|(Hud?2:0)|(Visibility?4:0)|(Control?8:0)|
                     (Terrain?16:0)|(Bots?32:0)|(Bots && Behaviour?64:0)|(Camera?128:0)|(QuadTree?256:0); }
    }
    public int Width=1280, Height=720, Fps=30, Kbps=5000;

    public static Settings Read(string path) {
        Settings s=new Settings();
        foreach(string raw in File.ReadLines(path)) {
            string line=raw.Trim();
            if(line=="" || line.StartsWith("#") || line.StartsWith("rem ",StringComparison.OrdinalIgnoreCase)) continue;
            string[] a=Regex.Split(line,@"\s+");
            int n;
            if(a.Length!=2 || !int.TryParse(a[1],out n)) throw new FormatException("Ligne invalide : "+line);
            if(a[0]=="diagnostics.historySeconds" && n>=5 && n<=300) { s.History=n; continue; }
            if(a[0]=="diagnostics.afterSeconds" && n>=0 && n<=30) { s.After=n; continue; }
            if(a[0]=="diagnostics.video.width" && n>=320 && n<=1920 && n%2==0) { s.Width=n; continue; }
            if(a[0]=="diagnostics.video.height" && n>=180 && n<=1080 && n%2==0) { s.Height=n; continue; }
            if(a[0]=="diagnostics.video.fps" && n>=5 && n<=60) { s.Fps=n; continue; }
            if(a[0]=="diagnostics.video.kbps" && n>=500 && n<=20000) { s.Kbps=n; continue; }
            if(n!=0 && n!=1) throw new FormatException("Valeur hors limites : "+line);
            switch(a[0]) {
                case "diagnostics.enabled": s.Enabled=n==1; break;
                case "diagnostics.hud": s.Hud=n==1; break;
                case "diagnostics.visibility": s.Visibility=n==1; break;
                case "diagnostics.quadtree": s.QuadTree=n==1; break;
                case "diagnostics.mcp": s.Mcp=n==1; break;
                case "diagnostics.bots": s.Bots=n==1; break;
                case "diagnostics.bots.behaviour": s.Behaviour=n==1; break;
                case "diagnostics.control": s.Control=n==1; break;
                case "diagnostics.camera": s.Camera=n==1; break;
                case "diagnostics.terrain": s.Terrain=n==1; break;
                case "diagnostics.focus": s.Focus=n==1; break;
                case "diagnostics.frames": s.Frames=n==1; break;
                case "diagnostics.hotkey": s.Hotkey=n==1; break;
                case "diagnostics.video.enabled": s.Video=n==1; break;
                case "diagnostics.process": s.ProcessStats=n==1; break;
                case "diagnostics.logs": s.Logs=n==1; break;
                default: throw new FormatException("Option inconnue : "+a[0]);
            }
        }
        return s;
    }
}
