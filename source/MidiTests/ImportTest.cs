using System;
using System.IO;
class ImportTest {
    static void Main(string[] args) {
        if(args[0]=="check"){
            var p=Practice.Load(args[1]);
            if(p.notes.Count!=8 || p.notes[0].key!=60 || p.notes[7].start!=7000 || p.notes[0].end!=500)throw new Exception("fixture failed");
            var multi=Practice.Load(args[2]);
            if(multi.notes.Count!=2 || multi.notes[1].start!=500 || multi.notes[1].end!=1500 || multi.skipped!=2)throw new Exception("tempo/range");
            try {Practice.Load(args[3]);throw new Exception("accepted truncated file");}catch(InvalidDataException){}
            Console.WriteLine("PASS format 0/1, timing, running status, tempo, drum/range, truncation");return;
        }
        int op=int.Parse(args[0]);
        Console.WriteLine(Practice.Send(args[1],op,op==1?Practice.Load(args[2]):null));
    }
}
