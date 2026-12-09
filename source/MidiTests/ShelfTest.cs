using System;
using System.IO;
class ShelfTest {
    [STAThread] static void Main(string[] args){
        string dir=args[0],index=Path.Combine(dir,"index.txt"),a=Path.Combine(dir,"测试.MID"),b=Path.Combine(dir,"test.midi");
        Directory.CreateDirectory(dir);
        File.WriteAllBytes(a,new byte[0]);File.WriteAllBytes(b,new byte[0]);
        var s=new FileShelf(index);
        using(File.Open(a,FileMode.Open,FileAccess.ReadWrite,FileShare.None)){
            if(s.Add(new[]{a,a,b,Path.Combine(dir,"none.mid"),"x.mp3"})!=2)throw new Exception();
            s.Files[a]="来源测试";s.Save();
            var read=new FileShelf(index);
            if(read.Files[a]!="来源测试")throw new Exception();
            using(var form=new ShelfWindow(index)){form.CreateControl();}
            read.Files.Remove(a);read.Save();
            if(!File.Exists(a)||new FileShelf(index).Files.Count!=1)throw new Exception();
        }
        Console.WriteLine("PASS: add, extensions, deduplication, locked file, persistence, UI, remove without deleting original");
    }
}
