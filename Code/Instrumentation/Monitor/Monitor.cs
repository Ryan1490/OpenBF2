// [CHOSEN, not recovered] https://github.com/Ryan1490/OpenBF2/issues/1
// Windows x64, .NET Framework 4.8. No external runtime packages.
using System;
using System.IO;
using System.IO.Compression;
using System.IO.MemoryMappedFiles;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Threading;
using System.Text;
using System.Text.RegularExpressions;

struct Row {
    public float[] Detail;
    public string Template;
    public double T;
    public uint Frame, Kind, Flags;
    public double Value;
}

sealed class History {
    public SoundCapture Audio;
    const int Capacity=8192, Limit=200000;
    readonly Queue<Row> rows=new Queue<Row>();
    Row priorHealth, priorHit;
    readonly SortedDictionary<string,uint> catalog=new SortedDictionary<string,uint>(StringComparer.Ordinal);
    readonly Dictionary<string,Row> priorValues=new Dictionary<string,Row>();
    static string Key(string name) { return name=="player.hitFromDirection"?name:"hud."+name; }
    static void WriteValue(StringBuilder output,Row row,double at,bool initial) {
        string value=row.Kind==30?((float)row.Value).ToString("R",CultureInfo.InvariantCulture):
            unchecked((int)row.Flags).ToString(CultureInfo.InvariantCulture);
        output.AppendLine(Number(at)+","+(initial?"":row.Frame.ToString())+","+Key(row.Template)+","+value+","+(initial?"1":"0"));
    }
    bool? currentFocus;
    bool priorFocus;
    public long Origin { get { return origin; } }

    public void Focus(bool active,double time) {
        if(currentFocus==active) return;
        currentFocus=active;
        Add(new Row {T=time,Kind=active?12u:13u});
    }
    readonly long origin=Stopwatch.GetTimestamp();
    long next=1, overwritten, invalid, trimmed, busy;
    public double Now { get { return (Stopwatch.GetTimestamp()-origin)/(double)Stopwatch.Frequency; } }
    public long Received { get { return next-1-overwritten-invalid; } }
    public void Add(Row row) {
        if(rows.Count>=Limit) { Remember(rows.Dequeue()); trimmed++; }
        rows.Enqueue(row);
    }
    public void Local(uint kind,double value) { Add(new Row {T=Now,Kind=kind,Value=value}); }
    void Remember(Row row) {
        if(row.Kind>=28 && row.Kind<=30) priorValues[row.Template]=row;
        if(row.Kind==12 || row.Kind==13) priorFocus=row.Kind==12;
        if(row.Kind==4) { priorHealth=new Row(); priorHit=new Row(); }
        if(row.Kind==2) priorHealth=row;
        if(row.Kind==3) priorHit=row;
    }
    public void Trim(double since) {
        if(Audio!=null) Audio.Trim(since);
        while(rows.Count>0 && rows.Peek().T<since) Remember(rows.Dequeue());
    }

