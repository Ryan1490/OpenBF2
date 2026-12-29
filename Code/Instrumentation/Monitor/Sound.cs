// [CHOSEN, not recovered] Local sound diagnostics, Ryan1490/OpenBF2#1.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.IO.MemoryMappedFiles;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

sealed class SoundCapture : IDisposable {
    const int Capacity=8192, MaxModels=24576, EntrySize=40, EventSize=192, Header=64;
    const int Strings=Header+MaxModels*EntrySize, Events=Header+5767168;
    const int Limit=32768;
    static readonly string[] Stages={"request","missing_file","culled","other_layer","no_sample",
        "scheduled","late","limited","voice","no_voice","empty","stolen","level","expired","cancelled","shock_raise",
        "unavailable_slot","not_loaded","slot_expired"};
    const int UnavailableSlot=16, NotLoaded=17, SlotExpired=18;
    readonly Settings config;
    readonly MemoryMappedFile file;
    readonly MemoryMappedViewAccessor view;
    readonly Dictionary<long,Model> models=new Dictionary<long,Model>();
    readonly Queue<Reading> rows=new Queue<Reading>();
    long next=1, overwritten, skipped, trimmed, prior, busy;
    int generation, omitted;
    public int Exported { get; private set; }
    public string Status {
        get { return generation==0 ? "son en attente de la carte" :
            "son · "+models.Count+" modèles · "+rows.Count+" événements retenus"; }
    }

    sealed class Model {
        public string Name, Owner, Family, Automatic, Role, Origin, Rules, Others, Files;
        public float Gain, Range, Half;
        public int Flags, Layers, Layer;
        public bool Selected;
        public int Requests, Voices, Positive, Quiet, Excluded, Readings;
        public List<string> Alerts=new List<string>();
    }
    sealed class Reading {
        public double Time;
        public Model Model;
        public byte[] Data;
    }

    public SoundCapture(string key,Settings cfg,ProcessStartInfo start) {
        config=cfg;
        string name=key+"-sound";
        file=MemoryMappedFile.CreateNew(name,Events+Capacity*EventSize,MemoryMappedFileAccess.ReadWrite);
        view=file.CreateViewAccessor();
        view.Write(0,0x31444E53);
        view.Write(4,2);
        start.EnvironmentVariables["OBF2_SOUND_MONITOR"]=name;
    }
    public void Dispose() { view.Dispose(); file.Dispose(); }
    public void Trim(double since) {
        while(rows.Count>0 && rows.Peek().Time<since) rows.Dequeue();
    }

    static string Text(byte[] b,int at,int max) {
        int n=0;
        while(n<max && b[at+n]!=0) n++;
        string s=Encoding.UTF8.GetString(b,at,n).Replace('\\','/');
        // Keep only game-relative names. Discard paths outside game data and control characters.
        if(s.IndexOf("..",StringComparison.Ordinal)>=0 || Regex.IsMatch(s,@"(^|[,\s=:/])([A-Za-z]:|/|[Uu]sers/)|[\x00-\x1f]"))
            return "[masqué]";
        return s;
    }
    static string Number(double n) { return n.ToString("0.#####",CultureInfo.InvariantCulture); }
    static string Field(string s) {
        if(s.Length>0 && "=+-@".IndexOf(s[0])>=0) s="'"+s;
        return "\""+s.Replace("\"","\"\"")+"\"";
    }
    static bool Contains(string s,string term) {
        return s.IndexOf(term,StringComparison.OrdinalIgnoreCase)>=0;
    }
    static void Add(IDictionary<string,List<Model>> index,string key,Model m) {
        List<Model> group;
        if(!index.TryGetValue(key,out group)) index[key]=group=new List<Model>();
        group.Add(m);
    }

