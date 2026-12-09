using System;
using System.Linq;
class Inspect {
 static void Main(string[] a){
 var n=Practice.Load(a[0]).notes.Where(x=>x.part==1).ToArray();
 for(int i=2;i<n.Length;i++)if(n[i].key==71&&n[i-2].key==67){
 var section=n.Skip(i-2).Take(14).ToArray();
 Console.WriteLine("index={0} time={1} duration={2} keys={3} leap={4}",i-2,n[i-2].start,section.Last().end-n[i-2].start,string.Join(",",section.Select(x=>x.key).Distinct()),section.Zip(section.Skip(1),(x,y)=>Math.Abs(x.key-y.key)).Max());}
 }}