    public void Drain(MemoryMappedViewAccessor view) {
        if(Audio!=null) Audio.Drain(origin);
        long end=view.ReadInt64(16);
        Thread.MemoryBarrier();
        busy=view.ReadInt64(24);
        if(end-next>=Capacity) {
            overwritten+=end-next+1-Capacity;
            next=end+1-Capacity;
        }
        for(; next<=end; ++next) {
            long offset=32+((next-1)%Capacity)*128;
            if(view.ReadInt64(offset)!=next) { overwritten++; continue; }
            Thread.MemoryBarrier();
            Row r=new Row {
                T=(view.ReadInt64(offset+8)-origin)/(double)Stopwatch.Frequency,
                Frame=view.ReadUInt32(offset+16), Kind=view.ReadUInt32(offset+20),
                Value=view.ReadSingle(offset+24), Flags=view.ReadUInt32(offset+28)
            };
            bool detail=(r.Kind>=14 && r.Kind<=26) || r.Kind==31 || r.Kind==32 || r.Kind==33;
            bool valid=true;
            bool watch=r.Kind>=27 && r.Kind<=30;
            if(watch) {
                byte[] key=new byte[64];
                view.ReadArray(offset+32,key,0,key.Length);
                r.Template=Encoding.ASCII.GetString(key).TrimEnd('\0');
                valid=Config.Watching && Regex.IsMatch(r.Template,@"\A[A-Za-z0-9_.]{1,63}\z") &&
                    (r.Kind==27?(r.Flags>=1 && r.Flags<=3):Config.Watch.Contains(r.Template)) &&
                    (r.Kind!=28 || r.Flags<=1);
            }
            if(detail) {
                r.Detail=new float[16];
                view.ReadArray(offset+32,r.Detail,0,16);
                foreach(float v in r.Detail) if(float.IsNaN(v) || float.IsInfinity(v)) valid=false;
                if(r.Kind==33 && ((Config.Mask&1024)==0 || r.Value<0 || r.Value>=7 || r.Value!=Math.Truncate(r.Value))) valid=false;
                if(r.Kind==32 && ((Config.Mask&1024)==0 || r.Value<0 || r.Value>=MotionPhases.Length || r.Value!=Math.Truncate(r.Value))) valid=false;
                if(r.Kind==31 && ((Config.Mask&1024)==0 || r.Value<0 || r.Value>=ArmorEvents.Length || r.Value!=Math.Truncate(r.Value))) valid=false;
                if(r.Kind==21 && (r.Value<1 || r.Value>3 || r.Value!=Math.Truncate(r.Value))) valid=false;
                if(r.Kind==25 && (r.Detail[2]<0 || r.Detail[2]>=QuadStates.Length || r.Detail[2]!=Math.Truncate(r.Detail[2]))) valid=false;
                if(r.Kind==16 || r.Kind==18 || r.Kind==22 || r.Kind==25 || r.Kind==31) {
                    if(r.Kind!=31 && (r.Value<0 || r.Value>(r.Kind==22?65535:4) || r.Value!=Math.Truncate(r.Value))) valid=false;
                    byte[] name=new byte[32];
                    view.ReadArray(offset+96,name,0,32);
                    r.Template=Regex.Replace(Encoding.ASCII.GetString(name).TrimEnd('\0'),"[^a-zA-Z0-9_.]","_");
                }
            }
            Thread.MemoryBarrier();
            if(view.ReadInt64(offset)!=next) { overwritten++; continue; }
            if(!valid || r.Kind<1 || (r.Kind>5 && !detail && !watch) || r.T<0 || Double.IsNaN(r.Value) || Double.IsInfinity(r.Value)) { invalid++; continue; }
            if(r.Kind==27) {
                if(catalog.Count<4096 || catalog.ContainsKey(r.Template)) catalog[r.Template]=r.Flags;
                else invalid++;
                continue;
            }
            Add(r);
        }
    }