    // Only analyse the template graph once per published generation. Filters apply
    // afterwards so an unselected sibling can still explain a surprising result.
    void Analyse() {
        var pairs=new Dictionary<string,List<Model>>(StringComparer.OrdinalIgnoreCase);
        var distances=new Dictionary<string,List<Model>>(StringComparer.OrdinalIgnoreCase);
        var rules=new Dictionary<string,List<Model>>(StringComparer.OrdinalIgnoreCase);
        foreach(Model m in models.Values) {
            if((m.Flags&1)!=0) m.Alerts.Add("Doute · chemin seul");
            if((m.Flags&2)!=0) m.Alerts.Add("Doute · projectile absent ou non résolu");
            if((m.Flags&4)!=0) m.Alerts.Add("Conflit · familles concurrentes");
            if((m.Flags&8)!=0) m.Alerts.Add("Conflit · candidats de même priorité");
            if((m.Flags&16)!=0) m.Alerts.Add("Recouvrement · plusieurs règles pour le même paramètre");
            if((m.Flags&32)!=0) m.Alerts.Add("Doute · rôle inconnu");
            if((m.Flags&64)!=0) m.Alerts.Add("Limite · champ tronqué");
            if((m.Flags&128)!=0) m.Alerts.Add("Doute · couches du même tir de familles différentes");
            if(m.Family=="other") m.Alerts.Add("Doute · famille inconnue");
            if(m.Others!="" && (m.Flags&4)==0) m.Alerts.Add("Information · propriétaires concurrents");
            if((m.Role=="shot" || m.Role=="unknown") && Regex.IsMatch(m.Name,@"(?i)_fire[13]p(_|$)"))
                Add(pairs,Regex.Replace(m.Name,@"(?i)_fire[13]p(?=_|$)","_fire"),m);
            // A naming resemblance is only a lead. Ignore handling/rotation/casing siblings.
            if(Regex.IsMatch(m.Name,@"(?i)^s_e_muzz_.+_start$") &&
               !Regex.IsMatch(m.Files,@"(?i)shellcasing|/prone/"))
                Add(distances,Regex.Replace(m.Name,@"(?i)_dist[0-9]+(?=_start$)",""),m);
            foreach(string rule in m.Rules.Split(new[]{" | "},StringSplitOptions.RemoveEmptyEntries))
                Add(rules,rule,m);
        }
        foreach(var group in pairs.Values)
            Mismatch(group,"Doute · tir 1P et 3P classé différemment");
        foreach(var group in distances.Values)
            Mismatch(group,"Doute · variantes proches et lointaines à comparer");
        foreach(var pair in rules)
            if(pair.Value.Count>=32 || pair.Key.EndsWith(":*"))
                foreach(Model m in pair.Value) m.Alerts.Add("Doute · règle large ("+pair.Value.Count+" modèles)");
    }
    static void Mismatch(List<Model> group,string warning) {
        if(group.Exists(m=>m.Family!=group[0].Family))
            foreach(Model m in group) m.Alerts.Add(warning);
    }

    bool ReadCatalog(int stamp) {
        int count=view.ReadInt32(12);
        int used=view.ReadInt32(36);
        if(count<0 || count>MaxModels || used<0 || used>Events-Strings) return false;
        int lost=view.ReadInt32(16);
        byte[] buffer=new byte[count*EntrySize];
        if(count!=0) view.ReadArray(Header,buffer,0,buffer.Length);
        byte[] text=new byte[used];
        if(used!=0) view.ReadArray(Strings,text,0,used);
        Thread.MemoryBarrier();
        if(view.ReadInt32(8)!=stamp) return false;
        // Never attach an old observation to a template at a recycled address.
        if(generation!=0) { prior+=rows.Count; rows.Clear(); }
        generation=stamp;
        omitted=lost;
        models.Clear();
        for(int p=0;p<buffer.Length;p+=EntrySize) {
            int at=BitConverter.ToInt32(buffer,p+36);
            int end=p+EntrySize==buffer.Length ? used : BitConverter.ToInt32(buffer,p+EntrySize+36);
            if(at<0 || end>used || end<=at) { omitted++; continue; }
            string[] fields=new string[9];
            for(int i=0;i<fields.Length;i++) {
                int zero=Array.IndexOf(text,(byte)0,at,end-at);
                if(zero<0) break;
                fields[i]=Text(text,at,zero-at);
                at=zero+1;
            }
            if(fields[8]==null || at!=end) { omitted++; continue; }
            var m=new Model {
                Flags=BitConverter.ToInt32(buffer,p+8), Layers=BitConverter.ToInt32(buffer,p+12),
                Gain=BitConverter.ToSingle(buffer,p+16), Range=BitConverter.ToSingle(buffer,p+20),
                Half=BitConverter.ToSingle(buffer,p+24), Layer=BitConverter.ToInt32(buffer,p+28),
                Name=fields[0], Owner=fields[1], Family=fields[2], Automatic=fields[3],
                Role=fields[4], Origin=fields[5], Rules=fields[6], Others=fields[7], Files=fields[8]
            };
            m.Selected=(config.SoundFamily=="" || String.Equals(m.Family,config.SoundFamily,StringComparison.OrdinalIgnoreCase))
                && (Contains(m.Name,config.SoundObject) || Contains(m.Owner,config.SoundObject)
                    || Contains(m.Files,config.SoundObject));
            models[BitConverter.ToInt64(buffer,p)]=m;
        }
        Analyse();
        return true;
    }

