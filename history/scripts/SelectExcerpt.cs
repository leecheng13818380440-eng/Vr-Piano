using System;
using System.Linq;
class SelectExcerpt {
 static void Main(string[] a) {
 var p=Practice.Load(a[0]);
 p.notes=p.notes.Where(x=>x.part==1).Skip(82).Take(14).ToList();
 int start=p.notes.First().start;
 foreach(var h in p.notes){h.start-=start; h.end-=start;}
 if(p.notes.Count!=14||p.notes.Zip(p.notes.Skip(1),(x,y)=>y.start-x.start).Min()<31)throw new Exception();
 Console.WriteLine(Practice.Send(a[1],1,p));
 }}