    static readonly string[] MotionPhases={"enter","dragged","impulse","integrated","damped"};
    static readonly string[] ArmorEvents={"before_wreck","after_wreck","step","remove_request","select",
        "create_failed","started","stop_request","blocked","duplicate","suppressed","no_group",
        "before_message","after_message","created","no_table","hp"};
    static string Flag(bool b) { return b?"true":"false"; }
    static string Number(double n) { return n.ToString("0.######",CultureInfo.InvariantCulture); }
    static void Write(ZipArchive z,string name,string text) {
        using(var file=new StreamWriter(z.CreateEntry(name,CompressionLevel.Fastest).Open(),new UTF8Encoding(false)))
            file.Write(text);
    }
    static readonly string[] Decisions={"accepted","fade_zero","disabled","predicate","no_geometry"};
    static void WriteVisibility(StringBuilder csv,Row r) {
        float[] d=r.Detail;
        bool camera=r.Kind==14, grid=r.Kind==15, vehicle=r.Kind==16;
        bool position=vehicle || (camera && d[10]!=0);
        bool measured=vehicle && r.Value<=1;
        double x=d[3]-d[0], y=d[4]-d[1], z=d[5]-d[2];
        csv.AppendLine(String.Join(",",new string[]{
            Number(r.T),r.Frame.ToString(),camera?"camera":grid?"grid":"vehicle",
            camera?"":Number(d[9]),camera?"":Number(d[10]),
            Number(d[0]),Number(d[1]),Number(d[2]),Number(d[6]),
            camera?Number(d[7]):"",camera?Number(d[8]):"",
            camera?Number(d[12]):"",camera?Number(d[13]):"",camera?Number(d[14]):"",
            grid?r.Flags.ToString():"",vehicle?r.Flags.ToString():"",r.Template,
            position?Number(d[3]):"",position?Number(d[4]):"",position?Number(d[5]):"",
            position?Number(Math.Sqrt(x*x+y*y+z*z)):"",
            vehicle?Decisions[(int)r.Value]:"",measured?Number(d[7]):"",
            measured?Number(d[8]):"",measured?Number(d[11]):""
        }));
    }
    static readonly string[] Reasons={"","binary_predicate","quad_predicate","frustum"};
    static void WriteStage(StringBuilder csv,Row r) {
        var d=r.Detail;
        var fields=new string[15];
        fields[0]=Number(r.T);
        fields[1]=r.Frame.ToString();
        if(r.Kind==18) {
            fields[2]="control";
            fields[3]=Number(r.Value);
            if(d[0]!=0) {
                fields[4]=r.Flags.ToString();
                fields[5]=r.Template;
                for(int i=0;i<3;i++) fields[6+i]=Number(d[1+i]);
            }
        } else if(r.Kind==19) {
            fields[2]="spatial";
            for(int i=0;i<6;i++) fields[9+i]=Number(d[i]);
        } else {
            fields[2]="terrain";
        }
        csv.AppendLine(String.Join(",",fields)+","+(r.Kind==20?r.Flags.ToString():""));
    }
    static void WriteBot(StringBuilder csv,Row r,Dictionary<int,Row> last) {
        int id=(int)r.Value;
        var d=r.Detail;
        bool position=d[2]!=0;
        Row old;
        string speed="";
        if(position && d[1]!=0 && last.TryGetValue(id,out old) && old.Detail[1]!=0 &&
           old.Detail[2]!=0 && old.Flags==r.Flags && old.Detail[0]==d[0] && old.Template==r.Template &&
           r.T>old.T && r.T-old.T<=1.5) {
            double x=d[3]-old.Detail[3], y=d[4]-old.Detail[4], z=d[5]-old.Detail[5];
            speed=Number(Math.Sqrt(x*x+y*y+z*z)/(r.T-old.T));
        }
        last[id]=r;
        csv.AppendLine(String.Join(",",new[]{Number(r.T),r.Frame.ToString(),id.ToString(),Number(d[0]),Number(d[1]),
            position?r.Flags.ToString():"",r.Template,position?Number(d[3]):"",position?Number(d[4]):"",
            position?Number(d[5]):"",speed,d[6]< -1?"":Number(d[6]),d[6]< -1?"":Number(d[7])}));
    }
    static readonly string[] QuadStates={"missing","no_handle","other_tree","unvisited","pruned","predicate","hidden","selected","duplicate"};
    static void WriteQuad(StringBuilder csv,Row r) {
        float[] d=r.Detail;
        csv.Append(Number(r.T)).Append(',').Append(r.Frame);
        for(int i=0;i<(r.Kind==24?14:16);++i) {
            if(r.Kind==25 && i==2)
                csv.Append(',').Append(r.Flags).Append(',').Append(r.Template).Append(',').Append(QuadStates[(int)d[2]]);
            else csv.Append(',').Append(Number(d[i]));
        }
        csv.AppendLine();
    }
    public Settings Config=new Settings();
    public void Save(string dir,string source,string reason,int code,double since,string build,Video video=null) {
        double end=Now;
        string utc=DateTime.UtcNow.ToString("o");
        Trim(since);
        Directory.CreateDirectory(dir);
        string id=DateTime.UtcNow.ToString("yyyyMMdd-HHmmss-fff")+"-"+Guid.NewGuid().ToString("N").Substring(0,8);
        string dest=Path.Combine(dir,"OpenBF2-"+id+".zip");
        var events=new StringBuilder();
        var values=new StringBuilder("t,f,variable,value,initial\n");
        foreach(Row value in priorValues.Values) WriteValue(values,value,Math.Max(0,since),true);
        var functional=new StringBuilder("t,f,object_id,system,hull,health,previous_stage,stage,factor,disabled_s,tick,ai_policy,remaining_s,sound_handles,effect_ids\n");
        string[] systems={"Engine","Rotation","Elevation","Steering","Transmission","Aero","Electric"};
        int motionRows=0;
        var motion=new StringBuilder("t,f,object_id,phase,vx,vy,vz,ax,ay,az,fx,fy,fz,ix,iy,iz,contact,dt,damping,tick\n");
        int armorRows=0;
        var armor=new StringBuilder("t,f,object_id,event,template,previous_hp,hp,threshold,effect_id,vx,vy,vz,wx,wy,wz,sleeping,spectacular,pending,server,tick\n");
        var frames=new StringBuilder("t,f,interval_ms,focused,included\n");
        var process=new StringBuilder("t,working_set_mib,cpu_percent,focused\n");
        double last=-1, peak=0, slowest=0, activeMs=0;
        int intervals=0;
        bool focused=!Config.Focus || priorFocus, continuous=false;
        int count=0, changes=0, markers=0;
        var visibility=new StringBuilder("t,f,kind,pass,collision,cam_x,cam_y,cam_z,far,fov,setting,axis_z_x,axis_z_y,axis_z_z,candidates,object_id,template,x,y,z,distance,decision,fade,radius,threshold_sq\n");
        int visibilityRows=0;
        var stages=new StringBuilder("t,f,kind,changed,object_id,template,x,y,z,pass,collision,binary,quad,outside,bypass,batches\n");
        var rejections=new StringBuilder("t,f,pass,collision,object_id,reason\n");
        int stageRows=0, rejectionRows=0;
        int quadRows=0, planeRows=0, trackedRows=0;
        long quadClipped=0;
        var frustum=new StringBuilder("t,f,pass,collision,plane,dirty,a,b,ax,ay,az,bx,by,bz,fov,aspect,near,far\n");
        int frustumRows=0;
        var quad=new StringBuilder("t,f,pass,collision,root,registered,placements,planes,predicated,tested,pruned,fully_inside,duplicates,predicate_rejects,hidden,direct,retest,clipped\n");
        var planes=new StringBuilder("t,f,pass,collision,plane,nx,ny,nz,d,pruned,cam_x,cam_y,cam_z,root_x,root_z,root_radius\n");
        var tracked=new StringBuilder("t,f,pass,collision,object_id,last_template,state,placements,blocked,plane,margin,node_x,node_z,node_radius,stored_x,stored_y,stored_z,radius,current_x,current_z\n");
        var bots=new StringBuilder("t,f,player_id,team,alive,object_id,template,x,y,z,speed,behaviour,behaviour_age_ms\n");
        var lastBot=new Dictionary<int,Row>();
        int botRows=0;
        long omitted=0;
        // Include the last known HUD state even when no signal changed in this window.
        if(priorHealth.Kind==2)
            events.AppendLine("{\"t\":"+Number(since)+",\"f\":null,\"c\":\"hud\",\"e\":\"initial_health\",\"ratio\":"+Number(priorHealth.Value)+",\"blink\":"+Flag((priorHealth.Flags&1)!=0)+",\"killed\":"+Flag((priorHealth.Flags&2)!=0)+"}");
        if(priorHit.Kind==3)
            events.AppendLine("{\"t\":"+Number(since)+",\"f\":null,\"c\":\"hud\",\"e\":\"initial_hit\",\"visible\":"+Flag(priorHit.Flags!=0)+"}");
        foreach(Row r in rows) {
            if(r.T<since) continue;
            if(r.Kind>=28 && r.Kind<=30) { WriteValue(values,r,r.T,false); continue; }
            if(r.Kind==33) {
                functional.Append(Number(r.T)).Append(',').Append(r.Frame).Append(',').Append(r.Flags)
                    .Append(',').Append(systems[(int)r.Value]);
                for(int i=0;i<11;i++) functional.Append(',').Append(Number(r.Detail[i]));
                functional.AppendLine();
                continue;
            }
            if(r.Kind==32) {
                motion.Append(Number(r.T)).Append(',').Append(r.Frame).Append(',').Append(r.Flags)
                    .Append(',').Append(MotionPhases[(int)r.Value]);
                foreach(float v in r.Detail) motion.Append(',').Append(Number(v));
                motion.AppendLine(); motionRows++;
                continue;
            }
            if(r.Kind==31) {
                armor.Append(Number(r.T)).Append(',').Append(r.Frame).Append(',').Append(r.Flags)
                    .Append(',').Append(ArmorEvents[(int)r.Value]).Append(',').Append(r.Template);
                for(int i=0;i<16;++i) {
                    if(i==3) {
                        uint effectId=(uint)r.Detail[3]+((uint)r.Detail[4]<<16);
                        armor.Append(',').Append(effectId);
                        ++i;
                    } else armor.Append(',').Append(Number(r.Detail[i]));
                }
                armor.AppendLine(); armorRows++;
                continue;
            }
            if(r.Kind==17) { omitted+=r.Flags; continue; }
            if(r.Kind==22) { WriteBot(bots,r,lastBot); botRows++; continue; }
            if(r.Kind==23) { WriteQuad(quad,r); quadRows++; quadClipped+=(long)r.Detail[15]; continue; }
            if(r.Kind==24) { WriteQuad(planes,r); planeRows++; continue; }
            if(r.Kind==25) { WriteQuad(tracked,r); trackedRows++; continue; }
            if(r.Kind==26) { WriteQuad(frustum,r); frustumRows++; continue; }
            if(r.Kind==21) {
                rejections.AppendLine(Number(r.T)+","+r.Frame+","+Number(r.Detail[0])+","+Number(r.Detail[1])+","+r.Flags+","+Reasons[(int)r.Value]);
                rejectionRows++;
                continue;
            }
            if(r.Kind>=18 && r.Kind<=20) { WriteStage(stages,r); stageRows++; continue; }
            if(r.Kind>=14 && r.Kind<=16) { WriteVisibility(visibility,r); visibilityRows++; continue; }
            string t=Number(r.T);
            if(r.Kind==12 || r.Kind==13) {
                focused=r.Kind==12;
                continuous=false;
                if(!Config.Focus) continue;
            }
            if(r.Kind==1) {
                double dt=last<0?0:1000*(r.T-last);
                bool include=continuous && focused && dt>0;
                frames.AppendLine(t+","+r.Frame+","+(last<0?"":Number(dt))+","+(Config.Focus?(focused?"1":"0"):"")+","+(include?1:0));
                if(include) {
                    activeMs+=dt;
                    intervals++;
                    slowest=Math.Max(slowest,dt);
                }
                continuous=focused;
                last=r.T;
                count++;
                continue;
            }
            if(r.Kind==6) {
                process.AppendLine(t+","+Number(r.Value)+","+Number(r.Flags/100.0)+","+(Config.Focus?(focused?"1":"0"):""));
                peak=Math.Max(peak,r.Value);
                continue;
            }
            string cat="hud", name="", fields="";
            switch(r.Kind) {
                case 2: name="health"; fields=",\"ratio\":"+Number(r.Value)+",\"blink\":"+Flag((r.Flags&1)!=0)+",\"killed\":"+Flag((r.Flags&2)!=0); break;
                case 3: name="hit"; fields=",\"visible\":"+Flag(r.Flags!=0); break;
                case 4: name="spawn"; break;
                case 5: name="death"; break;
                case 7: cat="monitor"; name="marker"; markers++; break;
                case 8: cat="engine"; name="assertion"; break;
                case 9: cat="engine"; name="crash"; break;
                case 10: cat="engine"; name="warning"; break;
                case 11: cat="engine"; name="error"; break;
                case 12: cat="monitor"; name="focus_gained"; break;
                case 13: cat="monitor"; name="focus_lost"; break;
            }
            if(cat=="hud") changes++;
            events.AppendLine("{\"t\":"+t+",\"f\":"+(cat=="hud"?r.Frame.ToString():"null")+",\"c\":\""+cat+"\",\"e\":\""+name+"\""+fields+"}");
        }
        string fps=activeMs>0?Number(1000*intervals/activeMs):"n/a";
        using(var fs=new FileStream(dest+".part",FileMode.CreateNew,FileAccess.Write))
        using(var z=new ZipArchive(fs,ZipArchiveMode.Create)) {
            int pictures=video==null?0:video.Export(z,since,end);
            if(Audio!=null) Audio.Export(z,since,end);
            string videoState=video==null?"disabled":video.State;
            Write(z,"manifest.json","{\"schema\":3,\"visibilityRows\":"+visibilityRows+",\"visibilityOmitted\":"+omitted+",\"source\":\""+source+"\",\"reason\":\""+reason+"\",\"utc\":\""+utc+"\",\"build\":\""+build+"\",\"exitCode\":"+(reason=="exit"?code.ToString():"null")+
                ",\"monitorVersion\":\"5.1.1\",\"watchHz\":"+Config.Hz+",\"changesOnly\":"+Flag(Config.Changes)+",\"engineMask\":"+Config.Mask+",\"motionRows\":"+motionRows+",\"armorRows\":"+armorRows+",\"botRows\":"+botRows+",\"stageRows\":"+stageRows+",\"rejectionRows\":"+rejectionRows+
                ",\"quadRows\":"+quadRows+",\"planeRows\":"+planeRows+",\"trackedRows\":"+trackedRows+",\"quadClipped\":"+quadClipped+
                ",\"sound\":"+Flag(Audio!=null)+",\"soundRows\":"+(Audio==null?0:Audio.Exported)+
                ",\"video\":\""+videoState+"\",\"videoFrames\":"+pictures+
                ",\"activeIntervals\":"+intervals+",\"activeMs\":"+Number(activeMs)+",\"maxActiveMs\":"+(intervals==0?"null":Number(slowest))+",\"activeFps\":"+(intervals==0?"null":fps)+
                ",\"start\":"+Number(Math.Max(0,since))+",\"end\":"+Number(end)+",\"frames\":"+count+",\"hudEvents\":"+changes+",\"received\":"+Received+",\"overwritten\":"+overwritten+",\"busyDrops\":"+busy+",\"invalid\":"+invalid+",\"capacityDrops\":"+trimmed+"}");
            Write(z,"events.jsonl",events.ToString());
            if(Config.Watching) {
                var variables=new StringBuilder("variable,type,selected\n");
                string[] types={"unknown","bool","int","float"};
                foreach(var pair in catalog)
                    variables.AppendLine(Key(pair.Key)+","+types[pair.Value]+","+(Config.Watch.Contains(pair.Key)?"1":"0"));
                foreach(string key in Config.Watch)
                    if(!catalog.ContainsKey(key)) variables.AppendLine(Key(key)+",unknown,1");
                Write(z,"variables.csv",variables.ToString());
                Write(z,"watch.csv",values.ToString());
            }
            if((Config.Mask&1024)!=0) {
                Write(z,"armor.csv",armor.ToString());
                Write(z,"motion.csv",motion.ToString());
                Write(z,"functional_damage.csv",functional.ToString());
            }
            if(Config.Frames) Write(z,"frames.csv",frames.ToString());
            if(botRows>0) Write(z,"bots.csv",bots.ToString());
            if(quadRows>0) Write(z,"quadtree.csv",quad.ToString());
            if(planeRows>0) Write(z,"planes.csv",planes.ToString());
            if(trackedRows>0) Write(z,"tracked.csv",tracked.ToString());
            if(frustumRows>0) Write(z,"frustum.csv",frustum.ToString());
            if(visibilityRows>0) Write(z,"visibility.csv",visibility.ToString());
            if(stageRows>0) Write(z,"stages.csv",stages.ToString());
            if(rejectionRows>0) Write(z,"rejections.csv",rejections.ToString());
            if(Config.ProcessStats) Write(z,"process.csv",process.ToString());
            Write(z,"summary.md","# OpenBF2 Monitor · "+source+"\n\n- Version "+build+"\n- Motif "+reason+"\n- Marqueurs "+markers+
                "\n- Vidéo "+videoState+" ("+pictures+" images)\n- Rendus enregistrés "+count+"\n- "+(Config.Focus?"Premier plan ":"Tous intervalles ")+fps+" i/s sur "+intervals+" intervalles, maximum "+(intervals==0?"n/a":Number(slowest))+" ms\n- Événements HUD "+changes+
                "\n- Bots "+botRows+" relevés, étapes "+stageRows+", rejets "+rejectionRows+
                "\n- QuadTree "+quadRows+" passes, "+trackedRows+" observations de véhicules, "+quadClipped+" dépassements des limites de recherche"+
                "\n- Visibilité "+visibilityRows+" lignes, "+omitted+" omissions par limite de collecte"+
                "\n- Mémoire résidente maximale échantillonnée "+Number(peak)+" Mio\n- Pertes de session "+(overwritten+busy+invalid+trimmed)+
                "\n\nTemps en secondes depuis le démarrage du collecteur. Les numéros d’image comptent les rendus réussis. Les journaux sont datés à la lecture.\n"+
                (Audio!=null?"\n- "+Audio.Exported+" événements sonores. Voir SoundWarnings.log, SoundClasses.csv et SoundEvents.csv\n":"")+
                (Received==0 && Audio==null?"\nAucun événement du canal principal. Vérifier la compilation et les catégories activées.\n":""));
        }
        File.Move(dest+".part",dest);
        Console.WriteLine("Archive : "+dest);
    }
}