    public void Drain(long origin) {
        int stamp=view.ReadInt32(8);
        Thread.MemoryBarrier();
        if(stamp==0 || (stamp&1)!=0 || (stamp!=generation && !ReadCatalog(stamp))) return;
        long last=view.ReadInt64(24);
        busy=view.ReadInt32(20);
        Thread.MemoryBarrier();
        if(last-next>=Capacity) { overwritten+=last-next+1-Capacity; next=last+1-Capacity; }
        for(;next<=last;next++) {
            int p=Events+(int)((next-1)%Capacity)*EventSize;
            if(view.ReadInt64(p)!=next) { overwritten++; continue; }
            Thread.MemoryBarrier();
            byte[] b=new byte[EventSize];
            view.ReadArray(p,b,0,b.Length);
            Thread.MemoryBarrier();
            if(view.ReadInt64(p)!=next) { overwritten++; continue; }
            if(BitConverter.ToInt32(b,80)!=generation) { prior++; continue; }
            Model m;
            int stage=BitConverter.ToInt32(b,32);
            if(stage<0 || stage>=Stages.Length) { skipped++; continue; }
            if(!models.TryGetValue(BitConverter.ToInt64(b,16),out m)) {
                skipped++;
                continue;
            }
            if(!m.Selected) continue;
            double t=(BitConverter.ToInt64(b,8)-origin)/(double)Stopwatch.Frequency;
            if(rows.Count>=Limit) { rows.Dequeue(); trimmed++; }
            rows.Enqueue(new Reading {Time=t,Model=m,Data=b});
        }
    }