// Only emit fixed categories. Never copy free text, paths or player identifiers.
sealed class LogTail {
    readonly string path;
    long pos;
    DateTime created;
    string pending="";
    public LogTail(string file) {
        path=file;
        var info=new FileInfo(file);
        if(info.Exists) { pos=info.Length; created=info.CreationTimeUtc; }
    }
    public void Read(History history) {
        try {
            var info=new FileInfo(path);
            if(!info.Exists) return;
            if(info.CreationTimeUtc!=created || info.Length<pos) { pos=0; pending=""; created=info.CreationTimeUtc; }
            if(info.Length==pos) return;
            using(var fs=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete)) {
                if(fs.Length-pos>65536) { pos=fs.Length-65536; pending=""; }
                fs.Position=pos;
                byte[] data=new byte[65536];
                int n=fs.Read(data,0,data.Length);
                pos=fs.Position;
                string[] lines=(pending+Encoding.ASCII.GetString(data,0,n)).Split('\n');
                pending=lines[lines.Length-1];
                if(pending.Length>4096) pending="";
                for(int i=0;i<lines.Length-1;i++) {
                    string line=lines[i].Trim();
                    if(line.Contains("[CRASH]")) history.Local(9,0);
                    else if(line.Contains("Debug assertion failed")) history.Local(8,0);
                    else if(line.StartsWith("WARNING",StringComparison.OrdinalIgnoreCase)) history.Local(10,0);
                    else if(line.StartsWith("ERROR",StringComparison.OrdinalIgnoreCase) || line.StartsWith("FATAL ERROR")) history.Local(11,0);
                }
            }
        } catch(IOException) {} catch(UnauthorizedAccessException) {}
    }
}