    static StreamWriter Writer(ZipArchive z,string name) {
        return new StreamWriter(z.CreateEntry(name,CompressionLevel.Fastest).Open(),new UTF8Encoding(false));
    }
    public void Export(ZipArchive z,double since,double end) {
        foreach(Model m in models.Values) m.Requests=m.Voices=m.Positive=m.Quiet=m.Excluded=m.Readings=0;
        int total=0, unavailable=0, notLoaded=0, failed=0, expired=0;
        using(var w=Writer(z,"SoundEvents.csv")) {
            w.WriteLine("t_s,frame_audio,template,owner,family,role,stage,file,index,delay_frames,distance_m,layer_gain,source_gain,range_scale,bass_setting,obstruction,reverb_setting,priority,shock_peak,shock_cover");
            foreach(Reading r in rows) {
                if(r.Time<since || r.Time>end) continue;
                byte[] b=r.Data;
                Model m=r.Model;
                int stage=BitConverter.ToInt32(b,32), delay=BitConverter.ToInt32(b,44);
                if(stage==0 || stage==1 || stage==UnavailableSlot || stage==NotLoaded) m.Requests++;
                if(stage==1) failed++;
                if(stage==UnavailableSlot) unavailable++;
                if(stage==NotLoaded) notLoaded++;
                if(stage==SlotExpired) expired++;
                if(stage==8) m.Voices++;
                if(stage==3) m.Excluded++;
                if(stage==12) {
                    if(BitConverter.ToSingle(b,56)>0 && BitConverter.ToSingle(b,52)>0) m.Positive++;
                    else m.Quiet++;
                }
                m.Readings++;
                total++;
                w.Write(String.Join(",",Number(r.Time),BitConverter.ToInt32(b,36).ToString(),Field(m.Name),
                    Field(m.Owner),Field(m.Family),Field(m.Role),Stages[stage],Field(Text(b,84,108)),
                    BitConverter.ToInt32(b,40).ToString(),delay<0?"":delay.ToString()));
                // [CHOSEN, not recovered] #16. Preserve the existing event layout and column meanings.
                for(int p=48;p<=84;p+=4) {
                    w.Write(",");
                    if(stage==15 ? (p>48 && p<80) : p>=80) continue;
                    int offset=p==80 ? 52 : p==84 ? 68 : p;
                    float v=BitConverter.ToSingle(b,offset);
                    if(v!=-1 && !float.IsNaN(v) && !float.IsInfinity(v)) w.Write(Number(v));
                }
                w.WriteLine();
            }
        }
        var groups=new SortedDictionary<string,List<Model>>(StringComparer.Ordinal);
        int selected=0;
        using(var w=Writer(z,"SoundClasses.csv")) {
            w.WriteLine("template,owner,family,automatic,role,origin,rules,rejected,gain_scale,range_scale,half_m,layer,layers,requests,voices,positive_levels,zero_levels,other_layer,events,files");
            foreach(Model m in models.Values) {
                if(!m.Selected) continue;
                selected++;
                w.WriteLine(String.Join(",",Field(m.Name),Field(m.Owner),Field(m.Family),Field(m.Automatic),
                    Field(m.Role),Field(m.Origin),Field(m.Rules),Field(m.Others),Number(m.Gain),Number(m.Range),
                    Number(m.Half),m.Layer<0?"":(m.Layer+1).ToString(),m.Layers.ToString(),m.Requests.ToString(),
                    m.Voices.ToString(),m.Positive.ToString(),m.Quiet.ToString(),m.Excluded.ToString(),
                    m.Readings.ToString(),Field(m.Files)));
                foreach(string alert in m.Alerts) Add(groups,alert,m);
            }
        }
        using(var w=Writer(z,"SoundWarnings.log")) {
            w.WriteLine("Diagnostic sonore local · {0} modèles retenus sur {1} · {2} événements",selected,models.Count,total);
            w.WriteLine("Objet [{0}] · famille [{1}] · génération {2}",config.SoundObject,config.SoundFamily,generation);
            w.WriteLine("Modèles omis {0} · écrasés {1} · occupé {2} · sans modèle {3} · limite historique {4} · génération précédente {5}",
                omitted,overwritten,busy,skipped,trimmed,prior);
            w.WriteLine("Indices indisponibles {0} · retirés après demande {1} · fichiers non chargés {2} · échecs de chargement {3}",unavailable,expired,notLoaded,failed);
            if(generation==0) w.WriteLine("Aucun catalogue reçu. Vérifier la version du client et le chargement de la carte.");
            w.WriteLine("Un doute n'établit pas une erreur. Les niveaux positifs sont mesurés à la source, avant la sortie physique.");
            foreach(var pair in groups) {
                w.WriteLine();
                w.WriteLine("[{0}] {1}",pair.Key,pair.Value.Count);
                pair.Value.Sort((a,b)=>a.Voices!=b.Voices ? b.Voices.CompareTo(a.Voices) :
                    a.Requests!=b.Requests ? b.Requests.CompareTo(a.Requests) : String.CompareOrdinal(a.Name,b.Name));
                foreach(Model m in pair.Value)
                    w.WriteLine("{0} | {1} | {2} -> {3} | {4} | demandes {5} | voix {6} | niveaux positifs {7} | couches écartées {8}",
                        m.Name,m.Owner,m.Automatic,m.Family,m.Origin,m.Requests,m.Voices,m.Positive,m.Excluded);
            }
        }
        Exported=total;
    }
}