static class MonitorApp {
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window,out uint process);
    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int key);
    static bool Foreground(int pid) {
        uint fg;
        GetWindowThreadProcessId(GetForegroundWindow(),out fg);
        return fg==pid;
    }

    static int Run(string[] args) {
        string home=AppDomain.CurrentDomain.BaseDirectory;
        string config=Path.Combine(home,"Diagnostics.con"), profile=null, exe=null, data=null, mod="Aix_Extended", mode="normal";
        bool probe=false, windowed=false;
        for(int i=0;i<args.Length;i++) {
            switch(args[i]) {
                case "--config": config=Path.GetFullPath(args[++i]); break;
                case "--profile": profile=Path.GetFullPath(args[++i]); break;
                case "--game": exe=Path.GetFullPath(args[++i]); break;
                case "--data": data=Path.GetFullPath(args[++i]); break;
                case "--mod": mod=args[++i]; break;
                case "--windowed": windowed=true; break;
                case "--probe": probe=true; exe=Path.GetFullPath(args[++i]); mode=args[++i]; break;
                default: throw new ArgumentException("Argument inconnu : "+args[i]);
            }
        }
        if(!File.Exists(exe) || !String.Equals(Path.GetFileName(exe),probe?"obf2_monitor_probe.exe":"BF2.exe",StringComparison.OrdinalIgnoreCase))
            throw new ArgumentException("Utilisation : Monitor.exe --game <BF2.exe> --data <dossier> [--mod Aix_Extended] [--windowed]");
        if(probe) data=Path.GetDirectoryName(exe);
        if(!Directory.Exists(data) || !Regex.IsMatch(mod,@"^[a-zA-Z0-9_][a-zA-Z0-9_.-]*$")) throw new ArgumentException("Dossier ou mod invalide.");
        if(!probe && !Directory.Exists(Path.Combine(data,"mods",mod))) throw new ArgumentException("Mod introuvable.");
        Settings cfg=Settings.Read(config);
        if(profile!=null && cfg.Enabled && cfg.AllowWatch) cfg.Load(profile,true);
        var start=new ProcessStartInfo(exe,probe?(mode=="burst"?"burst":""):"+modPath mods/"+mod+(windowed?" +fullscreen 0 +szx 1920 +szy 1080":""));
        start.WorkingDirectory=data;
        start.UseShellExecute=false;
        start.EnvironmentVariables.Remove("OBF2_MONITOR");
        start.EnvironmentVariables.Remove("OBF2_HUD_WATCH");
        start.EnvironmentVariables.Remove("OBF2_SOUND_MONITOR");
        if(!cfg.Enabled) {
            Console.WriteLine("Diagnostic désactivé.");
            using(var game=Process.Start(start)) { if(probe) game.WaitForExit(); }
            return 0;
        }
        string output=Path.Combine(Path.GetDirectoryName(config),"sessions");
        Directory.CreateDirectory(output);
        string build="unknown";
        if(!probe) {
            using(var sha=System.Security.Cryptography.SHA256.Create())
            using(var input=File.OpenRead(exe))
                build=BitConverter.ToString(sha.ComputeHash(input)).Replace("-","");
        }
        string key=@"Local\OpenBF2Monitor-"+Guid.NewGuid().ToString("N");
        using(var mapping=MemoryMappedFile.CreateNew(key,32+8192*128,MemoryMappedFileAccess.ReadWrite))
        using(var audio=cfg.Sound ? new SoundCapture(key,cfg,start) : null)
        using(var view=mapping.CreateViewAccessor()) {
            view.Write(0,0x314d424f); view.Write(4,3); view.Write(8,8192);
            view.Write(12,cfg.Mask);
            start.EnvironmentVariables["OBF2_MONITOR"]=key;
            if(cfg.Watching) start.EnvironmentVariables["OBF2_HUD_WATCH"]=cfg.Hz+","+(cfg.Changes?"1":"0")+","+String.Join(",",cfg.Watch);
            var logs=new List<LogTail>();
            if(cfg.Logs && !probe) foreach(string f in new[]{"OpenBF2Client.log","RendDX9Rebuilt.log"})
                logs.Add(new LogTail(Path.Combine(data,f)));
            var history=new History {Config=cfg,Audio=audio};
            using(var game=Process.Start(start))
            using(var video=new Video(cfg,game.Id,history.Origin,probe)) {
                Console.WriteLine("Suivi du processus "+game.Id+(cfg.Hotkey?" · F10 pour marquer un incident":""));
                double lastSample=0, lastCpu=0, due=-1, begin=0, status=0;
                bool pressed=false;
                if(cfg.Focus) history.Focus(probe || Foreground(game.Id),0);
                if(probe && mode=="burst") game.WaitForExit();
                while(!game.HasExited) {
                    video.Poll();
                    history.Drain(view);
                    double now=history.Now;
                    bool focused=probe || ((cfg.Focus || cfg.Hotkey) && Foreground(game.Id));
                    if(cfg.Focus) history.Focus(focused,now);
                    history.Trim(due<0?now-cfg.History:begin);
                    if(now-lastSample>=1) {
                        if(cfg.ProcessStats) {
                            try {
                                game.Refresh();
                                double cpu=game.TotalProcessorTime.TotalSeconds;
                                double rate=Math.Max(0,(cpu-lastCpu)/(now-lastSample)/Environment.ProcessorCount);
                                history.Add(new Row {T=now,Kind=6,Value=game.WorkingSet64/1048576.0,Flags=(uint)Math.Round(rate*10000)});
                                lastCpu=cpu;
                            } catch(InvalidOperationException) {} catch(System.ComponentModel.Win32Exception) {}
                        }
                        foreach(var log in logs) log.Read(history);
                        lastSample=now;
                    }
                    if(now-status>=5) {
                        Console.WriteLine("{0:F0} s · {1} événements du canal principal{2}",now,history.Received,
                            audio==null?"":" · "+audio.Status);
                        status=now;
                    }
                    bool down=probe ? (mode=="marker" && now>=0.3) || (mode=="video" && now>=0.9)
                                    : cfg.Hotkey && focused && GetAsyncKeyState(0x79)<0;
                    if(down && !pressed && due<0) {
                        history.Local(7,0); due=now+cfg.After; begin=now-cfg.History;
                        Console.WriteLine("Incident marqué.");
                    }
                    pressed=down;
                    if(due>=0 && now>=due) {
                        try { history.Save(output,probe?"probe":"game","marker",0,begin,build,video); }
                        catch(IOException err) { Console.Error.WriteLine(err.Message); }
                        catch(UnauthorizedAccessException err) { Console.Error.WriteLine(err.Message); }
                        due=-1;
                    }
                    game.WaitForExit(40);
                }
                history.Drain(view);
                foreach(var log in logs) log.Read(history);
                history.Save(output,probe?"probe":"game","exit",game.ExitCode,due>=0?begin:history.Now-cfg.History,build,video);
                return game.ExitCode;
            }
        }
    }

    static int Main(string[] args) {
        try {
            Thread.CurrentThread.CurrentCulture=CultureInfo.InvariantCulture;
            return Run(args);
        } catch(Exception err) { Console.Error.WriteLine(err.Message); return 1; }
    }
}
